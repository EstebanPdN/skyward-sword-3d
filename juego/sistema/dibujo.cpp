// The renderer's numbers and its end, for the console's side of the program, which is built without its headers.
#include "render/render.hpp"
#include "dibujo.h"
// Called only by the terminal. Count actual presents, not simulation steps.
extern "C" float swFpsPantalla() {
    static std::uint64_t tick;
    static unsigned shown;
    static float fps;
    if (!render::refreshes()) return 0;
    const auto t = render::numbers();
    if (!tick || t.refreshTick < tick || t.refreshTick - tick > 134055928ULL) {
        fps = tick && t.refreshTick > tick ? float(268111856.0 * (t.pictures - shown) / double(t.refreshTick - tick)) : 0;
        tick = t.refreshTick;
        shown = t.pictures;
    }
    return fps;
}
namespace nucleo { void esperaDibujo() { render::finish(); } void paraDibujo() { render::stop(); } }
extern "C" void swNumeros(SwNumeros *n) {
    const render::Numbers r = render::numbers();
    n->montaje = r.buildMs; n->gpu = r.gpuMs; n->dibujos = r.draws; n->triangulos = r.triangles; n->fuera = r.culledTriangles; n->sinSitio = r.lost; n->imagenes = r.pictures;
}
extern "C" void swListas(void (*f)(unsigned, unsigned, const std::uint32_t *, std::size_t), unsigned imagenes) { render::keepLists(f, imagenes); }
extern "C" bool swCapta(unsigned char *p) { return render::capture(p); } // 400 x 240 x 3, blue green red, from the lowest row
