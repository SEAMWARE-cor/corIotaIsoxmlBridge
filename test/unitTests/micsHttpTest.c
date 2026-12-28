//
// FILE            micsHttpTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// HTTP to the MICS: the requests as a server gets them, its answers - whole, in pieces, cut, wrong. And TLS, with a certificate made
// here
//
#include <arpa/inet.h>                                // htonl
#include <netinet/in.h>                               // sockaddr_in
#include <pthread.h>                                  // pthread_create
#include <stdio.h>                                    // snprintf, FILE
#include <stdlib.h>                                   // malloc, free
#include <string.h>                                   // memset, strlen, strcmp, strstr, strncmp
#include <time.h>                                     // nanosleep
#include <unistd.h>                                   // close

#include <openssl/evp.h>                              // EVP_RSA_gen, EVP_sha256
#include <openssl/pem.h>                              // PEM_write_X509
#include <openssl/x509v3.h>                           // X509V3_EXT_conf_nid

#include "../../src/micsHttp.h"                       // mics*
#include "mocks.h"                                    // *Mock
#include "isoxmlTest.h"                               // COR_TEST, COR_CHECK*



static int          port;                             // the server's
static int          listenFd;
static char         request[16 * 1024];               // the last one, whole
static const char*  answer;                           // what it answers, its pieces separated by '|'; NULL: nothing, until the client goes
static SSL_CTX*     serverCtx = NULL;                 // TLS, with this
static EVP_PKEY*    keyP;
static X509*        certP;



static void* serverThread(void* arg)
{
  (void) arg;

  for (;;)
  {
    int  fd  = accept(listenFd, NULL, NULL);
    SSL* ssl = NULL;
    int  at  = 0;

    if (serverCtx != NULL)
    {
      ssl = __real_SSL_new(serverCtx);
      SSL_set_fd(ssl, fd);
      if (SSL_accept(ssl) != 1)
      {
        SSL_free(ssl);
        close(fd);
        continue;
      }
    }

    request[0] = 0;
    for (;;)
    {
      char* bodyP = strstr(request, "\r\n\r\n");
      char* lenP  = strstr(request, "Content-Length: ");

      if ((bodyP != NULL) && ((int) strlen(bodyP + 4) >= atoi(lenP + 16)))
        break;

      int n = (ssl != NULL) ? SSL_read(ssl, &request[at], 1000) : (int) recv(fd, &request[at], 1000, 0);
      if (n <= 0)
        break;
      at += n;
      request[at] = 0;
    }

    char c;
    if (answer == NULL)
      recv(fd, &c, 1, 0);
    for (const char* s = answer; (s != NULL) && (*s != 0); )
    {
      int n = strcspn(s, "|");

      if (n > 0)
      {
        if (ssl != NULL)
          SSL_write(ssl, s, n);
        else
          send(fd, s, n, MSG_NOSIGNAL);
      }
      s += n;
      if (*s == '|')
      {
        ++s;
        nanosleep(&(struct timespec) { 0, 10 * 1000000 }, NULL);
      }
    }

    if (ssl != NULL)
    {
      SSL_shutdown(ssl);
      SSL_free(ssl);
    }
    shutdown(fd, SHUT_WR);
    while (recv(fd, &c, 1, 0) > 0)                    // the client closes first: what it has not read yet is not reset
      ;
    close(fd);
  }

  return NULL;
}

static void serverOpen(void)
{
  struct sockaddr_in a   = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
  socklen_t          len = sizeof(a);
  pthread_t          tid;

  listenFd = socket(AF_INET, SOCK_STREAM, 0);
  COR_CHECK_INT(bind(listenFd, (struct sockaddr*) &a, sizeof(a)), 0);
  COR_CHECK_INT(listen(listenFd, 8), 0);
  getsockname(listenFd, (struct sockaddr*) &a, &len);
  port = ntohs(a.sin_port);
  pthread_create(&tid, NULL, serverThread, NULL);     // until the test's process ends
  pthread_detach(tid);
}

static const char* init(MicsTarget* tP, const char* scheme, const char* path, const char* auth, const char* caFile, bool insecure)
{
  char url[128];

  snprintf(url, sizeof(url), "%s://127.0.0.1:%d%s", scheme, port, path);
  return micsTargetInit(tP, url, auth, caFile, insecure);
}



COR_TEST(urls)
{
  struct { const char* url; const char* host; int port; const char* path; bool tls; } v[] =
  {
    { "http://h",                 "h",          80,    "",         false },
    { "http://h/",                "h",          80,    "",         false },
    { "http://a.example:8080/a/", "a.example",  8080,  "/a",       false },
    { "https://h",                "h",          443,   "",         true  },
    { "https://h:65535/a/b:9",    "h",          65535, "/a/b:9",   true  }
  };
  const char* badV[][2] =
  {
    { "h",                   "mics.url is http[s]://<host>[:<port>][/<base path>]" },
    { "ftp://h",             "mics.url is http[s]://<host>[:<port>][/<base path>]" },
    { "http://",             "mics.url has no host" },
    { "http://:80",          "mics.url has no host" },
    { "http:///a",           "mics.url has no host" },
    { "http://h:0",          "mics.url has a port that is no TCP port" },
    { "http://h:65536",      "mics.url has a port that is no TCP port" },
    { "http://h:4294967376", "mics.url has a port that is no TCP port" },
    { "http://h:80x/a",      "mics.url has a port that is no TCP port" },
    { "http://h:",           "mics.url has a port that is no TCP port" }
  };
  MicsTarget t;
  char       longText[2100];

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    COR_CHECK_STR(micsTargetInit(&t, v[ix].url, NULL, NULL, true), NULL);
    COR_CHECK_STR(t.host, v[ix].host);
    COR_CHECK_INT(t.port, v[ix].port);
    COR_CHECK_STR(t.basePath, v[ix].path);
    COR_CHECK(t.tls == v[ix].tls);
    micsTargetRelease(&t);
  }

  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_STR(micsTargetInit(&t, badV[ix][0], NULL, NULL, false), badV[ix][1]);

  snprintf(longText, sizeof(longText), "http://%0256d", 1);
  COR_CHECK_STR(micsTargetInit(&t, longText, NULL, NULL, false), "mics.url has no host");
  snprintf(longText, sizeof(longText), "http://h/%01023d", 1);
  COR_CHECK_STR(micsTargetInit(&t, longText, NULL, NULL, false), "mics.url has a base path that is too long");
  snprintf(longText, sizeof(longText), "%02048d", 1);
  const char* badAuth = "the Authorization header (mics.authorizationEnv) is too long, or more than one line";
  COR_CHECK_STR(micsTargetInit(&t, "http://h", longText, NULL, false), badAuth);
  COR_CHECK_STR(micsTargetInit(&t, "http://h", "Bearer a\r\nX: y", NULL, false), badAuth);
}



COR_TEST(aRequest)
{
  MicsTarget t;
  char*      body;
  char       expected[512];

  serverOpen();
  answer = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";

  COR_CHECK_STR(init(&t, "http", "/taskdata", "Bearer 1", NULL, false), NULL);
  COR_CHECK_INT(micsRequest(&t, "POST", "", "<a/>", &body, 5000), 200);
  COR_CHECK_STR(body, "ok");
  free(body);
  snprintf(expected, sizeof(expected), "POST /taskdata HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nAuthorization: Bearer 1\r\nAccept: application/xml, */*\r\n"
           "Content-Type: application/xml\r\nContent-Length: 4\r\nConnection: close\r\n\r\n<a/>", port);
  COR_CHECK_STR(request, expected);

  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);
  COR_CHECK_INT(micsRequest(&t, "GET", "/", NULL, &body, 5000), 200);
  free(body);
  snprintf(expected, sizeof(expected), "GET / HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nAccept: application/xml, */*\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", port);
  COR_CHECK_STR(request, expected);

  // a request line longer than there is room for is not sent
  static char path[8192];
  memset(path, 'a', sizeof(path) - 1);
  path[0] = '/';
  COR_CHECK_INT(micsRequest(&t, "GET", path, NULL, &body, 5000), 0);
  COR_CHECK_STR(body, NULL);
  COR_CHECK_STR(micsHttpError(), "the request could not be sent");
}



//
// A server on port 80: the test's own, on its port
//
static int addressOf80(const char* host, const char* portText, const struct addrinfo* hintsP, struct addrinfo** resPP)
{
  char text[16];

  COR_CHECK_STR(portText, "80");
  snprintf(text, sizeof(text), "%d", port);
  return __real_getaddrinfo(host, text, hintsP, resPP);
}

COR_TEST(theSchemesOwnPortIsNotSaid)
{
  MicsTarget t;
  char*      body;

  serverOpen();
  answer = "HTTP/1.1 204 No Content\r\n\r\n";
  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);
  t.port          = 80;
  getaddrinfoMock = addressOf80;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 204);
  COR_CHECK(strstr(request, "\r\nHost: 127.0.0.1\r\n") != NULL);
  free(body);
}



COR_TEST(answers)
{
  struct { const char* answer; int status; const char* body; } v[] =
  {
    { "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello",                                        200, "hello"  },
    { "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhelloworld",                                   200, "hello"  },
    { "HT|TP/1.1 2|00 OK\r|\nContent-|Length: 5\r\n\r|\nhe|llo",                                  200, "hello"  },
    { "HTTP/1.1 200 OK\ncontent-length: 5\n\nhello",                                              200, "hello"  },
    { "HTTP/1.1 400 Bad Request\r\n\r\nup to the close",                                          400, "up to the close" },
    { "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n",                                             200, NULL     },
    { "HTTP/1.1 200 OK\r\nContent-Length: 50\r\n\r\nhello",                                       200, "hello"  },      // cut
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n3;x=y\r\nabc\r\n0\r\n\r\n", 200, "helloabc" },
    { "HTTP/1.1 200 OK\r\nTRANSFER-ENCODING:Chunked\r\n\r\n5\r|\nhe|llo\r\n0\r\n\r\n",            200, "hello"  },
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhel",                            200, "hel"    },      // cut
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello",                          200, "hello"  },
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n",                                    200, NULL     },
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n-5\r\nhello",                         200, NULL     },
    { "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nffffffffffffffffffff\r\nhello",       200, "hello"  },
    { "HTTP/1.1 200 OK",                                                                          0,   NULL     },
    { "SSH-2.0-OpenSSH\r\n",                                                                      0,   NULL     },
    { "",                                                                                         0,   NULL     }
  };
  MicsTarget t;
  char*      body;

  serverOpen();
  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    answer = v[ix].answer;
    COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), v[ix].status);
    COR_CHECK_STR(body, v[ix].body);
    COR_CHECK_STR(micsHttpError(), (v[ix].status == 0) ? "no HTTP response" : "no answer");
    free(body);
  }

  //
  // A line longer than what is read of one: no answer, or the headers up to it
  //
  static char big[40 * 1024];
  memset(big, 'a', sizeof(big) - 1);
  answer = big;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  snprintf(big, sizeof(big), "HTTP/1.1 200 %05000d\r\n\r\n", 1);
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);

  answer = NULL;                                      // it says nothing
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 100), 0);
  COR_CHECK_STR(micsHttpError(), "no HTTP response");
}



//
// A server that does not take it: connected (the system does that), and nothing is read
//
COR_TEST(aServerThatDoesNotRead)
{
  MicsTarget         t;
  char*              body;
  int                size = 16 * 1024 * 1024;
  char*              big  = malloc(size + 1);
  int                s    = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a    = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
  socklen_t          len  = sizeof(a);

  memset(big, 'a', size);
  big[size] = 0;
  bind(s, (struct sockaddr*) &a, sizeof(a));
  listen(s, 1);
  getsockname(s, (struct sockaddr*) &a, &len);
  port = ntohs(a.sin_port);
  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);
  COR_CHECK_INT(micsRequest(&t, "POST", "/", big, &body, 100), 0);
  COR_CHECK_STR(micsHttpError(), "the request could not be sent");
  close(s);
  free(big);
}



COR_TEST(anAnswerThatIsTooBig)
{
  MicsTarget t;
  char*      body;
  int        size = 16 * 1024 * 1024 + 100;
  char*      big  = malloc(size + 100);
  int        at   = snprintf(big, 100, "HTTP/1.1 200 OK\r\n\r\n");

  memset(&big[at], 'a', size);
  big[at + size] = 0;
  serverOpen();
  answer = big;
  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 200);
  COR_CHECK(body == NULL);
  free(big);
}



// -----------------------------------------------------------------------------
//
// The system's failures
//
static int noHost(const char* host, const char* portText, const struct addrinfo* hintsP, struct addrinfo** resPP)
{
  (void) host;
  (void) portText;
  (void) hintsP;
  (void) resPP;
  return EAI_NONAME;
}

static int noSocket(int domain, int type, int protocol)
{
  (void) domain;
  (void) type;
  (void) protocol;
  return -1;
}

static __thread int failAt = 0;                       // the server's thread is not to fail

static bool fails(void)
{
  return (failAt != 0) && (--failAt == 0);
}

static void* callocFails(size_t n, size_t size)   { return fails() ? NULL : __real_calloc(n, size);  }
static void* mallocFails(size_t size)             { return fails() ? NULL : __real_malloc(size);     }
static void* reallocFails(void* p, size_t size)   { return fails() ? NULL : __real_realloc(p, size); }

COR_TEST(noServerNoMemory)
{
  MicsTarget t;
  char*      body;

  serverOpen();
  answer = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
  COR_CHECK_STR(init(&t, "http", "", NULL, NULL, false), NULL);

  getaddrinfoMock = noHost;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  COR_CHECK_STR(micsHttpError(), "127.0.0.1: Name or service not known");
  getaddrinfoMock = NULL;
  socketMock = noSocket;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  COR_CHECK_STR(micsHttpError(), "no answer");
  socketMock = NULL;

  callocMock = callocFails;
  failAt     = 1;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  callocMock = NULL;
  mallocMock = mallocFails;                           // the reader: getaddrinfo's own mallocs are not wrapped
  failAt     = 1;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  mallocMock  = NULL;
  reallocMock = reallocFails;                         // the body: the status is there
  failAt      = 1;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 200);
  COR_CHECK(body == NULL);
  reallocMock = NULL;

  int                s   = socket(AF_INET, SOCK_STREAM, 0);          // a port no one listens on
  struct sockaddr_in a   = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
  socklen_t          len = sizeof(a);
  bind(s, (struct sockaddr*) &a, sizeof(a));
  getsockname(s, (struct sockaddr*) &a, &len);
  t.port = ntohs(a.sin_port);
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  COR_CHECK_STR(micsHttpError(), "connect: Connection refused");
  close(s);
}



// -----------------------------------------------------------------------------
//
// TLS
//
// tlsOpen - the server has a certificate, its own CA, for this name (openssl's subjectAltName); the certificate as PEM in 'file'
//
static void tlsOpen(const char* altName, char* file)
{
  keyP  = EVP_RSA_gen(2048);
  certP = X509_new();
  X509_set_version(certP, 2);
  ASN1_INTEGER_set(X509_get_serialNumber(certP), 1);
  X509_gmtime_adj(X509_getm_notBefore(certP), -3600);
  X509_gmtime_adj(X509_getm_notAfter(certP), 3600);
  X509_set_pubkey(certP, keyP);
  X509_NAME_add_entry_by_txt(X509_get_subject_name(certP), "CN", MBSTRING_ASC, (const unsigned char*) "test", -1, -1, 0);
  X509_set_issuer_name(certP, X509_get_subject_name(certP));

  X509_EXTENSION* extP = X509V3_EXT_conf_nid(NULL, NULL, NID_subject_alt_name, altName);
  X509_add_ext(certP, extP, -1);
  X509_EXTENSION_free(extP);
  extP = X509V3_EXT_conf_nid(NULL, NULL, NID_basic_constraints, "critical,CA:TRUE");
  X509_add_ext(certP, extP, -1);
  X509_EXTENSION_free(extP);
  COR_CHECK(X509_sign(certP, keyP, EVP_sha256()) > 0);

  int   fd = mkstemp(file);
  FILE* fP = fdopen(fd, "w");
  PEM_write_X509(fP, certP);
  fclose(fP);

  SSL_CTX* ctxP = SSL_CTX_new(TLS_server_method());
  COR_CHECK_INT(SSL_CTX_use_certificate(ctxP, certP), 1);
  COR_CHECK_INT(SSL_CTX_use_PrivateKey(ctxP, keyP), 1);
  X509_free(certP);
  EVP_PKEY_free(keyP);
  serverCtx = ctxP;
}

static SSL_CTX* noCtx(const SSL_METHOD* methodP)
{
  (void) methodP;
  return NULL;
}

static int noPaths(SSL_CTX* ctxP)
{
  (void) ctxP;
  return 0;
}

static SSL* noSsl(SSL_CTX* ctxP)
{
  (void) ctxP;
  return NULL;
}

static int noSslHost(SSL* sslP, const char* host)
{
  (void) sslP;
  (void) host;
  return 0;
}

COR_TEST(tls)
{
  MicsTarget t;
  char*      body;
  char       file[] = "/tmp/isoxmlTestXXXXXX";

  tlsOpen("IP:127.0.0.1", file);
  serverOpen();
  answer = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhe|llo";

  COR_CHECK_STR(init(&t, "https", "/a", NULL, file, false), NULL);       // its CA is the caFile
  COR_CHECK_INT(micsRequest(&t, "POST", "", "<a/>", &body, 5000), 200);
  COR_CHECK_STR(body, "hello");
  COR_CHECK(strncmp(request, "POST /a HTTP/1.1\r\n", 18) == 0);
  free(body);
  answer = "HTTP/1.1 200 OK\r\n\r\nup to the close";
  COR_CHECK_INT(micsRequest(&t, "POST", "", "<a/>", &body, 5000), 200);
  COR_CHECK_STR(body, "up to the close");
  free(body);

  SSL_newMock = noSsl;
  COR_CHECK_INT(micsRequest(&t, "POST", "", "<a/>", &body, 5000), 0);
  SSL_newMock       = NULL;
  SSL_set1_hostMock = noSslHost;                      // a host that cannot be checked is not talked to
  COR_CHECK_INT(micsRequest(&t, "POST", "", "<a/>", &body, 5000), 0);
  SSL_set1_hostMock = NULL;
  micsTargetRelease(&t);

  COR_CHECK_STR(init(&t, "https", "/", NULL, NULL, false), NULL);        // the system's CAs do not have it
  request[0] = 0;
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  COR_CHECK_STR(micsHttpError(), "the server's certificate: self-signed certificate");
  COR_CHECK_STR(request, "");
  micsTargetRelease(&t);

  COR_CHECK_STR(init(&t, "https", "/", NULL, NULL, true), NULL);         // insecure: not asked
  answer = "HTTP/1.1 204 No Content\r\n\r\n";
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 204);
  free(body);
  micsTargetRelease(&t);

  SSL_CTX_newMock = noCtx;
  COR_CHECK_STR(init(&t, "https", "/", NULL, NULL, true), "no TLS context");
  SSL_CTX_newMock = NULL;
  SSL_CTX_set_default_verify_pathsMock = noPaths;
  COR_CHECK_STR(init(&t, "https", "/", NULL, NULL, false), "the system's CA certificates could not be loaded - mics.caFile names them");
  COR_CHECK_STR(init(&t, "https", "/", NULL, "/no/such/file", false), "mics.caFile is no PEM file of CA certificates");
  remove(file);
}

COR_TEST(tlsWithAnothersCertificate)
{
  MicsTarget t;
  char*      body;
  char       file[] = "/tmp/isoxmlTestXXXXXX";

  tlsOpen("DNS:other.example,IP:127.0.0.2", file);
  serverOpen();
  answer = "HTTP/1.1 200 OK\r\n\r\n";

  COR_CHECK_STR(init(&t, "https", "/", NULL, file, false), NULL);        // the right CA, another host
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 5000), 0);
  COR_CHECK_STR(micsHttpError(), "the server's certificate: IP address mismatch");
  micsTargetRelease(&t);
  remove(file);

  SSL_CTX* ctxP = serverCtx;                          // and a server that does not speak TLS
  serverCtx = NULL;
  COR_CHECK_STR(init(&t, "https", "/", NULL, NULL, true), NULL);
  answer = "";
  COR_CHECK_INT(micsRequest(&t, "POST", "/", "<a/>", &body, 200), 0);
  COR_CHECK(strncmp(micsHttpError(), "TLS handshake: ", 15) == 0);
  micsTargetRelease(&t);
  SSL_CTX_free(ctxP);
}
