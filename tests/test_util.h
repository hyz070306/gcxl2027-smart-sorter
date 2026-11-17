/**
 * @file  test_util.h
 * @brief 极简测试宏（不引第三方框架，gcc 直接编）
 */
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <stdio.h>

extern int g_checks;
extern int g_fails;

#define CHECK(cond)                                                      \
    do {                                                                 \
        g_checks++;                                                      \
        if (!(cond)) {                                                   \
            g_fails++;                                                   \
            printf("    FAIL  %s:%d   %s\n", __FILE__, __LINE__, #cond); \
        }                                                                \
    } while (0)

#define CHECK_EQ(a, b)                                                   \
    do {                                                                 \
        g_checks++;                                                      \
        long _va = (long)(a), _vb = (long)(b);                           \
        if (_va != _vb) {                                                \
            g_fails++;                                                   \
            printf("    FAIL  %s:%d   %s=%ld != %s=%ld\n",               \
                   __FILE__, __LINE__, #a, _va, #b, _vb);                \
        }                                                                \
    } while (0)

/* 每个测试函数：返回 0 = 通过 */
typedef int (*test_fn)(void);

typedef struct {
    const char *name;
    test_fn     fn;
} test_case_t;

int test_protocol(void);
int test_boxmap(void);
int test_sm(void);
int test_link(void);
int test_display(void);
int test_integration(void);
int test_vision_client(void);
int test_screen_client(void);

#endif /* TEST_UTIL_H */
