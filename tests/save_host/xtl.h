// PC-only stand-in for the file calls in save.cpp. Files live in memory, and
// a test can make any single call fail, as if the console lost power there.
#pragma once
#include <cassert>
#include <cstring>
#include <map>
#include <string>
using DWORD=unsigned;
using HANDLE=void*;
using Bytes=std::string;
enum { MAX_PATH=260,GENERIC_READ=1,GENERIC_WRITE=2,FILE_SHARE_READ=1,OPEN_EXISTING=3,OPEN_ALWAYS=4,
       CREATE_ALWAYS=2,FILE_ATTRIBUTE_NORMAL=0,ERROR_SUCCESS=0,ERROR_ALREADY_EXISTS=183,ERROR_PATH_NOT_FOUND=3 };
struct SYSTEMTIME { unsigned short wYear,wMonth,wDay,wHour,wMinute; };
struct File { Bytes *data; size_t at; bool write; };
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
inline std::map<std::string,Bytes> disk;
inline bool container,offline;
inline int calls,failAt,opened;
inline bool dead;           // Everything fails after a power loss.
inline bool broken() { if(++calls==failAt) dead=true; return dead; }
inline DWORD XCreateSaveGame(const char *root,const wchar_t *name,DWORD how,DWORD,char *path,unsigned size) {
    assert(!strcmp(root,"U:\\") && !wcscmp(name,L"Bloodlines HD") && size==MAX_PATH);
    if (offline || (how==OPEN_EXISTING && !container)) return ERROR_PATH_NOT_FOUND;
    const DWORD r=container?ERROR_ALREADY_EXISTS:ERROR_SUCCESS;
    container=true;
    strcpy(path,"U:\\0123456789AB\\");
    return r;
}
inline HANDLE CreateFileA(const char *n,DWORD access,DWORD,void*,DWORD how,DWORD,void*) {
    if (how==CREATE_ALWAYS) { if(broken()) return INVALID_HANDLE_VALUE; disk[n]=""; }
    if (!disk.count(n)) return INVALID_HANDLE_VALUE;
    ++opened;
    return new File{&disk[n],0,access==GENERIC_WRITE};
}
inline int ReadFile(HANDLE h,void *p,DWORD n,DWORD *got,void*) {
    File *f=(File*)h;
    const size_t left=f->data->size()-f->at;
    *got=n<left?n:(DWORD)left;
    memcpy(p,f->data->data()+f->at,*got);
    f->at+=*got;
    return 1;
}
inline int WriteFile(HANDLE h,const void *p,DWORD n,DWORD *done,void*) {
    File *f=(File*)h;
    assert(f->write);
    const bool bad=broken();
    *done=bad?n/2:n;
    f->data->append((const char*)p,*done);
    return !bad;
}
inline int FlushFileBuffers(HANDLE) { return !broken(); }
inline DWORD GetFileSize(HANDLE h,void*) { return (DWORD)((File*)h)->data->size(); }
inline int CloseHandle(HANDLE h) { delete (File*)h; --opened; return 1; }
inline int DeleteFileA(const char *n) { if(broken()) return 0; disk.erase(n); return 1; }
inline void GetLocalTime(SYSTEMTIME *t) { *t={2026,12,31,20,5}; }
