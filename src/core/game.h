/* The running cartridge, no heap allocation. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { BL_BYTES=1048576, BL_PITCH=512, BL_SAMPLES=800 };
enum { BL_UP=1, BL_DOWN=2, BL_LEFT=4, BL_RIGHT=8,
       BL_B=16, BL_C=32, BL_A=64, BL_START=128 };
unsigned char *bl_image(void);
int bl_launch(void);
void bl_unload(void);
/* Run the cartridge's own sound driver and nothing else, starting with this
 * song. Step it like the game. bl_launch() ends it. */
enum { BL_INTRO=0xD3 };
int bl_music(unsigned song);
/* 0 keeps the slowdown of the original console. 1 gives the game's CPU twice
 * the time per frame, which removes it. Takes effect at the next frame. */
void bl_turbo(int on);
/* Zero means fault. */
unsigned bl_step(unsigned buttons, unsigned *surface);

/* The game changes scroll, colors and video registers while the picture is
 * being drawn. Each change is recorded with the first line that shows it. */
enum { BL_RASTERS=1536, BL_REG=0, BL_CRAM, BL_VSRAM };
typedef struct {
    unsigned char line, kind, index, spare;
    unsigned value;
} BLRaster;

/* Owned snapshot of one finished picture. Only the game thread touches the
 * live machine. The video thread can paint a different, completed snapshot at
 * any time. Zero-initialize each capture destination once and keep the whole
 * object intact between calls. Untracked, manually built views use revision 0. */
typedef struct {
    unsigned char vram[65536];
    /* As they were at the top of the picture. */
    unsigned char reg[32];
    unsigned short cram[64], vsram[40];
    /* The video chip keeps its own copy of sprite heights and links. */
    unsigned char sat[640];
    unsigned width;
    unsigned rasters;
    BLRaster raster[BL_RASTERS];
    unsigned revision, pages[256];
} BLFrame;
/* Called by the producer only, at the exact capture point. */
void bl_snapshot(BLFrame *frame);
unsigned bl_capture(unsigned buttons, BLFrame *frame);
/* Pitch in pixels, including any device padding. */
void bl_render_pitch(const BLFrame *frame, unsigned *surface, unsigned pitch);
void bl_render(const BLFrame *frame, unsigned *surface);
unsigned bl_fault_pc(void);
/* Drain once per tick, including skipped video frames. 800 stereo pairs. */
void bl_audio(short *dst);
/* The whole machine between two ticks. A state doesn't depend on the build that
 * wrote it. Both functions return 0 on failure. A failed load changes nothing
 * unless the contents are damaged, so check them for errors first. */
enum { BL_STATE_BYTES=147456 };
unsigned bl_save_state(unsigned char *out);
int bl_load_state(const unsigned char *in, unsigned size);
/* Where the player is. Read it between ticks. */
typedef struct { unsigned char stage, section, eric; } BLPlace;
int bl_place(BLPlace *p);
#ifdef __cplusplus
}
#endif
