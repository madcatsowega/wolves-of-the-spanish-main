/*
 * Bare-metal JZ4760B 330 MHz AUX Core Main Loop for Corsair+
 * Handles:
 *   - CORSAIR_CMD_LOAD_WTEX : Loads 4 KB capillary ripple texture into 1-cycle TCSM1
 *   - CORSAIR_CMD_GFX_BANDS : Band-split 3D rasterizer with 4-row TCSM1 Color+Z16 strips
 *   - CORSAIR_CMD_AUDIO     : Stereo 22.05 kHz ocean surf, wind, cannon & thunder synth
 */
#include <stdint.h>
#include "corsair_aux_proto.h"
#include "corsair_aux_dma.h"

extern void aux_process_gfx_bands(struct corsair_aux_mailbox *mb);
extern void aux_process_audio(struct corsair_aux_mailbox *mb);
extern void aux_load_song(struct corsair_aux_mailbox *mb);
extern void aux_load_waves(struct corsair_aux_mailbox *mb);

void aux_main(void) {
    struct corsair_aux_mailbox *mb = (struct corsair_aux_mailbox *)CORSAIR_AUX_SRAM_ADDR;
    uint32_t last_seq = mb->seq;

    mb->done_seq = last_seq;
    mb->magic    = CORSAIR_AUX_MAGIC;
    mb->status   = 1U; /* Ready */

    for (;;) {
        uint32_t cur_seq = mb->seq;
        if (cur_seq == last_seq) {
            continue;
        }
        uint32_t cmd = mb->cmd;
        if (cmd == CORSAIR_CMD_GFX_BANDS) {
            aux_process_gfx_bands(mb);
            mb->aux_gfx_jobs++;
        } else if (cmd == CORSAIR_CMD_AUDIO) {
            aux_process_audio(mb);
            mb->aux_aud_jobs++;
        } else if (cmd == CORSAIR_CMD_LOAD_WTEX) {
            gp1_copy_linear(mb->wtex_phys, CORSAIR_WTEX_PA, 4096U);
        } else if (cmd == CORSAIR_CMD_LOAD_SONG) {
            aux_load_song(mb);
        } else if (cmd == CORSAIR_CMD_LOAD_WAVES) {
            aux_load_waves(mb);
        } else if (cmd == CORSAIR_CMD_HALT) {
            mb->done_seq = cur_seq;
            for (;;) {}
        }
        last_seq = cur_seq;
        mb->done_seq = cur_seq;
    }
}
