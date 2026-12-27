/* Between the game's GX calls (sistema/gx.cpp, the game's compiler flags) and the drawing (gpu.cpp, C++20). */
#ifndef SW_COLA_H
#define SW_COLA_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { kOrdenPropia = 0x03, kNiebla = 1, kImagen = 2 }; /* a command of the port's own in the queue: 0x03, which one, its data */
void swColaLee(const unsigned char *de, const unsigned char *a); /* draws a run of commands; big-endian, as on the Wii */
extern bool swHayDibujo;                                         /* what is queued draws something */
void swVacia(void);                                              /* reads what is queued */
void swBp(uint32_t v); void swCp(uint32_t r, uint32_t v); void swXf(uint32_t a, const void *v, uint32_t n); /* registers at once, when nothing is queued */
void swNiebla(uint32_t tipo, const unsigned char *color, const float *f); void swNativa(uint32_t mapa, const void *imagen);
void swNativo(void);                                             /* the game itself calls render:: from here on: what is queued is drawn first, the step is open */
void swOlvida(const void *p, unsigned long n);                   /* this memory is given back: what was made from it goes */
#ifdef __cplusplus
}
#endif
#endif
