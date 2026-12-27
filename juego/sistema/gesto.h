#ifndef SW_GESTO_H
#define SW_GESTO_H
namespace nucleo {
// Pixel del panel fisico, Y positiva hacia arriba. Muestras de HID, independientes
// de los pasos del juego. Un toque largo puede acabar en un corte.
struct Corte {
    int x, y;
    bool hay() const { return x || y; }
};
class Trazo {
    struct Punto { int x, y; unsigned ms; };
    Punto puntos[8]{};
    unsigned fin = 0, n = 0;
    bool usado = false, fuera = false;
public:
    Corte lee(bool pulsado, bool zonaJuego, int x, int y, unsigned ms) {
        if (!pulsado) { fin = n = 0; usado = fuera = false; return {}; }
        // No prolongar un arrastre de la barra de la terminal dentro del juego.
        if (!zonaJuego) fuera = true;
        if (fuera || usado) return {};
        for (unsigned i = 0; i < n; ++i) {
            const Punto &p = puntos[(fin - n + i) & 7];
            unsigned dt = ms - p.ms;
            if (!dt || dt > 96) continue;
            int dx = x - p.x, dy = p.y - y;
            int d2 = dx * dx + dy * dy;
            // Minimo 32 px y 625 px/s. El primer contacto nunca golpea.
            if (d2 >= 32 * 32 && unsigned(d2) * 64 >= dt * dt * 25) {
                usado = true;
                return {dx, dy};
            }
        }
        puntos[fin++ & 7] = {x, y, ms};
        if (n < 8) ++n;
        return {};
    }
    bool apunta() const { return n && !fuera; }
};
}
#endif
