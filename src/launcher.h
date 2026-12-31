#pragma once
#include "bench.h"
#include "core/sxp.h"
#include "save.h"
namespace ui {
enum Page { Title, Loading, Playing, Pause, Options, States, Telemetry, Confirm, Problem };
enum Status { Missing, Invalid, Installed };
enum Command { None, Scan, Launch, Resume, Suspend, Leave, Configure, Report, Test, ResetStats,
               Refresh, Store, Fetch };
enum { TitleRows=3, PauseRows=6, OptionRows=7 };
struct Launcher {
    Page page;
    Status file;
    unsigned row, last;
    bool running, muted, gate, backTap;
    bool music;             // Play the intro music in the menus.
    bool saving, replace;   // States page: save, and confirmed once already.
    save::Slot slots[save::Slots];
    const char *problem;
    void show(Page p);
    void showStates(bool save);
    bool inMenus() const { return !running && page!=Playing; }
    Command update(unsigned held,unsigned pad,bool back,bool valid,bench::Panel& panel);
};
void draw(bench::Canvas& canvas,const bench::Panel& panel,const Launcher& menu);
}
