/* Preserve the classroom LAN8742A negotiation and latch handling. */
#include <assert.h>
#include <stdio.h>
#include "../common/lan8742.h"

static unsigned reads, fail_at;
static uint32_t bsr, scsr;

static int read_register(uint16_t address, uint32_t *value)
{
    ++reads;
    if (reads == fail_at) return 0;
    if (reads <= 2) {
        assert(address == 0x01U);
        *value = reads == 1 ? 0U : bsr;
    } else {
        assert(reads == 3 && address == 0x1fU);
        *value = scsr;
    }
    return 1;
}

int main(void)
{
    assert((PHY_AUTONEGOTIATION | PHY_RESTART_AUTONEGOTIATION) == 0x1200U);
    bsr = 0x24U;
    for (unsigned mode = 0; mode < 4; ++mode) {
        reads = 0;
        scsr = (mode & 1U ? 0x4U : 0U) | (mode & 2U ? 0x10U : 0U);
        int expected = LAN8742_MODE_READY | (mode & 1U ? LAN8742_MODE_10M : 0U) |
                       (mode & 2U ? LAN8742_MODE_FULL : 0U);
        assert(lan8742_link_mode(read_register) == expected && reads == 3);
    }
    for (unsigned status = 0; status < 2; ++status) {
        reads = 0;
        bsr = status ? 4U : 0U;
        assert(lan8742_link_mode(read_register) == 0U && reads == 2);
    }
    bsr = 0x24U;
    for (fail_at = 1; fail_at <= 3; ++fail_at) {
        reads = 0;
        assert(lan8742_link_mode(read_register) == LAN8742_MODE_UNREADABLE && reads == fail_at);
    }
    puts("PASS LAN8742A modes, negotiation, BSR latch and MDIO errors");
    return 0;
}
