// Host tests for the save container: round trips, damage and power loss.
#include "../src/save.cpp"
#include <cstdio>
static unsigned char machine;
static bool playing=true;
extern "C" unsigned bl_save_state(unsigned char *out) { memset(out,machine,100000); return 100000; }
extern "C" int bl_load_state(const unsigned char *in,unsigned n) {
    if (n!=100000) return 0;
    for (unsigned i=0;i<n;++i) assert(in[i]==in[0]);
    machine=in[0];
    return 1;
}
extern "C" int bl_place(BLPlace *p) { *p={4,7,1}; return playing; }
static int loadSlot(unsigned slot) {
    machine=0;
    return save::fetch(slot) && save::apply() ? machine : -1;
}
static bool storeSlot(unsigned slot,int value) { machine=(unsigned char)value; return save::store(slot); }
int main() {
    save::Slot slots[save::Slots];
    unsigned char o[save::OptionBytes]={1,2,3},p[save::OptionBytes];
    // Reading never creates the container.
    assert(!save::readOptions(p) && !save::fetch(0));
    save::list(slots);
    assert(!container && slots[0].status==save::Empty);
    offline=true; assert(!save::writeOptions(o) && *save::error()); offline=false;

    for (int i=0;i<5;++i) {
        o[5]=(unsigned char)i;
        assert(save::writeOptions(o) && save::readOptions(p) && !memcmp(o,p,sizeof o));
    }
    assert(disk.size()==2);
    assert(storeSlot(1,10) && storeSlot(3,30));
    playing=false; assert(storeSlot(3,31)); playing=true;
    save::list(slots);
    assert(slots[0].status==save::Empty && slots[1].status==save::Used && slots[2].status==save::Empty);
    assert(slots[1].playing && slots[1].place.stage==4 && slots[1].place.section==7 && slots[1].place.eric==1);
    assert(slots[1].year==2026 && slots[1].month==12 && slots[1].day==31 && slots[1].hour==20 && slots[1].minute==5);
    assert(!slots[3].playing);
    assert(loadSlot(1)==10 && loadSlot(3)==31 && loadSlot(0)==-1 && loadSlot(4)==-1);
    assert(disk.size()==4);     // One file per slot once a save is complete.
    const auto good=disk;

    // Lose power at every step. The slot holds the old state or the new one.
    int step=1, kept=0;
    for (;;++step) {
        disk=good; calls=0; failAt=step; dead=false;
        const bool ok=storeSlot(1,99);
        const bool hit=dead;
        failAt=0; dead=false;
        const int now=loadSlot(1);
        assert(now==99 || (now==10 && !ok));
        kept+=now==10;
        assert(loadSlot(3)==31 && save::readOptions(p) && !memcmp(o,p,sizeof o));
        // The next save works, whatever was left behind.
        assert(storeSlot(1,50) && loadSlot(1)==50);
        if (!hit) break;
    }
    assert(step>4 && kept==3);

    // Any changed byte is found, and nothing reaches the game.
    disk=good;
    std::string file;
    for (auto& f:disk) if (f.first.find("state2")!=std::string::npos) file=f.first;
    for (size_t at=0;at<good.at(file).size();at+=at<64?1:997) {
        disk=good; disk[file][at]^=4;
        assert(!save::fetch(1) && !save::apply());
    }
    save::list(slots);
    disk=good; disk[file].resize(5000);
    save::list(slots);
    assert(slots[1].status==save::Damaged && !save::fetch(1));
    assert(storeSlot(1,77) && loadSlot(1)==77);

    // Leave a file from a later version alone.
    disk=good;
    Bytes& later=disk[file];
    unsigned char *h=(unsigned char*)&later[0];
    save::put(h+8,2); save::put(h+28,save::crc(h,28));
    const Bytes before=later;
    assert(!storeSlot(1,5) && disk[file]==before && loadSlot(1)==-1);
    assert(!opened);
    puts("Options, slots, damage and power loss passed");
}
