// clang++ -std=c++17 gesto.cpp -o ...  (sin SDK ni datos de juego)
#include "../sistema/gesto.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace nucleo;
int main() {
    Trazo t;
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) {
        if (!dx && !dy) continue;
        for (unsigned dt : {8u, 16u, 33u}) {
            assert(!t.lee(true, true, 160, 136, 0).hay());
            assert(t.apunta());
            const auto c = t.lee(true, true, 160+40*dx, 136-40*dy, dt);
            assert(c.x == dx*40 && c.y == dy*40);
            assert(!t.lee(true, true, 160+80*dx, 136-80*dy, dt*2).hay());
            t.lee(false, false, 0, 0, dt*3);
            assert(!t.apunta());
        }
    }
    // Movimiento lento, aceleracion al final y liberacion.
    for (int i=0;i<50;i++) assert(!t.lee(true, true, 10+4*i, 100, i*16).hay());
    assert(t.lee(true, true, 274, 100, 800).x > 0);
    t.lee(false, false, 0, 0, 830);
    // Los gestos de la barra de la terminal nunca llegan al juego.
    t.lee(true, false, 190, 15, 840);
    assert(!t.lee(true, true, 130, 120, 855).hay() && !t.apunta());
    t.lee(false, false, 0, 0, 870);
    // Nueva pulsacion lejana y pausas largas no son un golpe.
    assert(!t.lee(true, true, 45, 65, 880).hay());
    assert(!t.lee(true, true, 58, 68, 890).hay());
    assert(!t.lee(true, true, 236, 64, 1100).hay());
    t.lee(false, false, 0, 0, 1110);
    t.lee(true, true, 80, 60, ~0u-12);
    assert(t.lee(true, true, 120, 60, 13).x == 40);
    puts("Gestos OK");
}
