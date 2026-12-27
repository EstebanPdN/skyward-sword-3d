// Desde port/juego: c++ -std=gnu++11 -O2 -Wall -fsanitize=address,undefined pruebas/monton.cpp -o /tmp/monton && /tmp/monton
// Random use of both heaps against a list of what should be alive: nothing overlaps, nothing is lost, all comes back.
#include "../sistema/monton.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <vector>
static long bad, all;
#define SI(c) do { ++all; if (!(c)) { if (bad++ < 10) printf("mal %d: %s\n", __LINE__, #c); } } while (0)
struct Vivo { uint8_t *p; uint32_t n; uint8_t v; };
static unsigned r(unsigned n) { return unsigned(rand()) % n; }

int main() {
    using namespace monton;
    const uint32_t N = 1 << 18;
    std::vector<uint64_t> mem(N / 8);
    uint8_t *de = (uint8_t *)&mem[0], *a = de + N;
    for (int s = 0; s < 40; ++s) {
        srand(s);
        Sueltos h; h.empieza(de, a); h.ajustado = s & 1;
        const uint32_t total = h.libre();
        std::vector<Vivo> v;
        for (int i = 0; i < 6000; ++i) {
            const unsigned que = r(10);
            if (que < 5 || v.empty()) {
                const uint32_t n = r(20) ? r(900) : r(40000);
                int al = 4 << r(6); if (r(3) == 0) al = -al;
                const uint32_t cabe = h.mayor(4);
                Vivo x = {(uint8_t *)h.pide(n, al), n, uint8_t(r(256))};
                if (!x.p) { SI(n + 2 * abs(al) + 2 * kPaso > cabe); continue; }
                SI((uintptr_t)x.p % abs(al) == 0); SI(x.p >= de && x.p + n <= a); SI(Sueltos::de(x.p)->tam >= n);
                memset(x.p, x.v, n); v.push_back(x);
            } else if (que < 6) {
                Vivo &x = v[r(v.size())];
                const uint32_t n = r(1500), k = h.cambia(x.p, n);
                if (k) { SI(k >= n); for (uint32_t j = 0; j < n && j < x.n; j += 13) SI(x.p[j] == x.v); memset(x.p, x.v, n); x.n = n; }
            } else {
                const unsigned k = r(v.size()); Vivo x = v[k]; bool ok = true;
                for (uint32_t j = 0; j < x.n; ++j) ok &= x.p[j] == x.v;
                SI(ok); h.suelta(x.p); v[k] = v.back(); v.pop_back();
            }
            if (i % 50 == 0) {
                uint8_t *u = 0; bool ok = true;
                for (Bloque *b = h.libres.cab; b; b = b->sig) { ok &= (uint8_t *)b > u && b->marca == kLibre; u = b->fin(); }
                SI(ok);
            }
        }
        while (!v.empty()) { h.suelta(v.back().p); v.pop_back(); }
        SI(h.libre() == total); SI(h.libres.cab == h.libres.cola); SI(!h.usados.cab);
        void *p = h.pide(1000, 4); uint8_t *fin = h.recorta(a); SI(fin < de + 1200); SI(h.mayor(4) == 0); SI(p != 0);

        Pila q; q.empieza(de, a);
        for (int i = 0; i < 2000; ++i) {
            uint8_t *c = q.cab, *k = q.cola; const uint32_t n = r(300); const int al = 4 << r(5);
            if (r(8) == 0 && k - c > 2000) {
                SI(q.anota(i + 1)); uint8_t *x = (uint8_t *)q.pide(n, al), *y = (uint8_t *)q.pide(n, -al);
                SI(x && y && x + n <= y); SI(q.vuelve(r(2) ? i + 1 : 0)); SI(q.cab == c && q.cola == k);
            } else {
                uint8_t *x = (uint8_t *)q.pide(n, r(2) ? al : -al);
                if (x) { SI(x >= c && x + n <= k); SI(q.cab <= q.cola); SI((uintptr_t)x % al == 0); }
                else q.vacia(de, a, 3);
            }
        }
        q.vacia(de, a, 3); SI(q.mayor(4) == N);
    }
    printf("%ld comprobaciones, %ld mal\n", all, bad);
    return bad != 0;
}
