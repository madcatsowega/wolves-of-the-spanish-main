#ifndef CORSAIR_AUX_DMA_H
#define CORSAIR_AUX_DMA_H

#include <stdint.h>
#include "corsair_aux_proto.h"

/* JZ4760B DMAGP1 (0x13220000): silicon-verified bidirectional DDR2 <-> TCSM1 2D DMA */
#define DMAGP1_DHA   (*(volatile uint32_t *)0x13220000U)
#define DMAGP1_DCS   (*(volatile uint32_t *)0x13220004U)
#define GP_STRD(TST, FRM, TDT) \
    ((((uint32_t)(TST) & 0x3FFFU) << 16) | (((uint32_t)(FRM) & 3U) << 14) | ((uint32_t)(TDT) & 0x3FFFU))
#define GP_UNIT(TAG, TRN, NUM) \
    ((((uint32_t)(TAG) & 1U) << 31) | (((uint32_t)(TRN) & 0x7FFFU) << 16) | ((uint32_t)(NUM) & 0xFFFFU))

/* Strict JZ4760B bus safety:
 * - ALWAYS poll (DMAGP1_DCS & 4U) != 0 before starting
 * - NEVER write 0x2 to DMAGP1_DCS (wedges AHB1!)
 * - Read barrier after DCS=1 before polling ENDF */
static inline void gp1_xfer(uint32_t tsa, uint32_t tda, uint32_t src_strd,
                            uint32_t dst_strd, uint32_t row_bytes, uint32_t total_bytes)
{
    while (!(DMAGP1_DCS & 4U)) {}
    CORSAIR_DESC_VA[0] = tsa;
    CORSAIR_DESC_VA[1] = tda;
    CORSAIR_DESC_VA[2] = GP_STRD(src_strd, 0, dst_strd);
    CORSAIR_DESC_VA[3] = GP_UNIT(1, row_bytes, total_bytes);
    DMAGP1_DHA = CORSAIR_DESC_PA;
    DMAGP1_DCS = 1U;
    (void)DMAGP1_DHA;
    while (!(DMAGP1_DCS & 4U)) {}
}

static inline void gp1_copy_linear(uint32_t src_pa, uint32_t dst_pa, uint32_t nbytes)
{
    if (nbytes == 0U) return;
    uint32_t len = (nbytes + 15U) & ~15U;
    gp1_xfer(src_pa, dst_pa, len, len, len, len);
}

#endif /* CORSAIR_AUX_DMA_H */
