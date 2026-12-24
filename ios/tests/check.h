#pragma once
#include <stdio.h>

static int failures;
#define CHECK(c) \
  do { \
    if (!(c)) { \
      failures++; \
      printf("  %s:%d: %s\n", __FILE__, __LINE__, #c); \
    } \
  } while (0)
#define RUN(test) \
  do { \
    int before = failures; \
    test(); \
    printf("%s %s\n", failures == before ? "ok  " : "FAIL", #test); \
  } while (0)
#define FINISH() \
  do { \
    printf("%d failed checks\n", failures); \
    return failures != 0; \
  } while (0)
