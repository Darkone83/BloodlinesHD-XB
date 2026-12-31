// Bloodlines HD XB | r0.2.0 | Darkone83
#include "core/game.h"
#include <xtl.h>
#include "platform.h"
#include "launcher.h"
#include "save.h"
#include "playback.h"
namespace {
bench::Surface surface;
bench::Panel panel;
bench::Keys buttons;
DWORD messageTime;
ui::Launcher menu;
bench::Canvas canvas;
BLFrame offlineFrame;
const BLFrame *frame;
xb::SoundStats sound;
xb::PlayResult playback;
unsigned shown;
unsigned gameFrames, gameWidth;
short pcm[2*BL_SAMPLES];

void status(const char *msg) {
    messageTime=GetTickCount();
    panel.message=msg;
}
void sampleMemory() {
    MEMORYSTATUS s;
    ZeroMemory(&s,sizeof(s));
    s.dwLength=sizeof(s);
    GlobalMemoryStatus(&s);
    panel.sample(s.dwTotalPhys/1024u,s.dwAvailPhys/1024u);
}
// Modern MSVC inline printf wrappers require desktop CRT helpers missing in
// RXDK. Build this length-delimited record using only 32-bit arithmetic.
struct SnapshotLine {
    char data[1024];
    unsigned length = 0;
    bool ok = true;

    void put(char c) {
        if (length < sizeof(data)) data[length++] = c;
        else ok = false;
    }
    void text(const char* value) {
        while (ok && *value) put(*value++);
    }
    void field(const char* key, unsigned value) {
        text(key);
        char digits[10];
        unsigned count = 0;
        do {
            digits[count++] = (char)('0' + value % 10u);
            value /= 10u;
        } while (value);
        while (count) put(digits[--count]);
    }
};

// All I/O is explicit and runs on the main thread with playback stopped.
// "at" is a wrapping millisecond timestamp on the same clock for both threads.
static bool saveLine(HANDLE f,SnapshotLine& line) {
    DWORD written=0;
    return line.ok && WriteFile(f,line.data,line.length,&written,NULL) && written==line.length;
}

static bool saveAudio(HANDLE f,const char *label,const bench::AudioEvent& e) {
    SnapshotLine l;
    l.text(label);
    l.field(" at=",e.at);
    l.field(" tick=",e.tick);
    l.field(" windowMs=",e.window());
    l.field(" idleMs=",e.idle);
    l.field(" refillMs=",e.span);
    l.field(" pollMs=",e.poll);
    l.field(" blocks=",e.blocks);
    l.field(" queryMs=",e.query);
    l.field(" writeMs=",e.write);
    l.field(" gameMs=",e.gameMs());
    l.field(" snapshotMs=",e.snapshot);
    l.field(" soundMs=",e.sound);
    l.field(" resampleMs=",e.pcm);
    l.field(" chipTiming=",e.detailed);
    if (e.detailed) {
        l.field(" z80BusMs=",e.z80Ms());
        l.field(" fmPsgMs=",e.mix);
    }
    l.field(" z80Cycles=",e.cycles);
    l.field(" nativePairs=",e.samples);
    l.field(" startLeadBytes=",e.lead);
    l.field(" minLeadBytes=",e.minLead);
    l.field(" warnings=",e.gaps);
    l.field(" cursorLate=",e.cursorLate);
    l.field(" clockLate=",e.clockLate);
    l.field(" guardLate=",e.guardLate);
    l.field(" canceledLocks=",e.retries);
    l.field(" pending=",e.deferred);
    if (const bench::FrameEvent *match=panel.display.overlap(e)) {
        l.field(" overlapAt=",match->at);
        l.field(" frameMs=",match->span);
        l.field(" drawMs=",match->draw);
        l.field(" presentMs=",match->present);
    }
    l.text("\r\n");
    return saveLine(f,l);
}
static bool saveFrame(HANDLE f,const char *label,const bench::FrameEvent& e) {
    SnapshotLine l;
    l.text(label);
    l.field(" at=",e.at);
    l.field(" shown=",e.tick);
    l.field(" spanMs=",e.span);
    l.field(" handoffMs=",e.wait);
    l.field(" lockMs=",e.lock);
    l.field(" drawMs=",e.draw);
    l.field(" submitMs=",e.submit);
    l.field(" presentMs=",e.present);
    l.field(" otherMs=",e.other);
    l.text("\r\n");
    return saveLine(f,l);
}

bool logSnapshot() {
    SnapshotLine line;
    const bench::Timing& t=panel.timing;
    line.field("r0.2.0 tick=",GetTickCount());
    line.text(" mode=");
    line.text(panel.mode);
    line.text(panel.screenWide ? " output=16:9" : " output=4:3");
    line.field(" hz=",panel.hz);
    line.text(panel.pattern ? " view=bars" : panel.stalls ? " view=stalls" : " view=stats");
    line.field(" stretch=",panel.view.stretch?1u:0u);
    line.field(" turbo=",panel.turbo?1u:0u);
    line.field(" rasters=",frame ? frame->rasters : 0u);
    line.field(" size=",(unsigned)panel.view.size);
    line.field(" filter=",(unsigned)panel.view.filter);
    line.field(" queueMs=",xb::AudioRing::Size/192);
    line.field(" totalKiB=",panel.totalKiB);
    line.field(" freeKiB=",panel.freeKiB);
    line.field(" lowKiB=",panel.lowKiB);
    line.field(" gameTicks=",gameFrames);
    line.field(" gameWidth=",gameWidth);
    line.field(" faultPC=",bl_fault_pc());
    line.field(" audioGaps=",panel.gaps);
    line.field(" audioErrors=",panel.audioErrors);
    line.field(" tickMaxMs=",panel.mixMax);
    line.field(" mixMs=",sound.mixMs);
    line.field(" blocks=",sound.blocks);
    line.field(" pollMaxMs=",panel.pollMax);
    line.field(" minLeadMs=",panel.leadMin);
    const bench::Pipeline& v=panel.costs;
    line.text(v.linear?" tex=linear":" tex=swizzled");
    line.field(" pictures=",v.pictures);
    line.field(" reused=",v.reused);
    line.field(" presents=",v.presents);
    line.field(" waitMs=",v.waitMs);
    line.field(" lockMs=",v.lockMs);
    line.field(" renderMs=",v.renderMs);
    line.field(" submitMs=",v.submitMs);
    line.field(" presentMs=",v.presentMs);
    line.field(" muted=",menu.muted?1u:0u);
    line.field(" dsound=",panel.audio ? 1u : 0u);
    line.field(" pad=",(unsigned)panel.port);
    line.field(" intervals=",t.frames);
    line.field(" fps10=",t.fps10);
    line.field(" ticks10=",t.ticks10);
    line.field(" pictures10=",t.pictures10);
    line.field(" activeMs=",t.activeMs);
    line.field(" tickDelta=",t.tickDelta);
    line.field(" maxMs=",t.maxMs);
    line.field(" late=",t.late);
    const bench::AudioHistory& a=panel.worker;
    const bench::FrameHistory& d=panel.display;
    line.field(" incidents=",a.events);
    line.field(" canceledLocks=",a.retries);
    line.field(" deferred=",a.deferred);
    line.text("\r\n");
    if (!line.ok) return false;
    HANDLE f=CreateFileA("D:\\bloodlines-r020.log",GENERIC_WRITE,FILE_SHARE_READ,NULL,
                         OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f==INVALID_HANDLE_VALUE) return false;
    bool ok=SetFilePointer(f,0,NULL,FILE_END)!=0xffffffffUL && saveLine(f,line);
    if (ok && a.slow.window()) ok=saveAudio(f,"maxWorker",a.slow);
    if (ok && a.events) ok=saveAudio(f,"focusAudio",a.incident);
    if (ok && d.slow.span) ok=saveFrame(f,"maxFrame",d.slow);
    for (unsigned i=0;ok && i<a.recent.count;++i) ok=saveAudio(f,"audio",a.recent.get(i));
    for (unsigned i=0;ok && i<d.recent.count;++i) ok=saveFrame(f,"frame",d.recent.get(i));
    CloseHandle(f);
    return ok;
}
static_assert(bench::kPitch==BL_PITCH && bench::kHeight==224, "Renderer and Xbox texture layout must agree");

static const char package[]="D:\\data\\bloodlines.sxp";
xb::GameClock clock60;
HANDLE openInput(const char *name) {
    return CreateFileA(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
}
int readBytes(void *f,unsigned char *p,unsigned n) {
    DWORD got=0;
    return ReadFile((HANDLE)f,p,n,&got,NULL) && got==n;
}

// Options and save states live in the save container. See save.cpp.
bool unsaved;
void loadOptions() {
    menu.music=true;
    unsigned char d[save::OptionBytes];
    if (!save::readOptions(d) || d[0]!=1 || d[1]>=bench::SizeCount || d[2]>=bench::FilterCount) return;
    panel.view.size=(bench::Size)d[1];
    panel.view.filter=(bench::Filter)d[2];
    panel.view.stretch=d[3]!=0;
    panel.turbo=d[4]!=0;
    menu.muted=d[5]!=0;
    menu.music=d[6]!=0;
}
void saveOptions() {
    unsigned char d[save::OptionBytes]={ 1, (unsigned char)panel.view.size,
        (unsigned char)panel.view.filter, panel.view.stretch, panel.turbo, menu.muted, menu.music };
    unsaved=false;
    if (!save::writeOptions(d)) status(save::error());
}

void scan() {
    menu.file=ui::Missing;
    HANDLE f=openInput(package);
    if (f==INVALID_HANDLE_VALUE) return;
    unsigned char header[SP_HEADER];
    DWORD size=GetFileSize(f,NULL);
    menu.file=readBytes(f,header,SP_HEADER) && sp_check(SP_BLOODLINES,size,header) ?
              ui::Installed : ui::Invalid;
    CloseHandle(f);
}

// The cartridge stays in memory from here on, for the menu music and restarts.
bool loaded;
bool loadCartridge() {
    if (loaded) return true;
    HANDLE f=openInput(package);
    if (f==INVALID_HANDLE_VALUE) { menu.file=ui::Missing; return false; }
    loaded=sp_unpack(SP_BLOODLINES,GetFileSize(f,NULL),readBytes,f,bl_image(),SP_MAX)!=0;
    CloseHandle(f);
    menu.file=loaded ? ui::Installed : ui::Invalid;
    return loaded;
}

// The sound worker owns the machine while it plays. Stop it before anything
// else here starts the game or replaces the running program.
bool musicOn;
void stopMusic() {
    if (musicOn) xb::stopAudio(sound);
    musicOn=false;
}
void startMusic() {
    if (musicOn || !menu.music || !panel.audio || !loadCartridge() || !bl_music(BL_INTRO)) return;
    musicOn=xb::startAudio(true,false)==xb::Live;
}

bool failStart() {
    const bool missing=menu.file==ui::Missing;
    bl_unload();
    loaded=false;
    menu.file=missing ? ui::Missing : ui::Invalid;
    menu.problem=missing ? "GAME DATA MISSING" : "INVALID GAME DATA";
    menu.running=false;
    menu.show(ui::Problem);
    return false;
}

void beginPlay() {
    menu.running=true;
    panel.gameTitle=sp_games[SP_BLOODLINES].name;
    panel.stalls=panel.chipTiming=false;
    xb::setChipTiming(false);
    menu.show(ui::Playing);
    panel.message=NULL;
    panel.pattern=false;
    clock60.reset();
    sampleMemory();
    panel.reset();
    gameFrames=gameWidth=panel.sourceWidth=0;
    shown=0; frame=NULL;
    sound=xb::SoundStats{};
    playback=panel.audio ? xb::startAudio(true,menu.muted) : xb::Offline;
}

bool startGame() {
    stopMusic();
    bl_turbo(panel.turbo?1:0);
    if (!loadCartridge() || !bl_launch()) return failStart();
    beginPlay();
    return true;
}

// The slot is read and checked before the current game or the music stops.
void fetchState() {
    if (!save::fetch(menu.row)) { status(save::error()); return; }
    stopMusic();
    bl_turbo(panel.turbo?1:0);
    if (!menu.running && (!loadCartridge() || !bl_launch())) { failStart(); return; }
    if (save::apply()) beginPlay();
    else {
        status(save::error());
        if (!menu.running) startMusic();
    }
}

void updateStats() {
    panel.gaps=sound.gaps;
    panel.audioErrors=sound.errors;
    panel.mixMax=sound.peakTickMs;
    panel.mixMean=panel.costs.mean(sound.mixMs,sound.blocks);
    panel.sourceWidth=gameWidth;
    panel.pollMax=sound.peakPollMs;
    panel.leadMin=sound.minLeadBytes<xb::AudioRing::Size ? sound.minLeadBytes/192 : 0;
}

bool drawMenu() {
    if (menu.page==ui::Telemetry) bench::draw(canvas,panel);
    else ui::draw(canvas,panel,menu);
    return xb::presentMenu(canvas);
}

void run() {
    xb::initInput();
    if (!xb::openVideo(panel)) { xb::closeInput(); return; }
    panel.audio=xb::openAudio();
    bench::buildAtlas(surface);
    if (!xb::openMenu(surface)) {
        xb::closeAudio(); xb::closeVideo(); xb::closeInput();
        return;
    }
    xb::openArt();
    loadOptions();
    scan();
    menu.show(ui::Title);
    sampleMemory();
    panel.reset();
    DWORD sampled=GetTickCount();
    unsigned menuFrames=0;
    for (;;) {
        const DWORD now=GetTickCount();
        if ((DWORD)(now-messageTime)>=2200) panel.message=NULL;
        if ((DWORD)(now-sampled)>=500) { sampleMemory(); sampled=now; }
        bool changed=false, back=false;
        unsigned pad=0;
        const unsigned held=xb::poll(panel.port,changed,pad,back);
        const bool valid=panel.port!=0 && !changed;
        if (buttons.update(held,valid,now)&bench::Exit) break;
        ui::Command cmd=menu.update(held,pad,back,valid,panel);
        switch(cmd) {
        case ui::Scan: scan(); break;
        case ui::Launch:
            if (!drawMenu()) goto done;
            startGame();
            break;
        case ui::Suspend:
            xb::stopAudio(sound);
            if (playback==xb::Live) gameFrames=sound.ticks;
            xb::getAudioHistory(panel.worker);
            panel.timing.running=false;
            updateStats(); sampleMemory();
            break;
        case ui::Resume:
            clock60.reset(); shown=0;
            xb::setChipTiming(panel.chipTiming);
            playback=panel.audio ? xb::startAudio(false,menu.muted) : xb::Offline;
            break;
        case ui::Leave:
            xb::stopAudio(sound);
            panel.pattern=false;
            break;
        case ui::Configure:
            bl_turbo(panel.turbo?1:0);
            unsaved=true;
            if (!menu.music) stopMusic();
            else if (menu.inMenus()) startMusic();
            break;
        case ui::Refresh: save::list(menu.slots); break;
        case ui::Store:
            status(save::store(menu.row)?"STATE SAVED":save::error());
            save::list(menu.slots);
            break;
        case ui::Fetch: fetchState(); break;
        case ui::ResetStats:
            if (panel.audio) xb::resetAudioStats(sound);
            updateStats();
            break;
        case ui::Report:
            sampleMemory(); updateStats();
            status(logSnapshot()?"SAVED  /  BLOODLINES-R020.LOG":"LOG FAILED  /  CHECK WRITE ACCESS");
            break;
        case ui::Test:
            xb::pulse();
            status(xb::stereoTest()?"STEREO TEST  /  LEFT THEN RIGHT":"AUDIO UNAVAILABLE");
            break;
        default: break;
        }
        if (unsaved && menu.page!=ui::Options && menu.page!=ui::Telemetry) saveOptions();
        // Show the title before the cartridge loads for the first time.
        if (!menu.inMenus()) menuFrames=0;
        else if (++menuFrames==3) startMusic();
        const bench::Pipeline before=panel.costs;
        bool upload=false;
        if (menu.page==ui::Playing) {
            const unsigned input=(valid && !menu.gate && !back)?pad:0;
            if (playback==xb::Live) {
                const unsigned previous=shown;
                DWORD begin=GetTickCount();
                playback=xb::readFrame(input,frame,shown,sound);
                panel.costs.waitMs+=GetTickCount()-begin;
                gameFrames=sound.ticks;
                if (playback==xb::Live && previous!=shown) {
                    gameWidth=frame->width;
                    upload=true;
                }
            }
            if (playback==xb::Offline) {
                panel.audio=false;
                unsigned ticks=clock60.due(GetTickCount());
                while (ticks--) {
                    frame=&offlineFrame;
                    gameWidth=bl_capture(input,&offlineFrame);
                    if (!gameWidth) { playback=xb::CoreFault; break; }
                    bl_audio(pcm);
                    ++gameFrames;
                    upload=true;
                }
            }
            if (playback==xb::CoreFault) {
                xb::stopAudio(sound); panel.timing.running=false;
                xb::getAudioHistory(panel.worker);
                menu.problem="GAME STOPPED";
                updateStats(); sampleMemory();
                logSnapshot();
                menu.running=false;
                menu.show(ui::Problem);
            }
        }
        if (menu.page==ui::Playing) {
            if (!frame || !xb::present(*frame,surface,panel.view,upload,panel.costs)) break;
            const DWORD end=GetTickCount();
            if (panel.timing.running) {
                const bench::Pipeline& v=panel.costs;
                bench::FrameEvent e={};
                e.at=panel.timing.previous;
                e.tick=playback==xb::Live ? shown : gameFrames;
                e.span=end-e.at;
                e.wait=v.waitMs-before.waitMs;
                e.lock=v.lockMs-before.lockMs;
                e.draw=v.renderMs-before.renderMs;
                e.submit=v.submitMs-before.submitMs;
                e.present=v.presentMs-before.presentMs;
                const unsigned accounted=e.wait+e.lock+e.draw+e.submit+e.present;
                e.other=e.span>accounted ? e.span-accounted : 0;
                panel.display.add(e,panel.hz);
            }
            panel.timing.present(end,panel.hz,gameFrames,upload);
        } else if (!drawMenu()) break;
        ++panel.frame;
    }
done:
    if (unsaved) saveOptions();
    xb::closeInput();
    xb::closeAudio();
    xb::closeVideo();
}
}
void __cdecl main() {
    run();
    XLaunchNewImage(NULL,NULL);
}
