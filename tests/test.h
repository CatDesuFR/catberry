// A tiny test harness: CHECK counts failures and says where they were.
#pragma once

#include <cstdio>

extern int g_checks, g_failures;

#define CHECK(expr)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(expr)) {                                                           \
            ++g_failures;                                                        \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
        }                                                                        \
    } while (0)

// Each test file defines one of these; tests/main.cpp lists them.
void testMain();
void testStore();
void testFind();
void testCdp();
void testRpc();
void testShortcuts();
void testMedia();
void testCovers();
void testEdits();
void testLaunchHint();
void testStoreConcurrent();
void testLaunchGuard();
void testThemes();
