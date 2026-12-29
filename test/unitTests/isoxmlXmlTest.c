//
// FILE            isoxmlXmlTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// Task data XML as JSON and back. What is well-formed, and what a character is: XML 1.0
//
#include <stdio.h>                                    // snprintf
#include <stdlib.h>                                   // malloc, free, rand_r
#include <string.h>                                   // memcpy, strlen, strcmp, strncmp
#include <time.h>                                     // clock_gettime

#include "corAlloc/corAllocBufferInit.h"              // corAllocBufferInit
#include "corAlloc/corAllocBufferReset.h"             // corAllocBufferReset
#include "corJson/CorJson.h"                          // CorJson
#include "corJson/corJsonCreate.h"                    // corJsonCreate
#include "corJson/corJsonParse.h"                     // corJsonParse
#include "corJson/corJsonRender.h"                    // corJsonFastRender
#include "corJson/corJsonRenderSize.h"                // corJsonFastRenderSize

#include "../../src/isoxmlXml.h"                      // isoxml*
#include "mocks.h"                                    // corTree*Mock, reallocMock
#include "isoxmlTest.h"                               // COR_TEST, COR_CHECK*



//
// parsed - XML as "<root>:<JSON>", or why not. In memory of just its size: a read past it is seen by the sanitizers
//
static const char* parsed(const char* xml)
{
  static char out[16 * 1024];
  static char why[256];
  char        buf[8 * 1024];
  int         len   = strlen(xml);
  char*       exact = malloc(len + 1);
  CorAlloc    ka;

  memcpy(exact, xml, len + 1);
  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");
  why[0] = 0;

  CorNode* rootP = isoxmlParse(&ka, exact, why, sizeof(why));

  if (rootP != NULL)
  {
    int at = snprintf(out, sizeof(out), "%s:", rootP->name);

    COR_CHECK_STR(why, "");
    rootP->name = NULL;
    if (corJsonFastRenderSize(rootP) < (int) sizeof(out) - at)
      corJsonFastRender(rootP, &out[at]);
    else
      snprintf(&out[at], sizeof(out) - at, "(long)");
  }
  else
    COR_CHECK(why[0] != 0);

  corAllocBufferReset(&ka, false);
  free(exact);
  return (rootP != NULL) ? out : why;
}



COR_TEST(taskData)
{
  COR_CHECK_STR(parsed("<R/>"), "R:{}");
  COR_CHECK_STR(parsed("<R></R>"), "R:{}");
  COR_CHECK_STR(parsed("<R ></R >"), "R:{}");
  COR_CHECK_STR(parsed("<R A='1' B = \"2\"\n\tC=\"it's\"/>"), "R:{\"A\":\"1\",\"B\":\"2\",\"C\":\"it's\"}");
  COR_CHECK_STR(parsed("<?xml version=\"1.0\"?>\r\n<!DOCTYPE x SYSTEM \"a.dtd\"><!-- <x> --> <R><!----><T A=\"1\"><P/>text<P B=\"\"></P></T><![CDATA[<x>]]><T/><U/></R> <!-- end -->\n"),
                "R:{\"T\":[{\"A\":\"1\",\"P\":[{},{\"B\":\"\"}]},{}],\"U\":[{}]}");
  COR_CHECK_STR(parsed("\xEF\xBB\xBF<?xml version=\"1.0\" encoding=\"UTF-8\"?><R/>"), "R:{}");         // a byte order mark: many editors write it
  COR_CHECK_STR(parsed("<ns:R-1.a_b x:y='1'/>"), "ns:R-1.a_b:{\"x:y\":\"1\"}");
}



COR_TEST(references)
{
  COR_CHECK_STR(parsed("<R A='&lt;&gt;&amp;&quot;&apos;'/>"), "R:{\"A\":\"<>&\\\"'\"}");
  COR_CHECK_STR(parsed("<R A='&amp;lt;'/>"), "R:{\"A\":\"&lt;\"}");
  COR_CHECK_STR(parsed("<R A='&#65;&#x41;&#x6a;&#xe9;&#x20AC;&#x1F69C;'/>"), "R:{\"A\":\"AAj\xc3\xa9\xe2\x82\xac\xf0\x9f\x9a\x9c\"}");
  COR_CHECK_STR(parsed("<R A='&#9;&#10;&#13;'/>"), "R:{\"A\":\"\\t\\n\\r\"}");
  COR_CHECK_STR(parsed("<R A='&#x7f;&#x7ff;&#x800;&#xD7FF;&#xE000;&#xFFFD;&#x10000;&#x10FFFF;'/>"),
                "R:{\"A\":\"\x7f\xdf\xbf\xe0\xa0\x80\xed\x9f\xbf\xee\x80\x80\xef\xbf\xbd\xf0\x90\x80\x80\xf4\x8f\xbf\xbf\"}");

  const char* badV[] =
  {
    "&", "&;", "&lt", "&nbsp;", "&LT;", "&lt &gt;", "&#;", "&#x;", "&#xg;", "&#6 5;", "&#+65;", "&#-1;", "&# 65;", "&#x0x41;", "&#X41;", "&#65", "<",
    "&#0;", "&#1;", "&#8;", "&#x1F;", "&#xB;", "&#xD800;", "&#xDFFF;", "&#xFFFE;", "&#xFFFF;", "&#x110000;", "&#99999999999999999999;"       // no characters of XML's
  };

  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
  {
    char xml[64];

    snprintf(xml, sizeof(xml), "<R Abc='%s'/>", badV[ix]);
    COR_CHECK_STR(parsed(xml), "element R, attribute Abc: a '<' or a reference that is not known");
  }
}



COR_TEST(whatIsNoXml)
{
  const char* v[][2] =
  {
    { "",                       "no root element" },
    { "<!-- a -->",             "no root element" },
    { "a",                      "text outside the root element" },
    { "<R/>a",                  "text outside the root element" },
    { "{\"a\":1}",              "text outside the root element" },
    { "<",                      "a '<' that starts no element" },
    { "< R/>",                  "a '<' that starts no element" },
    { "<R",                     "a '<' that starts no element" },
    { "<R!",                    "a '<' that starts no element" },
    { "<R/",                    "a '/' in a start tag that is not '/>'" },
    { "<R/a>",                  "a '/' in a start tag that is not '/>'" },
    { "<R>",                    "element R does not end" },
    { "<R><T></T>",             "element R does not end" },
    { "<R><T>",                 "element T does not end" },
    { "</R>",                   "an end tag that does not match its start tag" },
    { "<R></T>",                "an end tag that does not match its start tag" },
    { "<R></Ra>",               "an end tag that does not match its start tag" },
    { "<Ra></R>",               "an end tag that does not match its start tag" },
    { "<R></R",                 "an end tag that does not match its start tag" },
    { "<R></R A='1'>",          "an end tag that does not match its start tag" },
    { "<R/><R/>",               "a second root element" },
    { "<R ",                    "element R: an attribute that is not name=\"value\"" },
    { "<R /",                   "element R: an attribute that is not name=\"value\"" },
    { "<R A>",                  "element R: an attribute that is not name=\"value\"" },
    { "<R A",                   "element R: an attribute that is not name=\"value\"" },
    { "<R ='1'/>",              "element R: an attribute that is not name=\"value\"" },
    { "<R A=",                  "element R: an attribute value without quotes" },
    { "<R A=1/>",               "element R: an attribute value without quotes" },
    { "<R A='1",                "element R: an attribute value that does not end" },
    { "<R A='1\"/>",            "element R: an attribute value that does not end" },
    { "<R A='1'B='2'/>",        "element R, attribute A: no space after it" },
    { "<R A='1'",               "element R, attribute A: no space after it" },
    { "<R A='1' A='2'/>",       "element R: attribute A twice" },
    { "<R T='1'><T/></R>",      "element R: a child element and an attribute both named T" },
    { "<?xml",                  "a processing instruction that does not end" },
    { "<?>",                    "a processing instruction that does not end" },
    { "<!-- a",                 "a comment that does not end" },
    { "<!-->",                  "a comment that does not end" },
    { "<!--->",                 "a comment that does not end" },
    { "<R><![CDATA[ a</R>",     "a CDATA section that does not end" },
    { "<!DOCTYPE x",            "a DOCTYPE that does not end, or has an internal subset" },
    { "<!DOCTYPE x [<!ENTITY a 'b'>]><R/>", "a DOCTYPE that does not end, or has an internal subset" }
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
    COR_CHECK_STR(parsed(v[ix][0]), v[ix][1]);

  //
  // 32 deep, not 33
  //
  char xml[1024];
  for (int depth = 32; depth <= 33; depth++)
  {
    int at = 0;
    for (int ix = 0; ix < depth; ix++)
      at += snprintf(&xml[at], sizeof(xml) - at, "<R>");
    for (int ix = 0; ix < depth; ix++)
      at += snprintf(&xml[at], sizeof(xml) - at, "</R>");
    COR_CHECK((strcmp(parsed(xml), "elements nested deeper than 32") == 0) == (depth == 33));
  }

  //
  // Task data cut anywhere is none
  //
  const char* whole = "<?xml version='1.0'?><!DOCTYPE a><R V='4'><!-- c --><T A='T&amp;1' B=\"&#65;\"><P A='1'/><![CDATA[x]]></T></R>";
  COR_CHECK_STR(parsed(whole), "R:{\"V\":\"4\",\"T\":[{\"A\":\"T&1\",\"B\":\"A\",\"P\":[{\"A\":\"1\"}]}]}");
  for (int cut = 0; cut < (int) strlen(whole); cut++)
  {
    memcpy(xml, whole, cut);
    xml[cut] = 0;
    COR_CHECK(strncmp(parsed(xml), "R:", 2) != 0);
  }

  // and noise, of what XML is made of
  static const char* partV[] = { "<", ">", "/>", "</", "R", "T", "A='1'", "B=\"", "'", "\"", " ", "=", "&", ";", "&lt;", "<!--", "-->", "<?", "?>", "<![CDATA[", "]]>", "<!", "[", "\xff", "&#", "x", "<R>", "</R>", "<T>", "</T>" };
  unsigned int       seed    = 4;
  for (int round = 0; round < 50000; round++)
  {
    int at = (rand_r(&seed) % 2) ? snprintf(xml, sizeof(xml), "<R>") : 0;
    for (int ix = rand_r(&seed) % 20; ix > 0; ix--)
      at += snprintf(&xml[at], sizeof(xml) - at, "%s", partV[rand_r(&seed) % (sizeof(partV) / sizeof(partV[0]))]);
    xml[at] = 0;
    parsed(xml);
  }
}



//
// An element of many names - 256, attributes and tags together, not 257 - and of any number of children of one tag
//
COR_TEST(onlySoManyNames)
{
  static char xml[1100 * 1000];

  for (int names = 256; names <= 257; names++)
  {
    for (int attributes = 0; attributes <= names; attributes += (attributes == 0) ? 100 : names - 100)
    {
      int at = snprintf(xml, sizeof(xml), "<R");
      for (int ix = 0; ix < attributes; ix++)
        at += snprintf(&xml[at], sizeof(xml) - at, " a%d=''", ix);
      at += snprintf(&xml[at], sizeof(xml) - at, ">");
      for (int ix = attributes; ix < names; ix++)
        at += snprintf(&xml[at], sizeof(xml) - at, "<a%d/><a%d/>", ix, ix);
      snprintf(&xml[at], sizeof(xml) - at, "</R>");
      if (names == 256)
        COR_CHECK(strncmp(parsed(xml), "R:{", 3) == 0);
      else
        COR_CHECK_STR(parsed(xml), (attributes == 257) ? "element R has more than 256 attributes" : "element R has more than 256 attributes and kinds of children");
    }
  }

  //
  // What the southbound port takes, all of it names: it took seconds of CPU
  //
  for (int kind = 0; kind < 2; kind++)
  {
    struct timespec from, to;
    int             at = snprintf(xml, sizeof(xml), (kind == 0) ? "<R" : "<R>");

    for (int ix = 0; at < 1000 * 1000; ix++)
      at += snprintf(&xml[at], sizeof(xml) - at, (kind == 0) ? " a%x=''" : "<a%x/>", ix);
    snprintf(&xml[at], sizeof(xml) - at, (kind == 0) ? "/>" : "</R>");
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &from);
    parsed(xml);
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &to);
    COR_CHECK(to.tv_sec - from.tv_sec < 2);
  }
}



//
// rendered - a JSON object as an element, or why not
//
static const char* rendered(const char* tag, const char* json)
{
  static char out[4096];
  char        copy[2048];
  char        buf[8 * 1024];
  char        why[256] = "";
  char*       xml      = NULL;
  int         len      = 0;
  int         size     = 0;
  CorAlloc    ka;
  CorJson     cj;

  snprintf(copy, sizeof(copy), "%s", json);
  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");
  corJsonCreate(&cj, &ka);

  bool r = isoxmlRender(tag, corJsonParse(&cj, copy), &xml, &len, &size, why, sizeof(why));

  if (r == true)
    COR_CHECK_INT(len, strlen(xml));
  snprintf(out, sizeof(out), "%s", (r == true) ? xml : why);
  free(xml);
  corAllocBufferReset(&ka, false);
  return out;
}

COR_TEST(jsonAsTaskData)
{
  COR_CHECK_STR(rendered("TSK", "{}"), "<TSK/>");
  COR_CHECK_STR(rendered("TSK", "{\"@deviceId\":\"x\",\"A\":\"T1\",\"B\":42,\"C\":true,\"D\":false,\"E\":-1.5}"), "<TSK A=\"T1\" B=\"42\" C=\"1\" D=\"0\" E=\"-1.5\"/>");
  COR_CHECK_STR(rendered("TSK", "{\"PAN\":[{\"A\":\"1\",\"ASP\":{\"B\":2}},{}],\"A\":\"T1\",\"@x\":[1],\"E\":[]}"), "<TSK A=\"T1\"><PAN A=\"1\"><ASP B=\"2\"/></PAN><PAN/></TSK>");
  COR_CHECK_STR(rendered("T", "{\"A\":\"<>&\\\"'\\n\\r\\t\xc3\xa9\"}"), "<T A=\"&lt;&gt;&amp;&quot;'&#10;&#13;&#9;\xc3\xa9\"/>");
  COR_CHECK_STR(rendered("T", "{\"A\":0.1,\"B\":0.30000000000000004,\"C\":1e300,\"D\":100000.5}"), "<T A=\"0.1\" B=\"0.30000000000000004\" C=\"1e+300\" D=\"100000.5\"/>");

  COR_CHECK_STR(rendered("T", "{\"A\":null}"),          "T.A: null is no attribute");
  COR_CHECK_STR(rendered("T", "{\"A\":[\"1\"]}"),       "T.A: a child element is an object");
  COR_CHECK_STR(rendered("T", "{\"A\":[{},1]}"),        "T.A: a child element is an object");
  COR_CHECK_STR(rendered("T", "{\"P\":{\"A\":null}}"),  "P.A: null is no attribute");
  COR_CHECK_STR(rendered("T", "{\"P\":[{\"A\":null}]}"), "P.A: null is no attribute");
  COR_CHECK_STR(rendered("T", "{\"a b\":1}"),           "T: 'a b' is no attribute name");
  COR_CHECK_STR(rendered("T", "{\"\":1}"),              "T: '' is no attribute name");
  COR_CHECK_STR(rendered("T", "{\"1a\":1}"),            "T: '1a' is no attribute name");
  COR_CHECK_STR(rendered("T", "{\"-a\":1}"),            "T: '-a' is no attribute name");
  COR_CHECK_STR(rendered("T", "{\".a\":1}"),            "T: '.a' is no attribute name");
  COR_CHECK_STR(rendered("T", "{\"a>b\":{}}"),          "'a>b' is no element name");
  COR_CHECK_STR(rendered("T><X", "{}"),                 "'T><X' is no element name");
  COR_CHECK_STR(rendered("T", "{\"A\":\"a\\u0001b\"}"), "T.A: a control character, which XML has no way to write");
}



// -----------------------------------------------------------------------------
//
// Out of memory: the nth allocation from now on
//
static int  failAt = 0;
static bool failed = false;

static bool fails(void)
{
  if ((failAt == 0) || (--failAt > 0))
    return false;
  failed = true;
  return true;
}

static CorNode* objectFails(CorAlloc* kaP, const char* name)                     { return fails() ? NULL : __real_corTreeObject(kaP, name); }
static CorNode* arrayFails(CorAlloc* kaP, const char* name)                      { return fails() ? NULL : __real_corTreeArray(kaP, name); }
static CorNode* stringFails(CorAlloc* kaP, const char* name, const char* value)  { return fails() ? NULL : __real_corTreeString(kaP, name, value); }
static void*    reallocFails(void* p, size_t size)                               { return fails() ? NULL : __real_realloc(p, size); }

COR_TEST(noMemory)
{
  int n;

  corTreeObjectMock = objectFails;
  corTreeArrayMock  = arrayFails;
  corTreeStringMock = stringFails;
  for (n = 1; ; n++)                                  // R, V, T's array, T, A
  {
    failed = false;
    failAt = n;
    const char* s = parsed("<R V='1'><T A='1'/></R>");
    failAt = 0;
    if (failed == false)
      break;
    COR_CHECK_STR(s, "out of memory");
  }
  COR_CHECK_INT(n, 6);
  corTreeObjectMock = NULL;
  corTreeArrayMock  = NULL;
  corTreeStringMock = NULL;

  //
  // The text: wherever the buffer has to grow. Its first 1024 bytes end somewhere else each time
  //
  reallocMock = reallocFails;
  COR_CHECK_INT(failAt, 0);
  for (int pad = 878; pad < 1024; pad++)
  {
    for (failAt = 1; failAt <= 2; failAt++)
    {
      static char json[2048];
      int         nth = failAt;

      snprintf(json, sizeof(json), "{\"A\":\"%0*d\",\"B\":\"&\",\"PAN\":[{\"A\":\"1\"}],\"P\":{\"C\":\"%0100d\"}}", pad, 0, 0);
      failed = false;
      COR_CHECK_STR(rendered("TSK", json), "out of memory");
      COR_CHECK(failed);
      failAt = nth;
    }
    failAt = 0;
  }
}
