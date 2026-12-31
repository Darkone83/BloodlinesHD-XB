/* Software renderer for one captured picture. See game.h for BLFrame.
 *
 * Bloodlines changes scroll, colors, shadows and even the sprite table while
 * the screen is being drawn, and keeps its status bar on the window plane. The
 * renderer walks the picture line by line and applies the recorded changes. */
#ifndef VDP_RENDER_H
#define VDP_RENDER_H
#include "rx_types.h"

#define VDP_MAX_W 320
#define VDP_H     224

/* Width of the active display in pixels (256 or 320). */
int vdp_display_width(void);

/* Genesis 9-bit color to XRGB8888 using the console's DAC levels. */
uint32_t vdp_color(uint16_t c);

/* For comparisons only. 1 applies the console's limit of sprites per line,
 * which makes busy scenes flicker. */
extern int vdp_sprite_limit;
#endif
