// Bloodlines HD XB r0.2.0. Based on the PokeRBXB save container, GPL-3.0.
//
// U: is this title's own save area. It is writable on a hard drive install and
// on a disc. Every record has two files that take turns. The last good one is
// never open for writing, so losing power during a save can't destroy it.
#include <xtl.h>
#include <string.h>
#include "save.h"

namespace save {
namespace {
typedef unsigned char Byte;
enum { Header=32, Format=1, Info=16, Payload=Info+BL_STATE_BYTES };
const char magic[9]="BLHDSAVE";
char folder[MAX_PATH];
const char *problem="";
Byte payload[Payload];
unsigned fetched;

struct Record { unsigned generation, bytes, crc; };

unsigned get(const Byte *p) {
    return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;
}
void put(Byte *p,unsigned v) {
    for (int i=0;i<4;++i) p[i]=(Byte)(v>>8*i);
}
unsigned crc(const Byte *p,unsigned n) {
    static unsigned table[256];
    if (!table[1]) for (unsigned i=0;i<256;++i) {
        unsigned c=i;
        for (int k=0;k<8;++k) c=c>>1^(0xedb88320u&(0u-(c&1u)));
        table[i]=c;
    }
    unsigned c=~0u;
    while (n--) c=table[(c^*p++)&255]^c>>8;
    return ~c;
}

bool openFolder(bool create) {
    if (folder[0]) return true;
    const DWORD r=XCreateSaveGame("U:\\",L"Bloodlines HD",create?OPEN_ALWAYS:OPEN_EXISTING,
                                  0,folder,sizeof folder);
    if (r!=ERROR_SUCCESS && r!=ERROR_ALREADY_EXISTS) {
        folder[0]=0;
        problem="SAVE AREA UNAVAILABLE";
        return false;
    }
    const unsigned n=(unsigned)strlen(folder);
    if (!n || n+16>=sizeof folder) {
        folder[0]=0;
        problem="SAVE AREA UNAVAILABLE";
        return false;
    }
    if (folder[n-1]!='\\') { folder[n]='\\'; folder[n+1]=0; }
    return true;
}

// Kind 0 holds the options. Kinds 1 to 4 are the slots.
void name(char *path,unsigned kind,unsigned copy) {
    const unsigned n=(unsigned)strlen(folder);
    memcpy(path,folder,n);
    char *p=path+n;
    if (kind) memcpy(p,"state00.dat",12);
    else memcpy(p,"options0.dat",13);
    if (kind) { p[5]=(char)('0'+kind); p[6]=(char)('0'+copy); }
    else p[7]=(char)('0'+copy);
}

enum Result { None, Bad, Newer, Good };
// Without room for the whole record, read the start and skip its checksum.
Result read(unsigned kind,unsigned copy,Record& r,Byte *out,unsigned room,bool whole) {
    char path[MAX_PATH+16];
    name(path,kind,copy);
    HANDLE f=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f==INVALID_HANDLE_VALUE) return None;
    Byte h[Header];
    DWORD got=0;
    Result result=Bad;
    const DWORD size=GetFileSize(f,NULL);
    if (ReadFile(f,h,Header,&got,NULL) && got==Header && !memcmp(h,magic,8) &&
        get(h+28)==crc(h,28)) {
        r.bytes=get(h+16); r.generation=get(h+20); r.crc=get(h+24);
        if (get(h+8)!=Format) result=Newer;
        else if (get(h+12)==kind && r.bytes && r.bytes<=Payload && size==Header+r.bytes) {
            const unsigned want=whole||r.bytes<room?r.bytes:room;
            got=0;
            if (want<=room && ReadFile(f,out,want,&got,NULL) && got==want &&
                (!whole || crc(out,want)==r.crc)) result=Good;
        }
    }
    CloseHandle(f);
    return result;
}
bool later(unsigned a,unsigned b) { return a-b-1u<0x7fffffffu; }

// Newest usable copy first. Returns the copy, or -1.
int pick(unsigned kind,Record& best,Byte *out,unsigned room,bool whole,bool& damaged) {
    Record r[2]={};
    Byte head[Info];
    Result s[2];
    damaged=false;
    for (int i=0;i<2;++i) {
        s[i]=read(kind,i,r[i],head,Info,false);
        if (s[i]==Bad || s[i]==Newer) damaged=true;
    }
    int first=s[1]==Good && (s[0]!=Good || later(r[1].generation,r[0].generation));
    for (int turn=0;turn<2;++turn,first^=1) {
        if (s[first]!=Good) continue;
        if (read(kind,first,best,out,room,whole)==Good) return first;
        damaged=true;
    }
    return -1;
}

bool write(unsigned kind,const Byte *data,unsigned bytes,bool keepOld) {
    if (!openFolder(true)) return false;
    static Byte check[Payload];
    Record r[2]={};
    Result s[2];
    for (int i=0;i<2;++i) {
        s[i]=read(kind,i,r[i],check,Payload,true);
        if (s[i]==Newer) { problem="SAVED BY A NEWER VERSION"; return false; }
    }
    int target=0;
    unsigned generation=1;
    if (s[0]==Good || s[1]==Good) {
        const int newest=s[1]==Good && (s[0]!=Good || later(r[1].generation,r[0].generation));
        target=newest^1;
        generation=r[newest].generation+1;
    }
    Byte h[Header];
    memcpy(h,magic,8);
    put(h+8,Format); put(h+12,kind); put(h+16,bytes); put(h+20,generation);
    put(h+24,crc(data,bytes));
    put(h+28,crc(h,28));
    char path[MAX_PATH+16];
    name(path,kind,target);
    HANDLE f=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if (f==INVALID_HANDLE_VALUE) { problem="COULDN'T WRITE THE SAVE"; return false; }
    DWORD done=0;
    bool ok=WriteFile(f,h,Header,&done,NULL) && done==Header;
    done=0;
    ok=ok && WriteFile(f,data,bytes,&done,NULL) && done==bytes;
    ok=ok && FlushFileBuffers(f);
    if (!CloseHandle(f)) ok=false;
    Record now={};
    ok=ok && read(kind,target,now,check,Payload,true)==Good && now.generation==generation &&
       now.bytes==bytes && !memcmp(check,data,bytes);
    if (!ok) {
        DeleteFileA(path);
        problem="SAVE FAILED  /  CHECK FREE SPACE";
        return false;
    }
    if (!keepOld) {
        name(path,kind,target^1);
        DeleteFileA(path);
    }
    return true;
}
} // namespace

const char *error() { return problem; }

bool readOptions(Byte data[OptionBytes]) {
    if (!openFolder(false)) return false;
    Record r;
    bool damaged;
    return pick(0,r,data,OptionBytes,true,damaged)>=0 && r.bytes==OptionBytes;
}
bool writeOptions(const Byte data[OptionBytes]) { return write(0,data,OptionBytes,true); }

void list(Slot slots[Slots]) {
    memset(slots,0,sizeof(Slot)*Slots);
    if (!openFolder(false)) return;
    for (unsigned i=0;i<Slots;++i) {
        Slot& s=slots[i];
        Record r;
        Byte d[Info];
        bool damaged;
        if (pick(i+1,r,d,Info,false,damaged)<0) { s.status=damaged?Damaged:Empty; continue; }
        s.status=Used;
        s.playing=d[0]!=0;
        s.place.stage=d[1]; s.place.section=d[2]; s.place.eric=d[3];
        s.year=(unsigned short)(d[4]|d[5]<<8);
        s.month=d[6]; s.day=d[7]; s.hour=d[8]; s.minute=d[9];
    }
}

bool store(unsigned slot) {
    if (slot>=Slots) return false;
    fetched=0;
    memset(payload,0,Info);
    const unsigned n=bl_save_state(payload+Info);
    if (!n) { problem="THE GAME ISN'T RUNNING"; return false; }
    BLPlace p;
    if (bl_place(&p)) {
        payload[0]=1;
        payload[1]=p.stage; payload[2]=p.section; payload[3]=p.eric;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    payload[4]=(Byte)t.wYear; payload[5]=(Byte)(t.wYear>>8);
    payload[6]=(Byte)t.wMonth; payload[7]=(Byte)t.wDay;
    payload[8]=(Byte)t.wHour; payload[9]=(Byte)t.wMinute;
    return write(slot+1,payload,Info+n,false);
}

bool fetch(unsigned slot) {
    fetched=0;
    if (slot>=Slots || !openFolder(false)) return false;
    Record r;
    bool damaged;
    if (pick(slot+1,r,payload,Payload,true,damaged)<0) {
        problem=damaged?"THIS STATE IS DAMAGED":"THIS SLOT IS EMPTY";
        return false;
    }
    if (r.bytes<=Info) { problem="THIS STATE IS DAMAGED"; return false; }
    fetched=r.bytes-Info;
    return true;
}

bool apply() {
    if (fetched && bl_load_state(payload+Info,fetched)) return true;
    problem="THIS STATE DOESN'T FIT THIS VERSION";
    return false;
}
}
