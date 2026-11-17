/**
 * @file  test_main.c
 * @brief 测试入口：跑完所有用例并汇总
 */
#include "test_util.h"

int g_checks = 0;
int g_fails  = 0;

int main(void)
{
    static const test_case_t cases[] = {
        { "protocol", test_protocol },
        { "boxmap",   test_boxmap   },
        { "link",     test_link     },
        { "display",  test_display  },
        { "statemachine", test_sm   },
        { "integration", test_integration },
        { "vision_client", test_vision_client },
        { "screen_client", test_screen_client },
    };

    const int n = (int)(sizeof(cases) / sizeof(cases[0]));
    int failed_cases = 0;

    printf("=== SmartSorter F407 : host tests ===\n");

    for (int i = 0; i < n; i++) {
        int before = g_fails;
        printf("[ RUN  ] %s\n", cases[i].name);
        int rc = cases[i].fn();
        if (rc != 0) {
            failed_cases++;
            printf("[ FAIL ] %s (rc=%d)\n", cases[i].name, rc);
        } else if (g_fails != before) {
            failed_cases++;
            printf("[ FAIL ] %s\n", cases[i].name);
        } else {
            printf("[  OK  ] %s\n", cases[i].name);
        }
    }

    printf("-------------------------------------\n");
    printf("checks=%d  failures=%d  cases=%d  failed_cases=%d\n",
           g_checks, g_fails, n, failed_cases);

    if (g_fails == 0 && failed_cases == 0) {
        printf("ALL TESTS PASSED\n");
        return 0;
    }
    printf("TESTS FAILED\n");
    return 1;
}
