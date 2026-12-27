// The two kinds of heap the game asks the system for, over plain memory. No console calls here, so it also runs on the Mac.
#ifndef SW_MONTON_HPP
#define SW_MONTON_HPP
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace monton {

enum { kPaso = sizeof(void *) }; // sizes and headers go in steps of this: 4 on the console
inline uint32_t redondea(uint32_t n) { return (n + kPaso - 1) & ~uint32_t(kPaso - 1); }
inline int32_t minimo(int32_t a) { return a >= 0 ? (a < kPaso ? int32_t(kPaso) : a) : (a > -kPaso ? -int32_t(kPaso) : a); }

inline uint8_t *sube(uint8_t *p, uintptr_t a) { return (uint8_t *)(((uintptr_t)p + a - 1) & ~(a - 1)); }
inline uint8_t *baja(uint8_t *p, uintptr_t a) { return (uint8_t *)((uintptr_t)p & ~(a - 1)); }

// ---- Heap of loose blocks ----

struct Bloque {
    uint16_t marca;    // kLibre or kUsado
    uint8_t hueco;     // bytes lost before this header, too few to be a block
    uint8_t grupo;
    uint32_t tam;      // bytes after the header
    Bloque *ant, *sig;
    uint8_t *datos() { return (uint8_t *)(this + 1); }
    uint8_t *fin() { return datos() + tam; }
};
struct Lista { Bloque *cab, *cola; };

enum { kLibre = 0x4C42, kUsado = 0x5553, kMinimo = sizeof(Bloque) + kPaso };

struct Sueltos {
    Lista libres;      // in order of address
    Lista usados;
    uint16_t grupo;
    uint16_t ajustado; // 0: the first block that is big enough. 1: the tightest one

    static void mete(Lista &l, Bloque *b, Bloque *tras) {
        b->ant = tras; b->sig = tras ? tras->sig : l.cab;
        (b->ant ? b->ant->sig : l.cab) = b;
        (b->sig ? b->sig->ant : l.cola) = b;
    }
    static void saca(Lista &l, Bloque *b) {
        (b->ant ? b->ant->sig : l.cab) = b->sig;
        (b->sig ? b->sig->ant : l.cola) = b->ant;
    }
    static Bloque *hazLibre(uint8_t *de, uint8_t *a) {
        Bloque *b = (Bloque *)de;
        b->marca = kLibre; b->hueco = 0; b->grupo = 0; b->tam = uint32_t(a - b->datos());
        return b;
    }
    void empieza(uint8_t *de, uint8_t *a) {
        memset(this, 0, sizeof *this);
        if (de + kMinimo <= a) mete(libres, hazLibre(de, a), 0);
    }

    // Where the data would go inside a free block, or null.
    static uint8_t *cabe(Bloque *b, uint32_t tam, int32_t alinea) {
        if (alinea >= 0) {
            uint8_t *p = sube(b->datos(), alinea);
            return p <= b->fin() && uint32_t(b->fin() - p) >= tam ? p : 0;
        }
        if (b->tam < tam) return 0;
        uint8_t *p = baja(b->fin() - tam, -alinea);
        return p >= b->datos() ? p : 0;
    }

    void *pide(uint32_t tam, int32_t alinea) {
        tam = redondea(tam ? tam : 1);
        alinea = minimo(alinea);
        Bloque *mejor = 0; uint8_t *sitio = 0;
        for (Bloque *b = alinea < 0 ? libres.cola : libres.cab; b; b = alinea < 0 ? b->ant : b->sig) {
            uint8_t *p = cabe(b, tam, alinea);
            if (!p || (mejor && b->tam >= mejor->tam)) continue;
            mejor = b; sitio = p;
            if (!ajustado || b->tam == tam) break;
        }
        if (!mejor) return 0;

        uint8_t *de = (uint8_t *)mejor - mejor->hueco, *a = mejor->fin();
        Bloque *tras = mejor->ant;
        saca(libres, mejor);
        uint8_t *cabecera = sitio - sizeof(Bloque), *fin = sitio + tam;
        uint8_t hueco = 0;
        if (cabecera - de >= ptrdiff_t(kMinimo)) { Bloque *r = hazLibre(de, cabecera); mete(libres, r, tras); tras = r; }
        else hueco = uint8_t(cabecera - de);
        if (a - fin >= ptrdiff_t(kMinimo)) mete(libres, hazLibre(fin, a), tras);
        else fin = a;

        Bloque *u = (Bloque *)cabecera;
        u->marca = kUsado; u->hueco = hueco; u->grupo = uint8_t(grupo); u->tam = uint32_t(fin - sitio);
        mete(usados, u, usados.cola);
        return sitio;
    }

    // Gives [de, a) back, joined to the free blocks it touches.
    void devuelve(uint8_t *de, uint8_t *a) {
        Bloque *tras = 0, *sig = libres.cab;
        while (sig && (uint8_t *)sig < de) { tras = sig; sig = sig->sig; }
        if (sig && (uint8_t *)sig == a) { a = sig->fin(); saca(libres, sig); }
        if (tras && tras->fin() == de) { tras->tam = uint32_t(a - tras->datos()); return; }
        mete(libres, hazLibre(de, a), tras);
    }
    static Bloque *de(const void *datos) { return (Bloque *)datos - 1; }
    void suelta(void *datos) {
        Bloque *b = de(datos);
        if (b->marca != kUsado) return;
        saca(usados, b);
        b->marca = 0;
        uint8_t *a = b->fin();
        devuelve((uint8_t *)b - b->hueco, a);
    }

    // The block keeps its place. Returns its new size, or 0 if it does not fit.
    uint32_t cambia(void *datos, uint32_t tam) {
        Bloque *b = de(datos);
        tam = redondea(tam ? tam : 1);
        if (tam > b->tam) {
            Bloque *l = libres.cab;
            while (l && (uint8_t *)l != b->fin()) l = l->sig;
            if (!l || uint32_t(l->fin() - b->datos()) < tam) return 0;
            saca(libres, l);
            b->tam = uint32_t(l->fin() - b->datos());
        }
        uint8_t *fin = b->datos() + tam, *a = b->fin();
        if (a - fin >= ptrdiff_t(kMinimo)) { b->tam = tam; devuelve(fin, a); }
        return b->tam;
    }

    uint32_t libre() const { uint32_t n = 0; for (Bloque *b = libres.cab; b; b = b->sig) n += b->tam; return n; }
    uint32_t mayor(int32_t alinea) const {
        uint32_t n = 0;
        alinea = minimo(alinea < 0 ? -alinea : alinea);
        for (Bloque *b = libres.cab; b; b = b->sig) {
            uint8_t *p = sube(b->datos(), alinea);
            if (p < b->fin() && uint32_t(b->fin() - p) > n) n = uint32_t(b->fin() - p);
        }
        return n;
    }
    // Cuts the free end off the heap. Returns where it now finishes.
    uint8_t *recorta(uint8_t *fin) {
        Bloque *b = libres.cola;
        if (!b || b->fin() != fin) return fin;
        saca(libres, b);
        return (uint8_t *)b;
    }
};

// ---- Heap that grows from both ends and is emptied at once ----

struct Marca { uint32_t id; uint8_t *cab, *cola; Marca *sig; };

struct Pila {
    uint8_t *cab, *cola;
    Marca *marcas;
    void empieza(uint8_t *de, uint8_t *a) { cab = de; cola = a; marcas = 0; }
    void *pide(uint32_t tam, int32_t alinea) {
        tam = redondea(tam ? tam : 1);
        alinea = minimo(alinea);
        if (alinea >= 0) {
            uint8_t *p = sube(cab, alinea);
            if (p > cola || uint32_t(cola - p) < tam) return 0;
            cab = p + tam;
            return p;
        }
        if (uint32_t(cola - cab) < tam) return 0;
        uint8_t *p = baja(cola - tam, -alinea);
        if (p < cab) return 0;
        cola = p;
        return p;
    }
    void vacia(uint8_t *de, uint8_t *a, unsigned lados) {
        if (lados & 1) { cab = de; marcas = 0; }
        if (lados & 2) { cola = a; for (Marca *m = marcas; m; m = m->sig) m->cola = a; }
    }
    bool anota(uint32_t id) {
        uint8_t *antes = cab;
        Marca *m = (Marca *)pide(sizeof(Marca), sizeof(void *));
        if (!m) return false;
        m->id = id; m->cab = antes; m->cola = cola; m->sig = marcas;
        marcas = m;
        return true;
    }
    // Back to a mark: the one with this id, or the last one if id is 0.
    bool vuelve(uint32_t id) {
        Marca *m = marcas;
        while (m && id && m->id != id) m = m->sig;
        if (!m) return false;
        cab = m->cab; cola = m->cola; marcas = m->sig;
        return true;
    }
    uint32_t mayor(int32_t alinea) const {
        uint8_t *p = sube(cab, minimo(alinea < 0 ? -alinea : alinea));
        return p > cola ? 0 : uint32_t(cola - p);
    }
    // Only the last block from the front can change size.
    uint32_t cambia(void *datos, uint32_t tam) {
        uint8_t *p = (uint8_t *)datos;
        tam = redondea(tam ? tam : 1);
        if (p > cab || uint32_t(cola - p) < tam) return 0;
        cab = p + tam;
        return tam;
    }
};
} // namespace monton
#endif
