// The disc, as the game sees it (rvl/DVD): one packed file with a sorted index, made on the Mac by empaqueta.py.
#include "rvl/DVD.h"
#include "rvl/OS.h"
#include "nucleo.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace {
struct Entrada { const char *nombre; u32 sitio, tam; };  // sitio: from its container's start, in steps of 32 bytes; its top bit: the second container
struct EnDisco { u32 nombre, sitio, tam; };
struct Cabecera { u32 marca, cuantas, nombres, datos; }; // datos: where the first file starts, in steps of 32
const u32 kMarca = 0x31445753;                           // "SWD1"

const u32 kSegundo = 0x80000000; // cambios.skyward, whose files count before the first one's
u32 cuantas; Entrada *indice;
OSThread lector; u8 pila[0x4000] __attribute__((aligned(8)));
OSThreadQueue hayTrabajo, hayFin;
struct Cola { DVDCommandBlock *primero; } colas[4]; // by priority, 0 first
DVDCommandBlock *enCurso;

inline DVDFileInfo *archivo(DVDCommandBlock *b) { return (DVDFileInfo *)b; } // the block is its first member
s32 lee(const DVDFileInfo *f, void *dst, u32 tam, u32 desde) {
    u32 hay = desde < f->size ? f->size - desde : 0;
    if (hay > tam) hay = tam;
    if (tam - hay > 0x10000) nucleo::falla("lectura imposible: %u bytes desde %u de un archivo de %u, a %p", unsigned(tam), unsigned(desde), unsigned(f->size), dst);
    if (hay && !nucleo::leeDisco((unsigned long long)(f->offset & ~kSegundo) * 32 + desde, dst, hay, f->offset >> 31)) return DVD_RESULT_FATAL;
    memset((u8 *)dst + hay, 0, tam - hay); // the game rounds sizes up past the end
    return s32(tam);
}
void *trabaja(void *) {
    OSDisableInterrupts();
    for (;;) {
        int p = 0;
        while (p < 4 && !colas[p].primero) ++p;
        if (p == 4) { OSSleepThread(&hayTrabajo); continue; }
        DVDCommandBlock *b = colas[p].primero;
        colas[p].primero = b->next;
        enCurso = b; b->state = DVD_STATE_BUSY;
        OSEnableInterrupts();
        const s32 n = lee(archivo(b), b->addr, b->length, b->offset);
        OSDisableInterrupts();
        b->transferSize = b->transferTotal = n > 0 ? n : 0;
        b->state = n < 0 ? DVD_STATE_FATAL : DVD_STATE_IDLE;
        enCurso = 0;
        if (archivo(b)->callback) archivo(b)->callback(n, archivo(b));
        OSWakeupThread(&hayFin);
    }
    return 0;
}
void limpia(const char *ruta, char *a, u32 max) { // small letters, no bar at either end
    while (*ruta == '/' || *ruta == '.') ++ruta;
    u32 n = 0;
    for (; *ruta && n + 1 < max; ++ruta) if (*ruta != '/' || (n && a[n - 1] != '/')) a[n++] = char(tolower((u8)*ruta));
    while (n && a[n - 1] == '/') --n;
    a[n] = 0;
}
inline const char *nombre(u32 i) { return indice[i].nombre; }
u32 primero(const char *n) { // the first entry not before n
    u32 a = 0, b = cuantas;
    while (a < b) { const u32 m = (a + b) / 2; if (strcmp(nombre(m), n) < 0) a = m + 1; else b = m; }
    return a;
}
} // namespace

extern "C" {

// The game's files, and over them those of the second container: both lists are sorted, and so is what comes out.
static bool abre(const char *ruta, int cual, Entrada *&e, u32 &n) {
    Cabecera cab; e = 0; n = 0;
    if (!nucleo::abreDisco(ruta, cual) || !nucleo::leeDisco(0, &cab, sizeof cab, cual) || cab.marca != kMarca) return false;
    EnDisco *d = (EnDisco *)malloc(cab.cuantas * sizeof(EnDisco)); char *nombres = (char *)malloc(cab.nombres); e = (Entrada *)malloc(cab.cuantas * sizeof(Entrada));
    if (!d || !nombres || !e || !nucleo::leeDisco(sizeof cab, d, cab.cuantas * sizeof(EnDisco), cual) || !nucleo::leeDisco(sizeof cab + cab.cuantas * sizeof(EnDisco), nombres, cab.nombres, cual)) return false;
    for (n = 0; n < cab.cuantas; ++n) { e[n].nombre = nombres + d[n].nombre; e[n].sitio = (cab.datos + d[n].sitio) | (cual ? kSegundo : 0); e[n].tam = d[n].tam; }
    free(d);
    return true;
}
BOOL swAbreDisco(const char *ruta, const char *encima) {
    Entrada *a, *b; u32 na, nb;
    if (!abre(ruta, 0, a, na)) return FALSE;
    if (!encima || !abre(encima, 1, b, nb)) { indice = a; cuantas = na; return TRUE; }
    indice = (Entrada *)malloc((na + nb) * sizeof(Entrada)); if (!indice) return FALSE;
    for (u32 i = 0, k = 0; i < na || k < nb;) {
        const int c = i == na ? 1 : k == nb ? -1 : strcmp(a[i].nombre, b[k].nombre);
        if (c < 0) indice[cuantas++] = a[i++]; else { indice[cuantas++] = b[k++]; if (!c) ++i; }
    }
    free(a); free(b);
    return TRUE;
}
void DVDInit(void) {
    if (lector.stackBegin) return;
    OSCreateThread(&lector, trabaja, 0, pila + sizeof pila, sizeof pila, 6, OS_THREAD_DETACHED);
    OSResumeThread(&lector);
}

s32 DVDConvertPathToEntrynum(const char *ruta) {
    char n[256]; limpia(ruta, n, sizeof n);
    const u32 i = primero(n);
    return i < cuantas && !strcmp(nombre(i), n) ? s32(i) : -1;
}
BOOL DVDFastOpen(s32 i, DVDFileInfo *f) {
    if (i < 0 || u32(i) >= cuantas) return FALSE;
    memset(f, 0, sizeof *f);
    f->offset = indice[i].sitio; f->size = indice[i].tam;
    return TRUE;
}
BOOL DVDOpen(const char *ruta, DVDFileInfo *f) { return DVDFastOpen(DVDConvertPathToEntrynum(ruta), f); }
s32 DVDCancel(DVDCommandBlock *b) {
    const BOOL s = OSDisableInterrupts();
    for (int p = 0; p < 4; ++p) for (DVDCommandBlock **q = &colas[p].primero; *q; q = &(*q)->next)
        if (*q == b) { *q = b->next; b->state = DVD_STATE_CANCELED; OSRestoreInterrupts(s); return 0; }
    while (enCurso == b) OSSleepThread(&hayFin);
    OSRestoreInterrupts(s);
    return 0;
}
BOOL DVDCancelAsync(DVDCommandBlock *b, DVDCommandCallback fin) { DVDCancel(b); if (fin) fin(0, b); return TRUE; }
BOOL DVDClose(DVDFileInfo *f) { DVDCancel(&f->block); return TRUE; }

BOOL DVDReadAsyncPrio(DVDFileInfo *f, void *dst, s32 tam, s32 desde, DVDAsyncCallback fin, s32 prio) {
    const BOOL s = OSDisableInterrupts();
    DVDCommandBlock *b = &f->block, **q = &colas[prio & 3].primero;
    f->callback = fin; b->addr = dst; b->length = tam; b->offset = desde; b->next = 0; b->state = DVD_STATE_WAITING;
    while (*q) q = &(*q)->next;
    *q = b;
    OSWakeupThread(&hayTrabajo);
    OSRestoreInterrupts(s);
    return TRUE;
}
s32 DVDReadPrio(DVDFileInfo *f, void *dst, s32 tam, s32 desde, s32) { return lee(f, dst, tam, desde); }
// Two cloths whose first shape the game has written in its modules: telas.bin, taken from the user's disc (datos/telas.py).
void swTelas(void *a, unsigned desde, unsigned cuantos) {
    float *v = (float *)a; DVDFileInfo f;
    for (unsigned i = 0; i < cuantos; ++i) if (v[i] != 0) return; // it already has it
    if (DVDOpen("telas.bin", &f)) lee(&f, v, cuantos * 4, desde * 4);
}
s32 DVDGetCommandBlockStatus(const DVDCommandBlock *b) { return b->state; }
s32 DVDGetDriveStatus(void) { return DVD_STATE_IDLE; }
BOOL DVDCheckDiskAsync(DVDCommandBlock *b, DVDAsyncCallback fin) { b->state = DVD_STATE_IDLE; if (fin) fin(TRUE, archivo(b)); return TRUE; }

// A folder is a run of names with the same start: entryNum is the first, location how much of the name to skip.
BOOL DVDOpenDir(const char *ruta, DVDDir *d) {
    char n[256]; limpia(ruta, n, sizeof n - 1);
    if (*n) strcat(n, "/");
    d->entryNum = d->next = primero(n); d->location = strlen(n);
    return d->next < cuantas && !strncmp(nombre(d->next), n, d->location);
}
BOOL DVDReadDir(DVDDir *d, DVDDirEntry *e) {
    static char carpeta[128];
    const u32 i = d->next;
    if (i >= cuantas || strncmp(nombre(i), nombre(d->entryNum), d->location)) return FALSE;
    char *resto = const_cast<char *>(indice[i].nombre) + d->location, *barra = strchr(resto, '/');
    e->entryNum = i; e->isDir = barra != 0; e->name = resto; d->next = i + 1;
    if (barra) {
        const u32 n = barra - resto + 1;
        while (d->next < cuantas && !strncmp(nombre(d->next), nombre(i), d->location + n)) ++d->next;
        const u32 k = n - 1 < sizeof carpeta - 1 ? n - 1 : sizeof carpeta - 1;
        memcpy(carpeta, resto, k); carpeta[k] = 0; e->name = carpeta;
    }
    return TRUE;
}
BOOL DVDCloseDir(DVDDir *) { return TRUE; }

} // extern "C"
