// The few things os.cpp needs from the console. Kept apart because the game's headers and libctru's use the same type names.
#ifndef SW_NUCLEO_H
#define SW_NUCLEO_H
#include "gesto.h"
namespace nucleo {
struct Aviso { int x[2]; };   // one wake-up, remembered until someone waits for it
struct Cerrojo { int x; };
typedef void *Id;
const unsigned long long kPulsos = 268111856ull;
void prepara(Aviso &), avisa(Aviso &), espera(Aviso &), esperaNs(Aviso &, long long ns);
void coge(Cerrojo &), suelta(Cerrojo &);
Id lanza(void (*f)(void *), void *arg, unsigned pila, int prioWii, int nucleo); // -2: the main core
void prioridad(Id, int prioWii);
void cede(), sal(), duermeNs(long long ns);
unsigned long long pulsos();

// ---- The end ---- A thread cannot be ended from outside: each one of the game ends the next time it asks the system for
// something (os.cpp). Only then are the screen, the sound, the card and the sockets given back (nucleo_main.cpp).
extern volatile bool cerrando;
bool delJuego();                                  // this thread is one of the game's
void soy(void *funcion, bool elPrincipal);        // what this thread runs, for the log; elPrincipal: the game's steps
void falla(const char *f, ...) __attribute__((noreturn, format(printf, 1, 2)));  // it cannot go on: says why and ends in order
void pideFin(bool bien, const char *f, ...) __attribute__((format(printf, 2, 3))); // the same, asked for; returns at once

bool abreDisco(const char *ruta, int cual), leeDisco(unsigned long long desde, void *dst, unsigned n, int cual); // two containers, 0 and 1
void vblank(), apaga(bool);
bool abreSonido(); void suena(const short *lr, int n); // pairs, left and right, at 32000 a second
enum { kA = 1, kB = 2, kSelect = 4, kStart = 8, kDerecha = 0x10, kIzquierda = 0x20, kArriba = 0x40, kAbajo = 0x80, kR = 0x100, kL = 0x200, kX = 0x400, kY = 0x800, kZL = 0x4000, kZR = 0x8000 };
struct Mando { unsigned botones; float x, y, cx, cy; bool toca; float tx, ty, lado, alto; Corte corte; }; // sticks and touch from -1 to 1; how far the console was turned to the right and up since the last time, in radians
void leeMando(Mando &);
}
#ifdef __cplusplus
extern "C"
#endif
void swNucleo(struct OSThread *t, int n); // before its first OSResumeThread
#endif
