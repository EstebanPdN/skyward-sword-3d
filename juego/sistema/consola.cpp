// What is left of the Wii's own libraries: memory arenas, caches, settings, saves, archives (ARC), compression (CX)
// and texture palettes (TPL). The files on the card are already in the 3DS's byte order (see voltea.py).
#include "common.h"
#include "rvl/ARC.h"
#include "rvl/CX/cx.h"
#include "rvl/HBM/HBM.h"
#include "rvl/NAND.h"
#include "rvl/OS.h"
#include "rvl/SC.h"
#include "rvl/TPL.h"
#include "nucleo.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern "C" {

// ---- Memory: the two blocks the game divides into heaps. Linear memory: the GPU reads textures and vertices from it ----
void *linearMemAlign(size_t n, size_t alinea); u32 linearSpaceFree(void);
static u8 *arena[2][2]; void *swMemoria[2]; u32 swMemoriaTam[2]; // arena: what the game has not taken yet; swMemoria: all of it, for the dumps
void swPreparaMemoria(u32 mem1, u32 mem2) {
    const u32 n[2] = {mem1, mem2};
    for (int i = 0; i < 2; i++) {
        arena[i][0] = (u8 *)linearMemAlign(n[i], 0x1000);
        if (arena[i][0] == nullptr) nucleo::falla("No hay memoria: MEM%d pide %u KB y quedan %u KB.\nEl juego necesita una New 3DS con 124 MB.", i + 1, unsigned(n[i] / 1024), unsigned(linearSpaceFree() / 1024));
        memset(arena[i][0], 0, n[i]);
        arena[i][1] = arena[i][0] + n[i]; swMemoria[i] = arena[i][0]; swMemoriaTam[i] = n[i];
        OSReport("MEM%d: %p, %u KB; quedan %u KB lineales\n", i + 1, arena[i][0], unsigned(n[i] / 1024), unsigned(linearSpaceFree() / 1024));
    }
}
void *OSGetMEM1ArenaLo(void) { return arena[0][0]; }
void *OSGetMEM1ArenaHi(void) { return arena[0][1]; }
void *OSGetMEM2ArenaLo(void) { return arena[1][0]; }
void *OSGetMEM2ArenaHi(void) { return arena[1][1]; }
void *OSGetArenaLo(void) { return arena[0][0]; }
void *OSGetArenaHi(void) { return arena[0][1]; }
void OSSetMEM1ArenaLo(void *p) { arena[0][0] = (u8 *)p; }
void OSSetMEM1ArenaHi(void *p) { arena[0][1] = (u8 *)p; }
void OSSetMEM2ArenaLo(void *p) { arena[1][0] = (u8 *)p; }
void OSSetMEM2ArenaHi(void *p) { arena[1][1] = (u8 *)p; }
void OSSetArenaLo(void *p) { arena[0][0] = (u8 *)p; }
void OSSetArenaHi(void *p) { arena[0][1] = (u8 *)p; }
u32 OSGetPhysicalMem1Size(void) { return 0x1800000; }
u32 OSGetPhysicalMem2Size(void) { return 0x4000000; }

// ---- Caches: the 3DS's own calls are made by the renderer, where a buffer is handed to the GPU ----
void DCInvalidateRange(const void *, u32) {}
void DCFlushRange(const void *, u32) {}
void DCStoreRange(const void *, u32) {}
void DCFlushRangeNoSync(const void *, u32) {}
void DCStoreRangeNoSync(const void *, u32) {}
void DCZeroRange(const void *p, u32 n) { memset((void *)p, 0, n); }
void ICInvalidateRange(const void *, u32) {}
void LCEnable(void) {}
void LCDisable(void) {}
void LCLoadBlocks(void *dst, const void *src, u32 n) { memcpy(dst, src, (n ? n : 128) * 32); }
void LCStoreBlocks(void *dst, const void *src, u32 n) { memcpy(dst, src, (n ? n : 128) * 32); }
u32 LCStoreData(void *dst, const void *src, u32 n) { memcpy(dst, src, n); return (n + 4095) / 4096; }
u32 LCQueueLength(void) { return 0; }
void LCQueueWait(u32) {}
void PPCSync(void) {}
u32 PPCMfmsr(void) { return 0x8000; }
void PPCMtmsr(u32) {}

// ---- Settings: English, widescreen (the 3DS's top screen is 5:3), 60 Hz ----
void SCInit(void) {}
u32 SCCheckStatus(void) { return 0; }
u8 SCGetAspectRatio(void) { return SC_ASPECT_WIDE; }
u8 SCGetEuRgb60Mode(void) { return SC_EURGB_60_HZ; }
u8 SCGetProgressiveMode(void) { return 1; }
u8 SCGetLanguage(void) { return SC_LANG_EN; }
BOOL SCGetMplsMoviePlay(void) { return true; }
SCSoundMode SCGetSoundMode(void) { return SC_SND_STEREO; }

// ---- The date, from the ticks since the year 2000 ----
void OSTicksToCalendarTime(OSTime t, OSCalendarTime *c) {
    const time_t s = time_t(t / 60750000) + 946684800; const u32 resto = u32(t % 60750000); struct tm d; gmtime_r(&s, &d);
    c->sec = d.tm_sec; c->min = d.tm_min; c->hour = d.tm_hour; c->month_day = d.tm_mday; c->month = d.tm_mon; c->year = d.tm_year + 1900; c->week_day = d.tm_wday; c->year_day = d.tm_yday;
    c->msec = resto / 60750; c->usec = resto % 60750 * 1000 / 60750;
}

// ---- Exceptions, reset and other system services ----
OSErrorHandler OSSetErrorHandler(u16, OSErrorHandler) { return nullptr; }
void OSProtectRange(u32, void *, u32, u32) {}
void OSFillFPUContext(OSContext *) {}
void *OSGetStackPointer(void) { return __builtin_frame_address(0); }
u32 OSCalcCRC32(const void *p, u32 n) {
    u32 c = ~0u;
    for (const u8 *b = (const u8 *)p; n--; b++) { c ^= *b; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
    return ~c;
}

// ---- Saves: one file on the card for each NAND file ----
#define CARPETA "sdmc:/3ds/Skyward/"
static void ruta(char *out, const char *p) {
    const char *b = strrchr(p, '/');
    snprintf(out, 128, CARPETA "%s", b ? b + 1 : p);
}
static FILE *abiertos[8];
static NANDResult abre(const char *path, NANDFileInfo *info, u8 modo) {
    char r[128]; ruta(r, path);
    FILE *f = fopen(r, modo == NAND_ACCESS_READ ? "rb" : "r+b");
    if (f == nullptr) return NAND_RESULT_NOEXISTS;
    for (int i = 0; i < 8; i++) if (abiertos[i] == nullptr) { abiertos[i] = f; info->fd = i; info->access = modo; return NAND_RESULT_OK; }
    fclose(f);
    return NAND_RESULT_MAXFD;
}
static FILE *de(NANDFileInfo *info) { return u32(info->fd) < 8 ? abiertos[info->fd] : nullptr; }
NANDResult NANDCreate(const char *path, u8, u8) {
    char r[128]; ruta(r, path); struct stat st;
    if (stat(r, &st) == 0) return NAND_RESULT_EXISTS;
    mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/Skyward", 0777);
    FILE *f = fopen(r, "wb");
    if (f == nullptr) return NAND_RESULT_ACCESS;
    fclose(f);
    return NAND_RESULT_OK;
}
NANDResult NANDDelete(const char *path) { char r[128]; ruta(r, path); return remove(r) == 0 ? NAND_RESULT_OK : NAND_RESULT_NOEXISTS; }
NANDResult NANDOpen(const char *path, NANDFileInfo *info, u8 modo) { return abre(path, info, modo); }
NANDResult NANDClose(NANDFileInfo *info) { FILE *f = de(info); if (f == nullptr) return NAND_RESULT_INVALID; abiertos[info->fd] = nullptr; info->fd = -1; return fclose(f) == 0 ? NAND_RESULT_OK : NAND_RESULT_UNKNOWN; }
NANDResult NANDRead(NANDFileInfo *info, void *buf, u32 n) { FILE *f = de(info); return f ? NANDResult(fread(buf, 1, n, f)) : NAND_RESULT_INVALID; }
NANDResult NANDWrite(NANDFileInfo *info, const void *buf, u32 n) { FILE *f = de(info); return f ? NANDResult(fwrite(buf, 1, n, f)) : NAND_RESULT_INVALID; }
NANDResult NANDSeek(NANDFileInfo *info, s32 o, NANDSeekMode w) { FILE *f = de(info); return f && fseek(f, o, w == NAND_SEEK_BEG ? SEEK_SET : w == NAND_SEEK_CUR ? SEEK_CUR : SEEK_END) == 0 ? NANDResult(ftell(f)) : NAND_RESULT_INVALID; }
NANDResult NANDReadAsync(NANDFileInfo *info, void *buf, u32 n, NANDAsyncCallback cb, NANDCommandBlock *b) { const NANDResult r = NANDRead(info, buf, n); if (cb) cb(r, b); return NAND_RESULT_OK; }
NANDResult NANDWriteAsync(NANDFileInfo *info, const void *buf, u32 n, NANDAsyncCallback cb, NANDCommandBlock *b) { const NANDResult r = NANDWrite(info, buf, n); if (cb) cb(r, b); return NAND_RESULT_OK; }
NANDResult NANDGetLength(NANDFileInfo *info, u32 *n) {
    FILE *f = de(info); if (f == nullptr) return NAND_RESULT_INVALID;
    const long a = ftell(f); fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, a, SEEK_SET);
    return NAND_RESULT_OK;
}
NANDResult NANDGetType(const char *path, u8 *tipo) {
    char r[128]; ruta(r, path); struct stat st;
    if (r[sizeof(CARPETA) - 1] == 0) { *tipo = NAND_FILE_TYPE_DIR; return NAND_RESULT_OK; }
    if (stat(r, &st) != 0) return NAND_RESULT_NOEXISTS;
    *tipo = S_ISDIR(st.st_mode) ? NAND_FILE_TYPE_DIR : NAND_FILE_TYPE_FILE;
    return NAND_RESULT_OK;
}
NANDResult NANDMove(const char *, const char *) { return NAND_RESULT_OK; } // every file is already in the one folder
NANDResult NANDGetHomeDir(char *d) { strcpy(d, "/"); return NAND_RESULT_OK; }
NANDResult NANDGetCurrentDir(char *d) { strcpy(d, "/"); return NAND_RESULT_OK; }
NANDResult NANDChangeDir(const char *) { return NAND_RESULT_OK; }
NANDResult NANDCreateDir(const char *, u8, u8) { return NAND_RESULT_OK; }
NANDResult NANDCheck(u32, u32, u32 *r) { *r = 0; return NAND_RESULT_OK; }
void NANDInitBanner(NANDBanner *b, u32 flags, const wchar_t *titulo, const wchar_t *sub) { memset(b, 0, sizeof *b); b->flags = flags; }
// A safe write goes to a second file, which takes the first one's place only when it is complete.
NANDResult NANDSimpleSafeOpen(const char *path, NANDFileInfo *info, int modo, void *, size_t) {
    char r[128], t[132]; ruta(r, path);
    info->tempFd = modo != NAND_ACCESS_READ;
    if (!info->tempFd) return abre(path, info, modo);
    snprintf(t, sizeof t, "%s.t", r); snprintf(info->openPath, sizeof info->openPath, "%s", path);
    FILE *a = fopen(r, "rb"), *b = fopen(t, "w+b");
    if (b == nullptr) { if (a) fclose(a); return NAND_RESULT_NOEXISTS; }
    if (a) { static char bloque[4096]; size_t n; while ((n = fread(bloque, 1, sizeof bloque, a)) > 0) fwrite(bloque, 1, n, b); fclose(a); rewind(b); }
    for (int i = 0; i < 8; i++) if (abiertos[i] == nullptr) { abiertos[i] = b; info->fd = i; return NAND_RESULT_OK; }
    fclose(b);
    return NAND_RESULT_MAXFD;
}
NANDResult NANDSimpleSafeClose(NANDFileInfo *info) {
    const NANDResult r = NANDClose(info);
    if (r != NAND_RESULT_OK || !info->tempFd) return r;
    char d[128], t[132], v[132]; ruta(d, info->openPath); snprintf(t, sizeof t, "%s.t", d); snprintf(v, sizeof v, "%s.v", d);
    remove(v); rename(d, v);
    if (rename(t, d) != 0) { rename(v, d); return NAND_RESULT_ACCESS; }
    remove(v);
    return NAND_RESULT_OK;
}
NANDResult NANDSimpleSafeCancel(NANDFileInfo *info) { const NANDResult r = NANDClose(info); if (info->tempFd) { char d[128], t[132]; ruta(d, info->openPath); snprintf(t, sizeof t, "%s.t", d); remove(t); } return r; }

// ---- Archives (U8): a list of nodes, then their names, then the files ----
#define ES_CARPETA(n) ((n).packed_type_name >> 24)
#define NOMBRE(h, n) ((h)->strings + ((n).packed_type_name & 0xFFFFFF))
BOOL ARCInitHandle(void *bin, ARCHandle *h) {
    ARCHeader *c = (ARCHeader *)bin;
    if (c->magic != 0x55AA382D) OSPanic(__FILE__, __LINE__, "ARCInitHandle: bad archive format");
    h->header = c; h->nodes = (ARCNode *)((u8 *)bin + c->nodes.offset); h->file = (u8 *)bin + c->files.offset;
    h->count = h->nodes[0].folder.sibling_next; h->strings = (const char *)&h->nodes[h->count]; h->fstSize = c->nodes.size; h->entrynum = 0;
    return true;
}
static inline char baja(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
s32 ARCConvertPathToEntrynum(ARCHandle *h, const char *p) {
    u32 dir = h->entrynum;
    while (true) {
        if (*p == 0) return dir;
        if (*p == '/') { dir = 0; p++; continue; }
        if (p[0] == '.' && (p[1] == '/' || p[1] == 0)) { p += p[1] ? 2 : 1; if (*p == 0) return dir; continue; }
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == 0)) { dir = h->nodes[dir].folder.parent; p += p[2] ? 3 : 2; continue; }
        u32 n = 0; while (p[n] && p[n] != '/') n++;
        u32 i = dir + 1; const u32 fin = h->nodes[dir].folder.sibling_next; bool ok = false;
        for (; i < fin; i = ES_CARPETA(h->nodes[i]) ? h->nodes[i].folder.sibling_next : i + 1) {
            if (p[n] && !ES_CARPETA(h->nodes[i])) continue;
            const char *s = NOMBRE(h, h->nodes[i]); u32 k = 0;
            while (k < n && s[k] && baja(s[k]) == baja(p[k])) k++;
            if (k == n && s[k] == 0) { ok = true; break; }
        }
        if (!ok) return -1;
        if (p[n] == 0) return i;
        dir = i; p += n + 1;
    }
}
BOOL ARCFastOpen(ARCHandle *h, s32 i, ARCFileInfo *f) {
    if (i < 0 || u32(i) >= h->count || ES_CARPETA(h->nodes[i])) return false;
    f->handle = h; f->offset = h->nodes[i].file.offset; f->size = h->nodes[i].file.size;
    return true;
}
BOOL ARCOpen(ARCHandle *h, const char *p, ARCFileInfo *f) { return ARCFastOpen(h, ARCConvertPathToEntrynum(h, p), f); }
void *ARCGetStartAddrInMem(ARCFileInfo *f) { return (u8 *)f->handle->header + f->offset; }
s32 ARCGetStartOffset(ARCFileInfo *f) { return f->offset; }
u32 ARCGetLength(ARCFileInfo *f) { return f->size; }
BOOL ARCClose(ARCFileInfo *) { return true; }
BOOL ARCChangeDir(ARCHandle *h, const char *p) { const s32 i = ARCConvertPathToEntrynum(h, p); if (i < 0 || !ES_CARPETA(h->nodes[i])) return false; h->entrynum = i; return true; }
BOOL ARCOpenDir(ARCHandle *h, const char *p, ARCDir *d) {
    const s32 i = ARCConvertPathToEntrynum(h, p);
    if (i < 0 || !ES_CARPETA(h->nodes[i])) return false;
    d->handle = (ARCHeader *)h; d->entryNum = i; d->location = i + 1; d->next = h->nodes[i].folder.sibling_next;
    return true;
}
BOOL ARCReadDir(ARCDir *d, ARCDirEntry *e) {
    ARCHandle *h = (ARCHandle *)d->handle; const u32 i = d->location;
    if (i <= d->entryNum || i >= d->next) return false;
    e->handle = h; e->entryNum = i; e->isDir = ES_CARPETA(h->nodes[i]) != 0; e->name = NOMBRE(h, h->nodes[i]);
    d->location = e->isDir ? h->nodes[i].folder.sibling_next : i + 1;
    return true;
}
BOOL ARCCloseDir(ARCDir *) { return true; }

// ---- Palettes of textures ----
void TPLBind(TPLPalette *p) { // offsets into pointers, once
    if (p->version != 2142000 && p->version != 0x20AF30) return;
    if (p->descriptors != nullptr && u32(p->descriptors) >= 0x80000) return;
    u8 *b = (u8 *)p; p->descriptors = (TPLDescriptor *)(b + u32(p->descriptors));
    for (u32 i = 0; i < p->numImages; i++) {
        TPLDescriptor &d = p->descriptors[i];
        if (d.texHeader) { d.texHeader = (TPLHeader *)(b + u32(d.texHeader)); if (!d.texHeader->unpacked) { d.texHeader->data = (char *)b + u32(d.texHeader->data); d.texHeader->unpacked = 1; } }
        if (d.clutHeader) { d.clutHeader = (TPLClutHeader *)(b + u32(d.clutHeader)); if (!d.clutHeader->unpacked) { d.clutHeader->data = (char *)b + u32(d.clutHeader->data); d.clutHeader->unpacked = 1; } }
    }
}
TPLDescriptor *TPLGet(TPLPalette *p, u32 i) { return &p->descriptors[i % p->numImages]; }

// ---- Decompression, a piece at a time. The first byte says how: 0x10 and 0x11 are the two kinds of LZ ----
static inline u32 le(const u8 *p) { return p[1] | p[2] << 8 | p[3] << 16; }
u32 CXGetUncompressedSize(const void *p) { const u8 *b = (const u8 *)p; const u32 n = le(b); return n ? n : b[4] | b[5] << 8 | b[6] << 16 | b[7] << 24; }
struct Lz { u8 *d; s32 queda; u8 cab, ext, banderas, bits, ya, tam[4]; u8 b[4]; u8 nb; };
typedef char Cabe[sizeof(Lz) <= sizeof(CXUncompContextLZ) ? 1 : -1];
void CXInitUncompContextLZ(CXUncompContextLZ *c, void *dst) { memset(c, 0, sizeof *c); ((Lz *)c)->d = (u8 *)dst; }
s32 CXReadUncompLZ(CXUncompContextLZ *c, const void *src, u32 n) {
    Lz &z = *(Lz *)c; const u8 *s = (const u8 *)src, *fin = s + n;
    while (z.cab < 4 || (z.cab < 8 && z.cab >= 4 && z.queda == 0 && z.ya == 0)) {
        if (s == fin) return -1;
        if (z.cab == 0) { if ((*s & 0xF0) != 0x10) return CX_READ_ERR_1; z.ext = *s & 0xF; s++; z.cab = 1; continue; }
        if (z.cab < 4) { z.queda |= *s++ << (8 * (z.cab - 1)); if (++z.cab == 4 && z.queda) { z.cab = 8; z.ya = 1; } }
        else { z.tam[z.cab - 4] = *s++; if (++z.cab == 8) { z.queda = z.tam[0] | z.tam[1] << 8 | z.tam[2] << 16 | z.tam[3] << 24; z.ya = 1; if (z.queda == 0) return 0; } }
    }
    while (z.queda > 0) {
        if (z.bits == 0) { if (s == fin) return z.queda; z.banderas = *s++; z.bits = 8; }
        if (!(z.banderas & 0x80)) { if (s == fin) return z.queda; *z.d++ = *s++; z.queda--; }
        else {
            int hacen;
            while (true) { // how many bytes this reference takes
                hacen = z.nb == 0 ? 1 : !z.ext ? 2 : z.b[0] >> 4 == 0 ? 3 : z.b[0] >> 4 == 1 ? 4 : 2;
                if (z.nb >= hacen) break;
                if (s == fin) return z.queda;
                z.b[z.nb++] = *s++;
            }
            u32 l, o; const u8 *b = z.b;
            if (!z.ext) { l = (b[0] >> 4) + 3; o = (b[0] & 15) << 8 | b[1]; }
            else if (b[0] >> 4 == 0) { l = ((b[0] & 15) << 4 | b[1] >> 4) + 0x11; o = (b[1] & 15) << 8 | b[2]; }
            else if (b[0] >> 4 == 1) { l = ((b[0] & 15) << 12 | b[1] << 4 | b[2] >> 4) + 0x111; o = (b[2] & 15) << 8 | b[3]; }
            else { l = (b[0] >> 4) + 1; o = (b[0] & 15) << 8 | b[1]; }
            z.nb = 0;
            if (s32(l) > z.queda) l = z.queda;
            z.queda -= l;
            for (const u8 *r = z.d - o - 1; l--;) *z.d++ = *r++;
        }
        z.banderas <<= 1; z.bits--;
    }
    return 0;
}
void CXUncompressLZ(const void *src, void *dst) { CXUncompContextLZ c; CXInitUncompContextLZ(&c, dst); CXReadUncompLZ(&c, src, 0x7FFFFFFF - u32(src)); }

} // extern "C"
