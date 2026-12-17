#ifndef CLIENT_PROXIMITY_H
#define CLIENT_PROXIMITY_H

/* HC-SR04 presence logic, hardware-free so the host tests can run it.
   An object entering 2-20 cm acts like one press of the USER button. */

#include <stdbool.h>
#include <stdint.h>

#define PROXIMITY_MIN_US 116U     /* ~2 cm (58 us per cm, round trip) */
#define PROXIMITY_MAX_US 1160U    /* ~20 cm */
#define PROXIMITY_PERIOD_MS 65U   /* HC-SR04 needs >= 60 ms between triggers */
#define PROXIMITY_PULSE_MS 100U   /* outlasts APP_DEBOUNCE_MS: one press event */
#define PROXIMITY_REARM_MS 300U   /* object must be away this long to fire again */

struct proximity {
    bool armed;
    bool far_seen;
    uint32_t far_since;
    bool pulsing;
    uint32_t pulse_since;
    uint32_t events;
};

static inline void proximity_init(struct proximity *p)
{
    *p = (struct proximity){ .armed = true };
}

static inline bool proximity_is_near(uint32_t echo_us)
{
    return echo_us >= PROXIMITY_MIN_US && echo_us <= PROXIMITY_MAX_US;
}

/* Returns the virtual button level: high for PROXIMITY_PULSE_MS after an object enters. */
static inline bool proximity_update(struct proximity *p, bool near, uint32_t now)
{
    if (near) {
        p->far_seen = false;
        if (p->armed) {
            p->armed = false;
            p->pulsing = true;
            p->pulse_since = now;
            p->events++;
        }
    } else {
        if (!p->far_seen) {
            p->far_seen = true;
            p->far_since = now;
        }
        if (!p->armed && now - p->far_since >= PROXIMITY_REARM_MS) p->armed = true;
    }
    if (p->pulsing && now - p->pulse_since >= PROXIMITY_PULSE_MS) p->pulsing = false;
    return p->pulsing;
}

/* TIM2 prescaler for 1 us ticks; APB1 timers run at 2x PCLK1 when APB1 is divided. */
static inline uint32_t proximity_tim_prescaler(uint32_t pclk1_hz, bool apb1_divided)
{
    uint32_t timer_hz = apb1_divided ? 2U * pclk1_hz : pclk1_hz;
    return timer_hz / 1000000U - 1U;
}

#endif
