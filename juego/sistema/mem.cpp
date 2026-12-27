// The heap calls the game makes (rvl/MEM), on top of monton.hpp.
#include "rvl/MEM.h"
#include "rvl/OS.h"
#include "monton.hpp"
#include "../gpu/cola.h"
#include "port/lapiz.hpp"

using namespace monton;

namespace {
enum { kSueltos = 0x45585048, kPila = 0x46524D48 };

// Every heap hangs from the smallest one that contains it, or from here.
MEMiHeapHead *raiz;
inline MEMiHeapHead *&hijos(MEMiHeapHead *h) { return *(MEMiHeapHead **)(h ? &h->list.head : (void **)&raiz); }
inline MEMiHeapHead *&sig(MEMiHeapHead *h) { return *(MEMiHeapHead **)&h->link.next; }
inline bool dentro(const MEMiHeapHead *h, const void *p) { return (const u8 *)p >= (const u8 *)h && (const u8 *)p < h->end; }

// Memory that goes back: whatever picture still shows an image from it has to be done first.
void olvida(const void *p, u32 n) { swOlvida(p, n); port::lapiz::olvida(p, n); }

struct SinCortes { // the tree is touched from several threads
    BOOL antes;
    SinCortes() : antes(OSDisableInterrupts()) {}
    ~SinCortes() { OSRestoreInterrupts(antes); }
};
struct Cerrojo {
    MEMiHeapHead *h;
    explicit Cerrojo(MEMiHeapHead *h) : h(h) { LockHeap(h); }
    ~Cerrojo() { UnlockHeap(h); }
};

MEMiHeapHead *busca(const void *p, const MEMiHeapHead *salvo) {
    MEMiHeapHead *mejor = 0;
    for (MEMiHeapHead *h = raiz; h;) {
        if (h != salvo && dentro(h, p)) { mejor = h; h = hijos(h); }
        else h = sig(h);
    }
    return mejor;
}
template <class T> T *cuerpo(MEMiHeapHead *h) { return (T *)(h + 1); }

template <class T> MEMiHeapHead *crea(void *start, u32 size, u16 opt, u32 magic) {
    u8 *de = sube((u8 *)start, kPaso), *a = baja((u8 *)start + size, kPaso);
    // A frame heap may contain just its two cursors and state stack after the
    // header. EGG::AssertHeap uses exactly that layout, with no payload.
    // Only an expandable heap needs a free block to start with.
    const size_t minimo = sizeof(MEMiHeapHead) + sizeof(T) + (magic == kSueltos ? kMinimo : 0);
    if (a < de || size_t(a - de) < minimo) return 0;
    MEMiHeapHead *h = (MEMiHeapHead *)de;
    memset(h, 0, sizeof *h);
    h->magic = magic; h->start = de + sizeof *h + sizeof(T); h->end = a;
    SetOptForHeap(h, opt);
    OSInitMutex(&h->mutex);
    cuerpo<T>(h)->empieza(h->start, h->end);
    SinCortes s;
    MEMiHeapHead *&lista = hijos(busca(h, h));
    sig(h) = lista; lista = h;
    return h;
}
MEMiHeapHead *destruye(MEMiHeapHead *h) {
    olvida(h, h->end - (u8 *)h);
    SinCortes s;
    for (MEMiHeapHead **p = &hijos(busca(h, h)); *p; p = &sig(*p))
        if (*p == h) { *p = sig(h); break; }
    h->magic = 0;
    return h;
}
// The PICA reads images from multiples of 128, so whatever can be a file starts there and not at the game's 32. A heap measured to the byte has no
// room for that: there the 32 stays.
template <class T> void *pide(MEMiHeapHead *h, u32 size, s32 align) {
    void *p = size >= 4096 && (align == 32 || align == -32) ? cuerpo<T>(h)->pide(size, align * 4) : 0;
    if (!p) p = cuerpo<T>(h)->pide(size, align);
    if (p) FillAllocMemory(h, p, size);
    return p;
}
} // namespace

extern "C" {

MEMiHeapHead *MEMFindContainHeap(const void *p) { SinCortes s; return busca(p, 0); }
MEMiHeapHead *MEMFindParentHeap(const MEMiHeapHead *h) { SinCortes s; return busca(h, h); }

// ---- Loose blocks ----

MEMiHeapHead *MEMCreateExpHeapEx(void *start, u32 size, u16 opt) { return crea<Sueltos>(start, size, opt, kSueltos); }
MEMiHeapHead *MEMDestroyExpHeap(MEMiHeapHead *h) { return destruye(h); }
void *MEMAllocFromExpHeapEx(MEMiHeapHead *h, u32 size, s32 align) { Cerrojo c(h); return pide<Sueltos>(h, size, align); }
void MEMFreeToExpHeap(MEMiHeapHead *h, void *p) { if (p) { olvida(p, Sueltos::de(p)->tam); Cerrojo c(h); cuerpo<Sueltos>(h)->suelta(p); } }
u32 MEMResizeForMBlockExpHeap(MEMiHeapHead *h, void *p, u32 size) { Cerrojo c(h); return cuerpo<Sueltos>(h)->cambia(p, size); }
u32 MEMGetTotalFreeSizeForExpHeap(MEMiHeapHead *h) { Cerrojo c(h); return cuerpo<Sueltos>(h)->libre(); }
u32 MEMGetAllocatableSizeForExpHeapEx(MEMiHeapHead *h, s32 align) { Cerrojo c(h); return cuerpo<Sueltos>(h)->mayor(align); }
u32 MEMGetAllocatableSizeForExpHeap(MEMiHeapHead *h) { return MEMGetAllocatableSizeForExpHeapEx(h, 4); }
void MEMSetGroupIdForExpHeap(MEMiHeapHead *h, u16 id) { cuerpo<Sueltos>(h)->grupo = id; }
void MEMSetAllocModeForExpHeap(MEMiHeapHead *h, u16 modo) { cuerpo<Sueltos>(h)->ajustado = modo & 1; }
u32 MEMGetSizeForMBlockExpHeap(const void *p) { return Sueltos::de(p)->tam; }
u32 MEMAdjustExpHeap(MEMiHeapHead *h) { Cerrojo c(h); h->end = cuerpo<Sueltos>(h)->recorta(h->end); return u32(h->end - (u8 *)h); }

// ---- From both ends ----

MEMiHeapHead *MEMCreateFrmHeapEx(void *start, u32 size, u16 opt) { return crea<Pila>(start, size, opt, kPila); }
MEMiHeapHead *MEMDestroyFrmHeap(MEMiHeapHead *h) { return destruye(h); }
void *MEMAllocFromFrmHeapEx(MEMiHeapHead *h, u32 size, s32 align) { Cerrojo c(h); return pide<Pila>(h, size, align); }
void MEMFreeToFrmHeap(MEMiHeapHead *h, u32 lados) { olvida(h->start, h->end - (u8 *)h->start); Cerrojo c(h); cuerpo<Pila>(h)->vacia(h->start, h->end, lados); }
u32 MEMGetAllocatableSizeForFrmHeapEx(MEMiHeapHead *h, s32 align) { Cerrojo c(h); return cuerpo<Pila>(h)->mayor(align); }
BOOL MEMRecordStateForFrmHeap(MEMiHeapHead *h, u32 id) { Cerrojo c(h); return cuerpo<Pila>(h)->anota(id); }
BOOL MEMFreeByStateToFrmHeap(MEMiHeapHead *h, u32 id) { olvida(h->start, h->end - (u8 *)h->start); Cerrojo c(h); return cuerpo<Pila>(h)->vuelve(id); }
u32 MEMResizeForMBlockFrmHeap(MEMiHeapHead *h, void *p, u32 size) { Cerrojo c(h); return cuerpo<Pila>(h)->cambia(p, size); }
u32 MEMAdjustFrmHeap(MEMiHeapHead *h) {
    Cerrojo c(h); Pila *p = cuerpo<Pila>(h);
    if (p->cola != h->end) return 0; // something still lives at the back
    h->end = p->cola = p->cab;
    return u32(h->end - (u8 *)h);
}

// ---- Allocators ----

void *MEMAllocFromAllocator(MEMAllocator *a, u32 size) { return a->funcs->allocFunc(a, size); }
void MEMFreeToAllocator(MEMAllocator *a, void *p) { a->funcs->freeFunc(a, p); }

} // extern "C"
