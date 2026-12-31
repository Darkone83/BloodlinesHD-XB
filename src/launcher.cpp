#include "launcher.h"
#include "core/game.h"

namespace ui {
void Launcher::show(Page p) {
    page=p; row=0; gate=true; last=0; backTap=false;
}

void Launcher::showStates(bool save) {
    show(States);
    saving=save; replace=false;
}

// Held buttons may cross page boundaries, actions must not. Start and Back
// retain their original gameplay and dashboard functions in the host.
Command Launcher::update(unsigned held,unsigned pad,bool back,bool valid,bench::Panel& panel) {
    if (!valid || (held&bench::Exit)) {
        gate=true; backTap=false; last=0;
        if (!valid && page==Playing) { show(Pause); return Suspend; }
        return None;
    }
    const unsigned keys=held | (pad<<8);
    if (gate) {
        if (!back && !keys) gate=false;
        return None;
    }
    if (back) { backTap=true; last=keys; return None; }
    bool tap=backTap; backTap=false;
    unsigned edge=keys&~last;
    bool releasedStart=(last&bench::Save) && !(keys&bench::Save);
    last=keys;
    bool accept=(edge&(bench::Aspect|bench::Save))!=0;
    bool cancel=tap || (edge&bench::Reset);
    int side=!!(edge&(BL_RIGHT<<8))-!!(edge&(BL_LEFT<<8));
    int vertical=!!(edge&(BL_DOWN<<8))-!!(edge&(BL_UP<<8));
    switch(page) {
    case Title:
        if (vertical) row=(row+TitleRows+vertical)%TitleRows;
        if ((edge&bench::Sound) || (accept && row==2)) { show(Options); break; }
        if (accept && row==1) { panel.message=nullptr; showStates(false); return Refresh; }
        if (accept) { show(Loading); return Launch; }
        break;
    case Problem:
        if (cancel) { show(Title); return None; }
        if (accept) { show(Loading); return Launch; }
        break;
    case Playing:
        if (tap) { show(Pause); return Suspend; }
        break;
    case Pause:
        if (vertical) row=(row+PauseRows+vertical)%PauseRows;
        if (cancel || (accept && !row)) { show(Playing); return Resume; }
        if (accept) {
            if (row==1 || row==2) { panel.message=nullptr; showStates(row==1); return Refresh; }
            else if (row==3) show(Options);
            else if (row==4) { panel.message=nullptr; panel.pattern=panel.stalls=false; show(Telemetry); }
            else show(Confirm);
        }
        break;
    case Confirm:
        if (cancel) { show(Pause); break; }
        if (accept) { running=false; show(Title); return Leave; }
        break;
    case States:
        if (cancel) {
            if (replace) { replace=false; break; }
            const unsigned from=saving||!running?1:2;
            show(running?Pause:Title);
            row=from;
            break;
        }
        if (vertical) { row=(row+save::Slots+vertical)%save::Slots; replace=false; panel.message=nullptr; }
        if (accept) {
            const save::Status s=slots[row].status;
            if (saving && s!=save::Empty && !replace) { replace=true; panel.message=nullptr; break; }
            replace=false;
            return saving ? Store : Fetch;
        }
        break;
    case Options:
        if (cancel) { show(running?Pause:Title); break; }
        if (vertical) row=(row+OptionRows+vertical)%OptionRows;
        if (accept || side) {
            const int change=side<0?-1:1;
            switch(row) {
            case 0: panel.view.stretch=!panel.view.stretch; return Configure;
            case 1: panel.view.size=(bench::Size)((panel.view.size+bench::SizeCount+change)%bench::SizeCount); return Configure;
            case 2: panel.view.filter=(bench::Filter)((panel.view.filter+bench::FilterCount+change)%bench::FilterCount); return Configure;
            case 3: panel.turbo=!panel.turbo; return Configure;
            case 4: muted=!muted; return Configure;
            case 5: music=!music; return Configure;
            default: if (accept) show(running?Pause:Title); break;
            }
        }
        break;
    case Telemetry:
        if (tap) { panel.pattern=false; show(Pause); break; }
        if (side && !panel.pattern) panel.stalls=!panel.stalls;
        if (panel.stalls && !panel.pattern && (edge&(BL_UP<<8))) {
            // A new timing mode starts a clean capture on resume.
            panel.chipTiming=!panel.chipTiming;
            panel.reset();
            return ResetStats;
        }
        if (edge&bench::Pattern) panel.pattern=!panel.pattern;
        if (edge&bench::Aspect) { panel.view.stretch=!panel.view.stretch; return Configure; }
        if (edge&bench::Reset) { panel.reset(); return ResetStats; }
        if (edge&bench::Sound) return Test;
        if (releasedStart) return Report;
        break;
    default: break;
    }
    return None;
}
}
