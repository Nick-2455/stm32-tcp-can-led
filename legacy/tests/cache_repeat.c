#include <stdint.h>
#include <stdio.h>

#define SCB_CCR_IC_Msk (1u << 17)
#define SCB_CCR_DC_Msk (1u << 16)

static struct { volatile uint32_t CCR; } scb;
#define SCB (&scb)

static unsigned calls, bad;

static void SCB_DisableICache(void)
{
    bad |= !(SCB->CCR & SCB_CCR_IC_Msk);
    calls = 10 * calls + 1;
    SCB->CCR &= ~SCB_CCR_IC_Msk;
}

static void SCB_DisableDCache(void)
{
    bad |= !(SCB->CCR & SCB_CCR_DC_Msk);
    calls = 10 * calls + 2;
    SCB->CCR &= ~SCB_CCR_DC_Msk;
}

#include "cache.h"

int main(void)
{
    unsigned failures = 0, total = 0;
    const uint32_t backgrounds[] = {
        0, 1u << 3, 1u << 4, 1u << 8, 1u << 9,
        (1u << 3) | (1u << 4) | (1u << 8) | (1u << 9),
    };
    const unsigned expected[] = {0, 2, 1, 12};

    for (unsigned b = 0; b < 6; b++) {
        for (unsigned s = 0; s < 4; s++) {
            SCB->CCR = backgrounds[b] | (s << 16);
            calls = bad = 0;
            board_disable_caches();
            failures += bad || calls != expected[s] || SCB->CCR != backgrounds[b];
            total++;

            calls = bad = 0;
            board_disable_caches();
            failures += bad || calls || SCB->CCR != backgrounds[b];
            total++;
        }
    }

    printf("%u/%u checks passed\n", total - failures, total);
    return failures ? 1 : 0;
}
