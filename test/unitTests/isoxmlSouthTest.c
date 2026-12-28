//
// FILE            isoxmlSouthTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// Task data in, on the handler the plugin gives the broker; written fragments out, to a MICS that is micsRequest's mock
//
#include <pthread.h>                                  // pthread_mutex_*
#include <stdio.h>                                    // snprintf
#include <string.h>                                   // memset, strcmp, strlen, strstr
#include <time.h>                                     // nanosleep

#include "mocks.h"                                    // *Mock
#include "isoxmlTest.h"                               // driver, driverInit

#define HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<ISO11783_TaskData VersionMajor=\"4\" VersionMinor=\"3\" DataTransferOrigin=\"1\">"
#define TAIL "</ISO11783_TaskData>\n"



static int channelAdd(const char* endpoint)
{
  return driver.channelAddInfo(endpoint, BridgeChannelTopic, BridgeDirectionBoth, NULL);
}

static void start(void)
{
  COR_CHECK_INT(driverInit(NULL), BRIDGE_OK);
  testBrokerForget();
}

//
// answers - task data, and what it is answered
//
static void answers(const char* xml, int status, const char* answer)
{
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, "Content-Type: application/xml", xml), status);
  COR_CHECK_STR(testBrokerHttpBody, answer);
}



COR_TEST(elementsAreRecords)
{
  start();
  COR_CHECK_INT(channelAdd("TSK"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("*"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("CTR"), BRIDGE_OK);

  answers("<ISO11783_TaskData VersionMajor='4'><CTR A='CTR2' B='Napoleon the Pig'/><FRM A='FRM3'/>"
          "<TSK A='TSK11'><PAN A='PDT2' C='20000'><ASP D='4'/></PAN></TSK><CTR A='CTR3'/></ISO11783_TaskData>", 200, NULL);
  COR_CHECK_STR(testBrokerSaid(),
                "sampleIn iotaisoxml CTR {\"A\":\"CTR2\",\"B\":\"Napoleon the Pig\",\"@deviceId\":\"CTR2\",\"@element\":\"CTR\"} 0\n"
                "sampleIn iotaisoxml CTR {\"A\":\"CTR3\",\"@deviceId\":\"CTR3\",\"@element\":\"CTR\"} 0\n"
                "sampleIn iotaisoxml * {\"A\":\"FRM3\",\"@deviceId\":\"FRM3\",\"@element\":\"FRM\"} 0\n"
                "sampleIn iotaisoxml TSK {\"A\":\"TSK11\",\"PAN\":[{\"A\":\"PDT2\",\"C\":\"20000\",\"ASP\":[{\"D\":\"4\"}]}],\"@deviceId\":\"TSK11\",\"@element\":\"TSK\"} 0\n");

  answers("<iso11783_taskdata/>", 200, NULL);         // nothing in it, nothing not taken
  driver.close();
}



COR_TEST(theAnswersAreIotagentIsoxmls)
{
  start();
  COR_CHECK_INT(channelAdd("TSK"), BRIDGE_OK);

  answers("<ISO11783_TaskData><TSK A='T1'/><CTR A='C1'/></ISO11783_TaskData>", 202, "[{\"name\":\"DEVICE_NOT_FOUND\",\"message\":\"Device not found with ID [C1]\"}]");
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotaisoxml TSK {\"A\":\"T1\",\"@deviceId\":\"T1\",\"@element\":\"TSK\"} 0\n");
  testBrokerForget();
  answers("<ISO11783_TaskData><CTR A='a&quot;\\'/></ISO11783_TaskData>", 404, "{\"name\":\"DEVICE_NOT_FOUND\",\"message\":\"Device not found with ID [a\\\"\\\\]\"}");
  answers("<ISO11783_TaskData><CTR A='C&#10;1'/><CTR A='C2'/></ISO11783_TaskData>", 400,
          "[{\"name\":\"DEVICE_NOT_FOUND\",\"message\":\"Device not found with ID [C 1]\"},{\"name\":\"DEVICE_NOT_FOUND\",\"message\":\"Device not found with ID [C2]\"}]");
  answers("<ISO11783_TaskData><TSK A='T1'/><CTR B='C1'/><TSK A=''/></ISO11783_TaskData>", 400,
          "{\"name\":\"MANDATORY_PARAMS_NOT_FOUND\",\"message\":\"Some of the mandatory params weren't found in the request: [\\\"Id for Entity: tsk\\\",\\\"Id for Entity: ctr\\\"]\"}");
  answers("<TSK A='T1'/>", 400, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the ISOXML request: the root element is TSK, not ISO11783_TaskData\"}");
  answers("<ISO11783_TaskData>", 400, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the ISOXML request: element ISO11783_TaskData does not end\"}");
  answers(NULL, 400, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the ISOXML request: no root element\"}");

  // a child element A is no id
  answers("<ISO11783_TaskData><TSK><A/></TSK><CTR><A B='1'/></CTR></ISO11783_TaskData>", 400,
          "{\"name\":\"MANDATORY_PARAMS_NOT_FOUND\",\"message\":\"Some of the mandatory params weren't found in the request: [\\\"Id for Entity: tsk\\\",\\\"Id for Entity: ctr\\\"]\"}");

  const char* good = "<ISO11783_TaskData/>";

  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, NULL, good), 200);
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, "Content-Type: text/xml; charset=utf-8", good), 200);
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, "Content-Type: application/json", good), 400);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"UNSUPPORTED_TYPE\",\"message\":\"The request content didn't have the expected type [application/xml ]\"}");
  COR_CHECK_INT(testBrokerHttp("PUT", "/iot/isoxml", NULL, NULL, good), 405);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"METHOD_NOT_ALLOWED\",\"message\":\"task data is POSTed\"}");
  COR_CHECK_INT(testBrokerHttp("POST", "/iot", NULL, NULL, good), 404);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"NOT_FOUND\",\"message\":\"task data is POSTed to the agent's resource\"}");
  testBrokerHttpTooBig = 1;
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, NULL, NULL), 413);
  COR_CHECK_STR(testBrokerHttpBody, "{\"name\":\"PAYLOAD_TOO_LARGE\",\"message\":\"the task data is over 1 MB\"}");
  testBrokerHttpTooBig = 0;
  COR_CHECK_STR(testBrokerSaid(), "");                // nothing was taken

  //
  // More errors than the answer has room for: the first of them, whole
  //
  static char xml[64 * 1024];
  int         at = snprintf(xml, sizeof(xml), "<ISO11783_TaskData>");
  for (int ix = 0; ix < 300; ix++)
    at += snprintf(&xml[at], sizeof(xml) - at, "<CTR A='C%d'/>", ix);
  snprintf(&xml[at], sizeof(xml) - at, "</ISO11783_TaskData>");
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, NULL, xml), 400);
  int len = strlen(testBrokerHttpBody);
  COR_CHECK((len > 3900) && (len < 4096) && (strcmp(&testBrokerHttpBody[len - 4], "]\"}]") == 0));

  at = snprintf(xml, sizeof(xml), "<ISO11783_TaskData>");
  for (int ix = 0; ix < 100; ix++)
    at += snprintf(&xml[at], sizeof(xml) - at, "<%0*d/>", 1 + ix % 90, 0);
  snprintf(&xml[at], sizeof(xml) - at, "</ISO11783_TaskData>");
  COR_CHECK_INT(testBrokerHttp("POST", "/iot/isoxml", NULL, NULL, xml), 400);
  COR_CHECK(strstr(testBrokerHttpBody, "MANDATORY_PARAMS_NOT_FOUND") != NULL);
  driver.close();
}



//
// A body with a NUL in it: not text, whatever is before it
//
static BridgeHttpHandler handler;

static int listenAsked(const char* bridge, unsigned short port, BridgeHttpHandler h)
{
  (void) bridge;
  (void) port;
  handler = h;
  return BRIDGE_OK;
}

static const char* noHeader(const BridgeHttpRequest* reqP, const char* name)
{
  (void) reqP;
  (void) name;
  return NULL;
}

COR_TEST(aNulInTheBody)
{
  const char  xml[]       = "<ISO11783_TaskData/>\0<x>";
  char*       body        = NULL;
  const char* contentType = NULL;

  testBroker.httpListen = listenAsked;
  start();

  BridgeHttpRequest req = { .method = "POST", .path = "/iot/isoxml", .body = xml, .bodyLen = sizeof(xml) - 1, .header = noHeader };

  COR_CHECK_INT(handler(&req, &body, &contentType), 400);
  COR_CHECK_STR(body, "{\"name\":\"PARSE_ERROR\",\"message\":\"There was a syntax error in the ISOXML request: a NUL in the text\"}");
  free(body);
  driver.close();
}



// -----------------------------------------------------------------------------
//
// The MICS
//
static pthread_mutex_t  micsMutex  = PTHREAD_MUTEX_INITIALIZER;
static char             micsGot[16 * 1024];           // the bodies
static int              micsPosts  = 0;
static int              micsStatus = 200;
static volatile bool    micsHeld   = false;

static void ms(int n)
{
  struct timespec ts = { n / 1000, (n % 1000) * 1000000 };
  nanosleep(&ts, NULL);
}

static int micsAnswers(MicsTarget* tP, const char* method, const char* path, const char* body, char** bodyP, int timeoutMs)
{
  (void) timeoutMs;

  pthread_mutex_lock(&micsMutex);
  int at = strlen(micsGot);
  snprintf(&micsGot[at], sizeof(micsGot) - at, "%s %s%s %s", method, tP->basePath, path, body);
  micsPosts += 1;
  pthread_mutex_unlock(&micsMutex);

  while (micsHeld == true)
    ms(1);
  *bodyP = (micsStatus == 400) ? strdup("no") : NULL;
  return micsStatus;
}

//
// sent - the nth write is with the MICS, as this
//
static void sent(int n, const char* expected)
{
  bool there = false;

  for (int ix = 0; (there == false) && (ix < 5000); ix++)
  {
    ms(1);
    pthread_mutex_lock(&micsMutex);
    there = (micsPosts >= n);
    pthread_mutex_unlock(&micsMutex);
  }
  COR_CHECK(there);

  pthread_mutex_lock(&micsMutex);
  COR_CHECK_STR(micsGot, expected);
  micsGot[0] = 0;
  pthread_mutex_unlock(&micsMutex);
}

static void startMics(const char* url)
{
  char config[256];

  snprintf(config, sizeof(config), "{ \"iotaisoxml\": { \"mics\": { \"url\": \"%s\" } } }", url);
  micsRequestMock = micsAnswers;
  COR_CHECK_INT(driverInit(config), BRIDGE_OK);
}

COR_TEST(aWriteIsTaskData)
{
  startMics("http://mics.example/taskdata");

  COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"TSK11\",\"G\":\"4\",\"A\":\"no\",\"@element\":\"CTR\"}"), BRIDGE_OK);
  sent(1, "POST /taskdata " HEAD "<TSK A=\"TSK11\" G=\"4\"/>" TAIL);
  micsStatus = 400;                                   // refused, not reached: logged, and the next is sent
  COR_CHECK_INT(driver.publish("*", "{\"@deviceId\":\"C1\",\"@element\":\"CTR\",\"B\":7,\"X\":{\"C\":true}}"), BRIDGE_OK);
  sent(2, "POST /taskdata " HEAD "<CTR A=\"C1\" B=\"7\"><X C=\"1\"/></CTR>" TAIL);
  micsStatus = 0;
  COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"T2\"}"), BRIDGE_OK);
  sent(3, "POST /taskdata " HEAD "<TSK A=\"T2\"/>" TAIL);

  const char* badV[][2] =
  {
    { "TSK", "{\"G\":\"4\"}" }, { "TSK", "{\"@deviceId\":\"\",\"G\":\"4\"}" }, { "TSK", "{\"@deviceId\":7,\"G\":\"4\"}" },
    { "*",   "{\"@deviceId\":\"T1\",\"G\":\"4\"}" }, { "*", "{\"@deviceId\":\"T1\",\"@element\":7,\"G\":\"4\"}" }, { "*", "{\"@deviceId\":\"T1\",\"@element\":\"T K\",\"G\":\"4\"}" },
    { "TSK", "{\"@deviceId\":\"T1\",\"G\":null}" }, { "TSK", "{\"@deviceId\":\"T1\",\"G\":[\"1\"]}" }, { "TSK", "[1]" }, { "TSK", "{\"@deviceId\":" }
  };
  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_INT(driver.publish(badV[ix][0], badV[ix][1]), BRIDGE_BAD_INPUT);

  //
  // An id of 127 characters, a tag of 63 - not one more: cut, it would be another element's
  //
  char json[400];
  snprintf(json, sizeof(json), "{\"@deviceId\":\"%0128d\",\"G\":1}", 1);
  COR_CHECK_INT(driver.publish("TSK", json), BRIDGE_BAD_INPUT);
  snprintf(json, sizeof(json), "{\"@deviceId\":\"T\",\"@element\":\"T%063d\",\"G\":1}", 1);
  COR_CHECK_INT(driver.publish("*", json), BRIDGE_BAD_INPUT);
  snprintf(json, sizeof(json), "{\"@deviceId\":\"%0127d\",\"@element\":\"T%062d\"}", 1, 1);
  COR_CHECK_INT(driver.publish("*", json), BRIDGE_OK);
  char expected[600];
  snprintf(expected, sizeof(expected), "POST /taskdata %s<T%062d A=\"%0127d\"/>%s", HEAD, 1, 1, TAIL);
  sent(4, expected);
  driver.close();
}



//
// 256 writes wait, not one more; what still waits when the broker stops is dropped
//
COR_TEST(onlySoManyWritesWait)
{
  micsHeld = true;
  startMics("http://mics.example/");
  COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"T\"}"), BRIDGE_OK);
  sent(1, "POST / " HEAD "<TSK A=\"T\"/>" TAIL);      // it has one, and does not answer
  for (int ix = 0; ix < 256; ix++)
    COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"T\"}"), BRIDGE_OK);
  COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"T\"}"), BRIDGE_ERR);

  pthread_t tid;
  pthread_create(&tid, NULL, (void* (*)(void*)) driver.close, NULL);
  ms(100);
  micsHeld = false;
  pthread_join(tid, NULL);
  COR_CHECK_INT(micsPosts, 1);
}



COR_TEST(noMicsNoWrite)
{
  start();
  COR_CHECK_INT(driver.publish("TSK", "{\"@deviceId\":\"T\",\"G\":1}"), BRIDGE_UNSUPPORTED);
  driver.close();
}



// -----------------------------------------------------------------------------
//
// Out of memory: the nth allocation from now on
//
static int           failAt = 0;
static bool          failed = false;
static __thread bool here   = false;

static bool fails(void)
{
  if ((here == false) || (failAt == 0) || (--failAt > 0))
    return false;
  failed = true;
  return true;
}

static void*    callocFails(size_t n, size_t size)                               { return fails() ? NULL : __real_calloc(n, size); }
static void*    mallocFails(size_t size)                                         { return fails() ? NULL : __real_malloc(size); }
static void*    reallocFails(void* p, size_t size)                               { return fails() ? NULL : __real_realloc(p, size); }
static char*    strdupFails(const char* s)                                       { return fails() ? NULL : __real_strdup(s); }
static char*    allocFails(CorAlloc* kaP, unsigned long long size)               { return fails() ? NULL : __real_corAlloc(kaP, size); }
static CorNode* objectFails(CorAlloc* kaP, const char* name)                     { return fails() ? NULL : __real_corTreeObject(kaP, name); }
static CorNode* stringFails(CorAlloc* kaP, const char* name, const char* value)  { return fails() ? NULL : __real_corTreeString(kaP, name, value); }
static CorNode* cloneFails(CorAlloc* kaP, CorNode* nodeP)                        { return fails() ? NULL : __real_corTreeClone(kaP, nodeP); }

COR_TEST(noMemoryForAnEndpoint)
{
  here = true;
  start();
  callocMock = callocFails;
  strdupMock = strdupFails;
  for (failAt = 1; failAt <= 2; failAt++)
  {
    int n = failAt;
    COR_CHECK_INT(channelAdd("TSK"), BRIDGE_ERR);
    COR_CHECK_INT(driver.channelDel("TSK"), BRIDGE_NOT_FOUND);
    failAt = n;
  }
  failAt = 0;
  driver.close();
}

COR_TEST(noMemoryForARecord)
{
  const char* xml = "<ISO11783_TaskData><TSK A='1'/></ISO11783_TaskData>";
  const char* oom = "{\"name\":\"INTERNAL_ERROR\",\"message\":\"out of memory\"}";

  here = true;
  start();
  COR_CHECK_INT(channelAdd("TSK"), BRIDGE_OK);

  corAllocMock = allocFails;                          // the text's copy
  failAt = 1;
  answers(xml, 500, oom);
  corAllocMock      = NULL;
  corTreeObjectMock = objectFails;                    // the parser's
  failAt = 1;
  answers(xml, 500, oom);
  corTreeObjectMock = NULL;
  corTreeCloneMock  = cloneFails;                     // the record
  failAt = 1;
  answers(xml, 500, oom);
  corTreeCloneMock  = NULL;
  corTreeStringMock = stringFails;                    // A, the clone's A, @deviceId, @element
  for (int n = 1; ; n++)
  {
    failed = false;
    failAt = n;
    int status = testBrokerHttp("POST", "/iot/isoxml", NULL, NULL, xml);
    failAt = 0;
    if (failed == false)
    {
      COR_CHECK(n > 3);
      break;
    }
    COR_CHECK_INT(status, 500);
    COR_CHECK_STR(testBrokerSaid(), "");
  }
  testBrokerForget();
  corTreeStringMock = NULL;
  mallocMock        = mallocFails;                    // its text
  failAt = 1;
  answers(xml, 500, oom);
  COR_CHECK_STR(testBrokerSaid(), "");
  mallocMock = NULL;

  strdupMock = strdupFails;                           // the answers
  failAt = 1;
  answers("<x/>", 500, NULL);
  failAt = 1;
  answers("<ISO11783_TaskData><CTR A='1'/></ISO11783_TaskData>", 500, NULL);
  failAt = 1;
  answers("<ISO11783_TaskData><CTR A='1'/><CTR A='2'/></ISO11783_TaskData>", 500, NULL);
  driver.close();
}

COR_TEST(noMemoryForAWrite)
{
  char json[1200];

  here = true;
  startMics("http://mics.example");
  snprintf(json, sizeof(json), "{\"@deviceId\":\"T\",\"B\":\"%01000d\"}", 1);         // the text grows twice

  strdupMock = strdupFails;                           // the fragment's copy
  failAt = 1;
  COR_CHECK_INT(driver.publish("TSK", json), BRIDGE_ERR);
  strdupMock        = NULL;
  corTreeStringMock = stringFails;                    // the element's id: the last string there is
  int n;
  for (n = 1; ; n++)
  {
    failed = false;
    failAt = n;
    int r = driver.publish("TSK", json);
    failAt = 0;
    if (failed == false)
      break;
    COR_CHECK(r != BRIDGE_OK);
    if (r == BRIDGE_ERR)
    {
      n = 0;
      break;
    }
  }
  COR_CHECK_INT(n, 0);
  corTreeStringMock = NULL;
  corTreeObjectMock = objectFails;                    // the element (the fragment's own objects first, if the parser makes them so)
  for (n = 1; ; n++)
  {
    failed = false;
    failAt = n;
    int r = driver.publish("TSK", json);
    failAt = 0;
    if (r == BRIDGE_ERR)
      break;
    COR_CHECK(failed);
  }
  corTreeObjectMock = NULL;
  reallocMock       = reallocFails;                   // the text
  for (n = 1; n <= 2; n++)
  {
    failAt = n;
    COR_CHECK_INT(driver.publish("TSK", json), BRIDGE_ERR);
  }
  reallocMock = NULL;
  callocMock  = callocFails;                          // its place in the queue
  failAt = 1;
  COR_CHECK_INT(driver.publish("TSK", json), BRIDGE_ERR);
  driver.close();
  COR_CHECK_INT(micsPosts, 0);
}
