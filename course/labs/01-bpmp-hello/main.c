#include <stdint.h>

#ifndef EXERCISE_DELAY_5S
#define EXERCISE_DELAY_5S 0
#endif
#ifndef EXERCISE_RCM_REBOOT
#define EXERCISE_RCM_REBOOT 0
#endif

#if EXERCISE_DELAY_5S
#define LAB_DELAY_US 5000000u
#else
#define LAB_DELAY_US 2000000u
#endif

#if EXERCISE_RCM_REBOOT
#define PMC_BOOT_VAL 2u
#else
#define PMC_BOOT_VAL 0u
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define TMRUS_CNTR_1US  0x60005010u
#define PMC_CNTRL       0x7000E400u
#define PMC_SCRATCH0    0x7000E450u
#define PMC_SCRATCH49   0x7000E564u /* Free scratch register for lab markers */

static void udelay(uint32_t us) {
    uint32_t start = REG32(TMRUS_CNTR_1US);
    while ((uint32_t)(REG32(TMRUS_CNTR_1US) - start) < us) {}
}

void bpmp_main(void) {
    /* Write a recognizable marker to PMC_SCRATCH49 */
    REG32(PMC_SCRATCH49) = 0xBEEF0001u;

    /* Wait using the 1 MHz hardware timer */
    udelay(LAB_DELAY_US);

    /* Reboot cleanly back to Hekate (or RCM if EXERCISE_RCM_REBOOT=1) */
    REG32(PMC_SCRATCH0) = PMC_BOOT_VAL;
    REG32(PMC_CNTRL) |= (1u << 4);
    while (1) {}
}

