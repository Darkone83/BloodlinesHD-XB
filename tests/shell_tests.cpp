// Runs the real main.cpp and the real game against stand-ins for the Xbox
// devices: menu music, options, save states and restarts, with scripted input.
#include "save_host/xtl.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <functional>
#define __cdecl
#define ZeroMemory(p,n) memset(p,0,n)
struct MEMORYSTATUS { DWORD dwLength,dwTotalPhys,dwAvailPhys; };
static void GlobalMemoryStatus(MEMORYSTATUS*) {}
static DWORD now=1000;
static DWORD GetTickCount() { return now; }
enum { FILE_END=2 };
static DWORD SetFilePointer(HANDLE h,int,void*,int) { File *f=(File*)h; return (DWORD)(f->at=f->data->size()); }
static void XLaunchNewImage(void*,void*) {}
#define main shell
#include "../src/main.cpp"
#undef main
#include "../src/save.cpp"

struct Step { unsigned held,pad; bool back; };
static std::vector<Step> script;
static size_t at;
static bool live;
static unsigned made, starts;
static BLFrame picture;
static short heard[2*BL_SAMPLES];
static double loud;
static std::vector<std::function<void()>> checks;
static std::vector<size_t> when;
namespace xb {
bool openVideo(bench::Panel& p) { p.turbo=true; p.mode="TEST"; p.hz=60; return true; }
bool present(const BLFrame&,bench::Surface&,const bench::View&,bool,bench::Pipeline&) { return true; }
void openArt() {}
bool openMenu(const bench::Surface&) { return true; }
static void hear() {
    for (short v:heard) loud+=abs(v);
}
// The worker makes sound on its own while a menu is on the screen.
bool presentMenu(const bench::Canvas& c) {
    assert(!c.overflow);
    if (live) { assert(bl_capture(0,&picture)); bl_audio(heard); hear(); }
    return true;
}
void closeVideo() {} void initInput() {} void pulse() {} void closeInput() {}
bench::U32 poll(int& port,bool& changed,unsigned& pad,bool& back) {
    now+=16;
    for (size_t i=0;i<when.size();++i) if (when[i]==at) checks[i]();
    port=1; changed=false;
    if (at==script.size()) { back=true; now+=2000; return bench::Exit|bench::Save; }
    const Step& s=script[at++];
    pad=s.pad; back=s.back;
    return s.held;
}
bool openAudio() { return true; }
bool stereoTest() { return true; }
PlayResult startAudio(bool fresh,bool) { assert(!live); live=true; if(fresh) { made=0; ++starts; } return Live; }
PlayResult readFrame(unsigned b,const BLFrame*& f,unsigned& shown,SoundStats& s) {
    assert(live);
    if (!bl_capture(b,&picture)) return CoreFault;
    bl_audio(heard); hear();
    f=&picture; shown=++made; s=SoundStats{}; s.ticks=made;
    return Live;
}
void stopAudio(SoundStats& s) { live=false; s.ticks=made; }
void resetAudioStats(SoundStats&) {}
void getAudioHistory(bench::AudioHistory&) {}
void setChipTiming(bool) {}
void closeAudio() { live=false; }
}
static void wait(int n) { while(n--) script.push_back({}); }
static void press(unsigned held,unsigned pad=0) { script.push_back({held,pad,false}); script.push_back({held,pad,false}); wait(3); }
static void down(int n) { while(n--) press(0,BL_DOWN); }
static void pause() { script.push_back({0,0,true}); wait(4); }
static void expect(std::function<void()> f) { when.push_back(script.size()); checks.push_back(f); }
extern "C" { extern unsigned char g_ram[0x10000]; }
static unsigned memory() { unsigned h=0; for (unsigned char b:g_ram) h=h*16777619u^b; return h; }
static void begin() { script.clear(); at=0; when.clear(); checks.clear(); menu=ui::Launcher(); panel=bench::Panel();
    loaded=musicOn=unsaved=live=false; starts=0; loud=0; bl_unload(); save::folder[0]=0; }
static unsigned atSave;
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f);
    Bytes& data=disk["D:\\data\\bloodlines.sxp"];
    for (int c;(c=fgetc(f))!=EOF;) data+=(char)c;
    fclose(f);
    enum { A=bench::Aspect, B=bench::Reset };

    // Music plays from the menus, stops when it is switched off, and returns.
    begin();
    wait(120); expect([]{ assert(musicOn && loud>1e6); });
    down(2); press(A); down(5); press(A);
    expect([]{ assert(!musicOn && !live && !menu.music); loud=0; });
    wait(30); expect([]{ assert(loud==0); });
    press(A); wait(60); expect([]{ assert(musicOn && loud>1e5); });
    press(0,BL_UP); press(0,BL_UP); press(A);       // slowdown: original
    press(0,BL_UP); press(A);                       // filter
    press(B); expect([]{ assert(!unsaved && menu.page==ui::Title); });
    // Load from an empty slot, then start the game over the music.
    down(1); press(A); press(A);
    expect([]{ assert(panel.message && musicOn && menu.page==ui::States); });
    press(B); press(0,BL_UP); press(A);
    expect([]{ assert(!musicOn && live && menu.running && starts==3); });
    wait(1000); pause(); expect([]{ assert(!live && menu.page==ui::Pause); atSave=memory(); });
    down(1); press(A); down(2); press(A);
    expect([]{ assert(menu.slots[2].status==save::Used && !menu.slots[2].playing); });
    press(B); press(B); wait(500);
    pause(); expect([]{ assert(memory()!=atSave); });
    down(2); press(A); down(2); press(A);
    expect([]{ assert(menu.page==ui::Playing && live); });
    pause(); down(5); press(A); press(A); wait(60);
    expect([]{ assert(menu.page==ui::Title && musicOn && !menu.running); });
    shell();
    assert(!opened);

    // After a restart the options are back, and a state loads from the title.
    begin();
    wait(20); expect([]{ assert(panel.view.filter==bench::Sharp && !panel.turbo && menu.music && musicOn); });
    down(1); press(A); expect([]{ assert(menu.slots[2].status==save::Used); });
    down(2); press(A); expect([]{ assert(menu.page==ui::Playing && live && !musicOn); });
    wait(300); pause(); press(B);
    shell();

    // A damaged state must not stop the music or start a game.
    for (auto& d:disk) if (d.first.find("state3")!=std::string::npos) d.second[90000]^=1;
    begin();
    wait(20); down(1); press(A); down(2); press(A);
    expect([]{ assert(panel.message && musicOn && live && !menu.running); });
    shell();

    // Without game data there is an explanation and no sound.
    disk.erase("D:\\data\\bloodlines.sxp");
    begin();
    wait(20); expect([]{ assert(!musicOn); });
    press(A); expect([]{ assert(menu.page==ui::Problem && menu.file==ui::Missing); });
    shell();
    puts("Menu music, options and save states passed");
}
