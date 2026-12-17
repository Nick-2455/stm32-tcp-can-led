#define main original_main
#include "test_link.c"
#undef main
int main(void) {
    struct netif n = {0};
    negotiation_started = true;
    for (unsigned m = 0; m < 4; ++m) {
        bsr = 0x24U;
        scsr = (m & 1U ? 4U : 0U) | (m & 2U ? 16U : 0U);
        fail_at = 0; link_mode = 0; n.flags = NETIF_FLAG_BROADCAST;
        poll(&n);
        unsigned mode = link_mode, speed = eth.Init.Speed, duplex = eth.Init.DuplexMode;
        assert(mode == (1U | (m & 1U ? 2U : 0U) | (m & 2U ? 4U : 0U)));
        for (fail_at = 1; fail_at <= 3; ++fail_at) {
            unsigned a = starts, b = stops, c = configs, d = changes;
            unsigned flags = n.flags;
            for (unsigned repeat = 0; repeat < 5; ++repeat) poll(&n);
            assert(starts == a && stops == b && configs == c && changes == d);
            assert(n.flags == flags && link_mode == mode);
            assert(eth.Init.Speed == speed && eth.Init.DuplexMode == duplex);
        }
        fail_at = 0; bsr = 4U; poll(&n);
        assert(!link_mode && !netif_is_up(&n) && !netif_is_link_up(&n));
        bsr = 0x24U;
        for (fail_at = 1; fail_at <= 3; ++fail_at) {
            unsigned a = starts, b = stops, c = configs, d = changes;
            poll(&n);
            assert(starts == a && stops == b && configs == c && changes == d);
            assert(!link_mode && n.flags == NETIF_FLAG_BROADCAST);
        }
        fail_at = 0; poll(&n);
        assert(link_mode == mode && eth.Init.Speed == speed && eth.Init.DuplexMode == duplex);
        assert(netif_is_up(&n) && netif_is_link_up(&n));
    }
    puts("PASS 4 modes: 60 live read errors, 12 down-state errors, negotiation loss/recovery");
    return 0;
}
