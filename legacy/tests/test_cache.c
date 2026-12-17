#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SCB_CCR_IC_Msk (1UL << 17)
#define SCB_CCR_DC_Msk (1UL << 16)
#define CCR_STKALIGN (1UL << 9)

static struct { volatile uint32_t CCR; } fake_scb;
#define SCB (&fake_scb)

static char calls[3];
static size_t call_count;
static bool called_while_disabled;

static void disable_cache(char cache, uint32_t mask)
{
    if (call_count < sizeof calls - 1) calls[call_count] = cache;
    ++call_count;
    if (!(SCB->CCR & mask)) called_while_disabled = true;
    SCB->CCR &= ~mask;
}

static void SCB_DisableICache(void) { disable_cache('I', SCB_CCR_IC_Msk); }
static void SCB_DisableDCache(void) { disable_cache('D', SCB_CCR_DC_Msk); }

#include "../common/cache.h"

int main(void)
{
    static const struct {
        const char *name;
        uint32_t enabled;
        const char *expected_calls;
    } cases[] = {
        {"both disabled", 0, ""},
        {"I-cache only", SCB_CCR_IC_Msk, "I"},
        {"D-cache only", SCB_CCR_DC_Msk, "D"},
        {"both enabled", SCB_CCR_IC_Msk | SCB_CCR_DC_Msk, "ID"},
    };
    int failed = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        SCB->CCR = CCR_STKALIGN | cases[i].enabled;
        memset(calls, 0, sizeof calls);
        call_count = 0;
        called_while_disabled = false;

        board_disable_caches();

        if (SCB->CCR != CCR_STKALIGN || called_while_disabled ||
            call_count != strlen(cases[i].expected_calls) ||
            strcmp(calls, cases[i].expected_calls) != 0) {
            fprintf(stderr, "FAIL cache startup (%s): expected calls \"%s\", got \"%s\" (%zu); "
                            "called while disabled: %s; final CCR: 0x%08lx\n",
                    cases[i].name, cases[i].expected_calls, calls, call_count,
                    called_while_disabled ? "yes" : "no", (unsigned long)SCB->CCR);
            failed = 1;
        } else {
            printf("PASS cache startup (%s)\n", cases[i].name);
        }
    }
    return failed;
}
