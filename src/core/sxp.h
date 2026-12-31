/* SXP1 cartridge packages, as in Strike HD XB, with an ID of their own.
 * The wire format uses bytes only, independent of host ABI. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { SP_BLOODLINES=0, SP_COUNT, SP_FIRST_ID=16, SP_HEADER=64,
       SP_PAGE=32768, SP_MAX=1048576 };
typedef struct {
    const char *name;
    const char *file;
    const char *sha1;
    unsigned size;
} SpGame;
extern const SpGame sp_games[SP_COUNT];
typedef int (*SpRead)(void *context, unsigned char *dst, unsigned n);
int sp_identify(const unsigned char *image, unsigned size);
void sp_header(unsigned game, unsigned total, unsigned char *header);
int sp_check(unsigned game, unsigned total, const unsigned char *header);
/* Reads from the start of the package. The caller checks the decoded hash
 * with sp_identify before running a single instruction. One loader at a time. */
int sp_unpack(unsigned game, unsigned total, SpRead readBytes, void *context,
              unsigned char *image, unsigned capacity);
#ifdef __cplusplus
}
#endif
