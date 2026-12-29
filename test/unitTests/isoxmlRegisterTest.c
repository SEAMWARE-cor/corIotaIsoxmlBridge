//
// FILE            isoxmlRegisterTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The seam: the plugin registered, configured, given channels and stopped as the broker does it
//
#include <stdio.h>                                    // FILE, snprintf
#include <string.h>                                   // strncmp

#include "mocks.h"                                    // freadMock, mallocMock
#include "isoxmlTest.h"                               // driver, driverInit

extern void bridgeRegister(BridgeDriver* driverP);



COR_TEST(registerFillsWhatTheBrokerHas)
{
  struct { int abi; bool info; bool typed; } v[] =
  {
    { 0,                  false, false },             // from before the handshake
    { 8,                  false, false },
    { 9,                  true,  false },
    { 15,                 true,  true  },
    { BRIDGE_ABI_VERSION, true,  true  }
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    BridgeDriver d = { .abiVersion = v[ix].abi };

    bridgeRegister(&d);
    COR_CHECK_STR(d.alias, "iotaisoxml");
    COR_CHECK_INT(d.abiVersion, BRIDGE_ABI_VERSION);
    COR_CHECK((d.init != NULL) && (d.close != NULL) && (d.channelAdd != NULL) && (d.channelDel != NULL) && (d.publish != NULL));
    COR_CHECK((d.channelAddInfo  != NULL) == v[ix].info);
    COR_CHECK((d.channelTypedAdd != NULL) == v[ix].typed);
    COR_CHECK(strncmp(d.versionInfo(), "iotaisoxml 0.1.0 (OpenSSL ", 26) == 0);
  }
}



static size_t halfRead(void* buf, size_t size, size_t n, FILE* fP)
{
  (void) buf;
  (void) size;
  (void) fP;
  return n / 2;
}

static void* noMemory(size_t size)
{
  (void) size;
  return NULL;
}

//
// listensOn - with this configuration the plugin comes up: this port, this path
//
static void listensOn(const char* config, int port, const char* path)
{
  char expected[64];

  testBrokerForget();
  COR_CHECK_INT(driverInit(config), BRIDGE_OK);
  snprintf(expected, sizeof(expected), "httpListen iotaisoxml %d\n", port);
  COR_CHECK_STR(testBrokerSaid(), expected);
  COR_CHECK_INT(testBrokerHttp("GET", path, NULL, NULL, NULL), 405);           // it is there
  COR_CHECK_INT(testBrokerHttp("GET", "/other", NULL, NULL, NULL), 404);
  driver.close();
}

COR_TEST(theSouthboundPort)
{
  const char* port99 = "{ \"iotaisoxml\": { \"southbound\": { \"port\": 99 } } }";

  listensOn(port99, 99, "/iot/isoxml");
  listensOn(NULL, 7896, "/iot/isoxml");               // iotagent-isoxml's
  listensOn("{}", 7896, "/iot/isoxml");
  listensOn("not JSON", 7896, "/iot/isoxml");
  listensOn("{ \"iotaisoxml\": 1 }", 7896, "/iot/isoxml");
  listensOn("{ \"iotaisoxml\": { \"southbound\": {} } }", 7896, "/iot/isoxml");

  //
  // A file that cannot be read: the same - the broker has read it, and said so if it could not
  //
  freadMock = halfRead;
  listensOn(port99, 7896, "/iot/isoxml");
  freadMock  = NULL;
  mallocMock = noMemory;
  listensOn(port99, 7896, "/iot/isoxml");
  mallocMock = NULL;

  driver = (BridgeDriver) { .abiVersion = BRIDGE_ABI_VERSION };
  bridgeRegister(&driver);
  COR_CHECK_INT(driver.init("/no/such/file", &testBroker), BRIDGE_OK);
  driver.close();

  char longPath[400];

  snprintf(longPath, sizeof(longPath), "{ \"iotaisoxml\": { \"southbound\": { \"path\": \"/%0255d\" } } }", 1);

  const char* badV[] =
  {
    "{ \"iotaisoxml\": { \"southbound\": { \"port\": 0 } } }",
    "{ \"iotaisoxml\": { \"southbound\": { \"port\": 65536 } } }",
    "{ \"iotaisoxml\": { \"southbound\": { \"port\": \"99\" } } }",
    "{ \"iotaisoxml\": { \"southbound\": { \"path\": 7 } } }",
    "{ \"iotaisoxml\": { \"southbound\": { \"path\": \"taskdata\" } } }",
    "{ \"iotaisoxml\": { \"southbound\": { \"path\": \"\" } } }",
    longPath
  };

  testBrokerForget();
  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_INT(driverInit(badV[ix]), BRIDGE_ERR);

  testBroker.abiVersion = 15;                         // a broker that serves no port for a plugin
  COR_CHECK_INT(driverInit(port99), BRIDGE_ERR);
  COR_CHECK_STR(testBrokerSaid(), "");
  testBroker.abiVersion = BRIDGE_ABI_VERSION;
  testBrokerAnswer      = BRIDGE_ERR;                 // the port is taken
  COR_CHECK_INT(driverInit(port99), BRIDGE_ERR);
  testBrokerAnswer      = BRIDGE_OK;

  listensOn("{ \"iotaisoxml\": { \"southbound\": { \"path\": \"/taskdata\" } } }", 7896, "/taskdata");
}



static int noThread(pthread_t* tidP, const pthread_attr_t* attrP, void* (*func)(void*), void* arg)
{
  (void) tidP;
  (void) attrP;
  (void) func;
  (void) arg;
  return 11;
}

COR_TEST(theMics)
{
  const char* badV[] =
  {
    "{ \"iotaisoxml\": { \"mics\": {} } }",
    "{ \"iotaisoxml\": { \"mics\": { \"url\": 7 } } }",
    "{ \"iotaisoxml\": { \"mics\": { \"url\": \"mics.example\" } } }",
    "{ \"iotaisoxml\": { \"mics\": { \"url\": \"http://mics.example\", \"authorizationEnv\": 7 } } }",
    "{ \"iotaisoxml\": { \"mics\": { \"url\": \"http://mics.example\", \"authorizationEnv\": \"ISOXML_TEST_NOT_SET\" } } }",
    "{ \"iotaisoxml\": { \"mics\": { \"url\": \"https://mics.example\", \"caFile\": \"/no/such/file\" } } }"
  };

  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_INT(driverInit(badV[ix]), BRIDGE_ERR);

  const char* good = "{ \"iotaisoxml\": { \"mics\": { \"url\": \"https://mics.example\", \"authorizationEnv\": \"ISOXML_TEST_AUTH\", \"insecure\": true } } }";

  setenv("ISOXML_TEST_AUTH", "Bearer 1", 1);
  COR_CHECK_INT(driverInit(good), BRIDGE_OK);
  driver.close();
  pthread_createMock = noThread;
  COR_CHECK_INT(driverInit(good), BRIDGE_ERR);
  driver.close();                                     // no thread to wait for
}



COR_TEST(dataChannelsOnly)
{
  COR_CHECK_INT(driverInit(NULL), BRIDGE_OK);
  testBrokerForget();

  COR_CHECK_INT(driver.channelTypedAdd("CTR", BridgeChannelTypeDataChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_OK);
  COR_CHECK_INT(driver.channelTypedAdd("TSK", BridgeChannelTypeAssetChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "channelStatusIn iotaisoxml TSK 1 the iotaisoxml bridge carries DataChannels only - a task data element is a record\n");

  testBrokerForget();
  testBroker.abiVersion = 11;                         // a broker with no channelStatusIn: the log has the reason
  COR_CHECK_INT(driver.channelTypedAdd("TSK", BridgeChannelTypeAssetChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "");

  COR_CHECK_INT(driver.channelAdd("*", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAddInfo("FRM", BridgeChannelTopic, BridgeDirectionIn, "[]"), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAddInfo("TSK", BridgeChannelTopic, BridgeDirectionIn, "[{\"key\":\"a\",\"value\":\"b\"}]"), BRIDGE_BAD_INPUT);

  const char* badV[] = { "", "T SK", "**", "TSK/A", "T-K", "0123456789012345678901234567890123456789012345678901234567890123" };
  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_INT(driver.channelAdd(badV[ix], BridgeChannelTopic, BridgeDirectionIn), BRIDGE_BAD_INPUT);

  COR_CHECK_INT(driver.channelDel("CTR"), BRIDGE_OK);
  COR_CHECK_INT(driver.channelDel("CTR"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.channelDel("TSK"), BRIDGE_NOT_FOUND);
  driver.close();                                     // the others with it
}
