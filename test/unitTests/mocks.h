#ifndef TEST_MOCKS_H_
#define TEST_MOCKS_H_

//
// FILE            mocks.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The functions that a unit test can replace (corBase corUnitTest.h, COR_MOCK) - one line each, the makefile reads them
//
#include <netdb.h>                                    // getaddrinfo
#include <pthread.h>                                  // pthread_t
#include <stdio.h>                                    // FILE
#include <stdlib.h>                                   // size_t
#include <sys/socket.h>                               // socket

#include <openssl/ssl.h>                              // SSL_*

#include "corAlloc/CorAlloc.h"                        // CorAlloc
#include "corBase/corUnitTest.h"                      // COR_MOCK
#include "corTree/CorNode.h"                          // CorNode
#include "corTree/corTreeClone.h"                     // corTreeClone

#include "../../src/micsHttp.h"                       // MicsTarget

COR_MOCK(void*, malloc, (size_t size), (size))
COR_MOCK(void*, calloc, (size_t n, size_t size), (n, size))
COR_MOCK(void*, realloc, (void* p, size_t size), (p, size))
COR_MOCK(char*, strdup, (const char* s), (s))
COR_MOCK(size_t, fread, (void* buf, size_t size, size_t n, FILE* fP), (buf, size, n, fP))
COR_MOCK(int, pthread_create, (pthread_t* tidP, const pthread_attr_t* attrP, void* (*func)(void*), void* arg), (tidP, attrP, func, arg))
COR_MOCK(int, socket, (int domain, int type, int protocol), (domain, type, protocol))
COR_MOCK(int, getaddrinfo, (const char* host, const char* port, const struct addrinfo* hintsP, struct addrinfo** resPP), (host, port, hintsP, resPP))
COR_MOCK(char*, corAlloc, (CorAlloc* kaP, unsigned long long size), (kaP, size))
COR_MOCK(CorNode*, corTreeObject, (CorAlloc* kaP, const char* name), (kaP, name))
COR_MOCK(CorNode*, corTreeArray, (CorAlloc* kaP, const char* name), (kaP, name))
COR_MOCK(CorNode*, corTreeString, (CorAlloc* kaP, const char* name, const char* value), (kaP, name, value))
COR_MOCK(CorNode*, corTreeClone, (CorAlloc* kaP, CorNode* nodeP), (kaP, nodeP))
COR_MOCK(SSL_CTX*, SSL_CTX_new, (const SSL_METHOD* methodP), (methodP))
COR_MOCK(int, SSL_CTX_set_default_verify_paths, (SSL_CTX* ctxP), (ctxP))
COR_MOCK(SSL*, SSL_new, (SSL_CTX* ctxP), (ctxP))
COR_MOCK(int, SSL_set1_host, (SSL* sslP, const char* host), (sslP, host))
COR_MOCK(int, micsRequest, (MicsTarget* tP, const char* method, const char* path, const char* body, char** bodyP, int timeoutMs),
         (tP, method, path, body, bodyP, timeoutMs))

#endif  // TEST_MOCKS_H_
