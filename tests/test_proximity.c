#include "proximity.h"
#include "app.h"

#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* A pulse must outlast the client debounce so it becomes one press event. */
_Static_assert(PROXIMITY_PULSE_MS > APP_DEBOUNCE_MS, "pulse shorter than debounce");

static void range(void)
{
    CHECK(!proximity_is_near(0U));     /* no echo / timeout */
    CHECK(!proximity_is_near(115U));   /* closer than ~2 cm */
    CHECK(proximity_is_near(116U));    /* ~2 cm */
    CHECK(proximity_is_near(1160U));   /* ~20 cm */
    CHECK(!proximity_is_near(1161U));  /* farther than 20 cm */
}

static void entering_object_gives_one_pulse(void)
{
    struct proximity p;
    proximity_init(&p);
    CHECK(!proximity_update(&p, false, 1000U));
    CHECK(proximity_update(&p, true, 1065U));
    CHECK(proximity_update(&p, true, 1065U + PROXIMITY_PULSE_MS - 1U));
    CHECK(!proximity_update(&p, true, 1065U + PROXIMITY_PULSE_MS));
    /* Object stays close: no further pulse. */
    CHECK(!proximity_update(&p, true, 5000U));
    CHECK(p.events == 1U);
}

static void brief_gap_does_not_retrigger(void)
{
    struct proximity p;
    proximity_init(&p);
    CHECK(proximity_update(&p, true, 0U));
    CHECK(!proximity_update(&p, true, 500U));
    CHECK(!proximity_update(&p, false, 600U));
    CHECK(!proximity_update(&p, false, 600U + PROXIMITY_REARM_MS - 1U));
    CHECK(!proximity_update(&p, true, 600U + PROXIMITY_REARM_MS - 1U));
    CHECK(p.events == 1U);
}

static void leaving_then_returning_retriggers(void)
{
    struct proximity p;
    proximity_init(&p);
    CHECK(proximity_update(&p, true, 0U));
    CHECK(!proximity_update(&p, false, 200U));
    CHECK(!proximity_update(&p, false, 200U + PROXIMITY_REARM_MS));
    CHECK(proximity_update(&p, true, 200U + PROXIMITY_REARM_MS + 65U));
    CHECK(p.events == 2U);
}

static void timer_prescaler(void)
{
    /* main: PCLK1 = 54 MHz with APB1 /4, so TIM2 runs at 108 MHz. */
    CHECK(proximity_tim_prescaler(54000000U, true) == 107U);
    /* Richi's standalone test: HSI 16 MHz, APB1 /1. */
    CHECK(proximity_tim_prescaler(16000000U, false) == 15U);
}

int main(void)
{
    range();
    entering_object_gives_one_pulse();
    brief_gap_does_not_retrigger();
    leaving_then_returning_retriggers();
    timer_prescaler();
    if (failures) return EXIT_FAILURE;
    puts("PASS proximity: range, single pulse, re-arm and TIM2 prescaler");
    return EXIT_SUCCESS;
}
