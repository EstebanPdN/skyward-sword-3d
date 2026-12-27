/* What the renderer did in its last picture (dibujo.cpp). */
#ifndef SW_DIBUJO_H
#define SW_DIBUJO_H
typedef struct { float montaje, gpu; unsigned dibujos, triangulos, fuera, sinSitio, imagenes; } SwNumeros;
extern "C" void swNumeros(SwNumeros *);
extern "C" float swFpsPantalla();
extern "C" bool swCapta(unsigned char *);
#endif
