#pragma once
#include "bench.h"
#include "core/game.h"
namespace xb {
bool openVideo(bench::Panel& p);
bool present(const BLFrame& frame, bench::Surface& scratch, const bench::View& view,
             bool upload, bench::Pipeline& stats);
void openArt();
bool openMenu(const bench::Surface& atlas);
bool presentMenu(const bench::Canvas& menu);
void closeVideo();
void initInput();
bench::U32 poll(int& port, bool& changed, unsigned& pad, bool& back);
void pulse();
void closeInput();
struct SoundStats {
    unsigned ticks, gaps, errors, peakTickMs, peakPollMs, minLeadBytes;
    unsigned mixMs, blocks;
};
bool openAudio();
bool stereoTest();
enum PlayResult { Live, Offline, CoreFault };
PlayResult startAudio(bool fresh, bool muted);
PlayResult readFrame(unsigned buttons, const BLFrame*& current, unsigned& shown, SoundStats& stats);
void stopAudio(SoundStats& stats);
void resetAudioStats(SoundStats& stats);
void getAudioHistory(bench::AudioHistory& out);
void setChipTiming(bool enabled);
void closeAudio();
}
