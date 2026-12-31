// Bloodlines HD XB r0.2.0 | GPL-3.0 | Darkone83
#pragma once
#include "stalls.h"
namespace bench {
typedef unsigned int U32;
static_assert(sizeof(U32) == 4 && sizeof(short) == 2, "Requires 32-bit pixels and 16-bit PCM");
constexpr int kWidth = 320, kHeight = 224;
constexpr int kPitch = 512, kRows = 256;
constexpr int kAtlasRows = 512; // The 480 and 720 line fonts.
constexpr int kSamples = 120;
constexpr int kRate = 48000, kPCMBytes = kRate * 4;
constexpr int kSurfaceBytes = kPitch * kAtlasRows * 4;
static_assert(kWidth <= kPitch && kHeight <= kRows && kRows <= kAtlasRows,
              "Check the shared surface layout");
// Holds the launcher atlas until upload, then serves as the game scratch image.
struct Surface { U32 pixels[kPitch * kAtlasRows]; };
struct Box { float x, y, w, h; };
enum Size { FullScreen, SafeArea, Integer, SizeCount };
enum Filter { HdEdges, Sharp, Smooth, Pixels, FilterCount };
struct View { Size size; Filter filter; bool stretch; };
// The console draws 256 or 320 pixels across the same 4:3 screen. Stretch
// fills a 16:9 screen instead.
Box fit(int width, int height, bool wideOutput, int sourceWidth, bool stretch=false, Size size=FullScreen);
// Whole-number GPU enlargement ahead of the final linear resize. Rounding up
// keeps each blended edge narrower than one output pixel.
int prescale(float output, int source, int limit);

struct Timing {
    U32 previous, windowMs, windowCount, fps10, frames, late, maxMs;
    U32 previousTicks, windowTicks, windowPictures, ticks10, pictures10;
    U32 activeMs, tickDelta;
    U32 samples[kSamples], next;
    bool running;
    void reset();
    void present(U32 now, unsigned hz, U32 ticks=0, bool fresh=true);
};
enum Action : U32 { Aspect=1, Pattern=2, Reset=4, Sound=8, Save=16, Exit=32 };
struct Keys {
    U32 last, chordStart;
    bool armed, timing;
    U32 update(U32 held, bool valid, U32 now);
};
struct Pipeline {
    U32 pictures, reused, presents, waitMs, lockMs, renderMs, submitMs, presentMs;
    bool linear;
    U32 mean(U32 total,U32 count) const {
        return count ? (total+count/2)/count : 0;
    }
};
struct Panel {
    Pipeline costs;
    AudioHistory worker;
    FrameHistory display;
    bool stalls, chipTiming;
    Timing timing;
    U32 totalKiB, freeKiB, lowKiB, frame;
    int port;
    unsigned hz, gaps, audioErrors, mixMax, pollMax, leadMin, mixMean, sourceWidth;
    bool turbo, pattern, audio, screenWide, hd;
    View view;
    const char *mode, *message, *gameTitle;
    void sample(U32 total, U32 available);
    void reset();
};
struct Quad {
    int x,y,w,h,u,v,du,dv;
    U32 color;
};
enum Scene { Plain, Cover, Backdrop }; // No artwork, title artwork, dimmed artwork.
struct Canvas {
    enum { Capacity=768 };
    Scene scene;
    Box logo;   // In canvas pixels. Used by Cover only.
    Quad items[Capacity];
    int w, h, count;
    bool overflow;
};
void buildAtlas(Surface& out);
void draw(Canvas& canvas, const Panel& panel);
void makePCM(short* interleaved, unsigned firstFrame, unsigned frames);
}
