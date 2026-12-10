#ifndef TCP_BOARD_CACHE_H
#define TCP_BOARD_CACHE_H

/* Include after the CMSIS core definitions. */
static inline void board_disable_caches(void)
{
    /* Legacy CMSIS performs maintenance even when the cache is already off. */
    if (SCB->CCR & SCB_CCR_IC_Msk) SCB_DisableICache();
    if (SCB->CCR & SCB_CCR_DC_Msk) SCB_DisableDCache();
}

#endif
