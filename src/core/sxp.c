#include "rx_types.h"
#include "sxp.h"
#include "util/sha1.h"

const SpGame sp_games[SP_COUNT] = {
    {"CASTLEVANIA BLOODLINES", "bloodlines.sxp", "4809cf80ced70e77bc7479bb652a9d9fe22ce7e6", 1048576}
};

int sp_identify(const unsigned char *image, unsigned size) {
    char digest[41];
    if (!image || size != SP_MAX) return -1;
    sha1_hex(image, size, digest);
    for (int i=0; i<SP_COUNT; ++i)
        if (size == sp_games[i].size && !memcmp(digest,sp_games[i].sha1,40)) return i;
    return -1;
}

static void put32(unsigned char *p, unsigned value) {
    for (int i=0;i<4;++i) p[i]=(unsigned char)(value>>(8*i));
}
void sp_header(unsigned game, unsigned total, unsigned char *p) {
    memset(p,0,SP_HEADER);
    if (game>=SP_COUNT) return;
    memcpy(p,"SXP1",4);
    p[4]=(unsigned char)(SP_FIRST_ID+game);
    p[5]=15;
    put32(p+8,sp_games[game].size);
    put32(p+12,total);
    memcpy(p+16,sp_games[game].sha1,40);
}

int sp_check(unsigned game, unsigned total, const unsigned char *p) {
    unsigned char expected[SP_HEADER];
    if (!p || game>=SP_COUNT || total<=SP_HEADER) return 0;
    unsigned pages=sp_games[game].size/SP_PAGE;
    if (total>SP_HEADER+pages*(SP_PAGE+2u) || total<SP_HEADER+3u*pages) return 0;
    sp_header(game,total,expected);
    return !memcmp(p,expected,SP_HEADER);
}

static int decode(const unsigned char *p, unsigned size, unsigned char *out) {
    unsigned i=0, w=0;
    while (i<size) {
        unsigned tag=p[i++], n;
        if (tag<128) {
            n=tag+1;
            if (n>size-i || n>SP_PAGE-w) return 0;
            memcpy(out+w,p+i,n);
            i+=n;
            w+=n;
        } else {
            n=(tag&127)+3;
            if (size-i<2 || n>SP_PAGE-w) return 0;
            unsigned distance=p[i]+256u*p[i+1];
            i+=2;
            if (!distance || distance>w) return 0;
            while (n--) { out[w]=out[w-distance]; ++w; }
        }
    }
    return w==SP_PAGE;
}

int sp_unpack(unsigned game, unsigned total, SpRead readBytes, void *ctx,
              unsigned char *image, unsigned capacity) {
    static unsigned char page[SP_PAGE];
    unsigned char h[SP_HEADER];
    if (!image || !readBytes || game>=SP_COUNT || capacity<sp_games[game].size) return 0;
    if (!readBytes(ctx,h,SP_HEADER) || !sp_check(game,total,h)) return 0;
    unsigned left=total-SP_HEADER;
    for (unsigned off=0; off<sp_games[game].size; off+=SP_PAGE) {
        if (left<2 || !readBytes(ctx,h,2)) return 0;
        left-=2;
        unsigned n=h[0]+256u*h[1];
        if (!n || n>SP_PAGE || n>left) return 0;
        if (n==SP_PAGE) {
            if (!readBytes(ctx,image+off,n)) return 0;
        } else if (!readBytes(ctx,page,n) || !decode(page,n,image+off)) return 0;
        left-=n;
    }
    return !left;
}
