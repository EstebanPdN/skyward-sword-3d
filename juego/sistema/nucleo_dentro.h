// What the console's side of the program (nucleo*.cpp) shares between its files.
#ifndef SW_NUCLEO_DENTRO_H
#define SW_NUCLEO_DENTRO_H
#include <3ds.h>
#include <stddef.h>
#include "nucleo.h"
#define CARPETA "sdmc:/3ds/Skyward/"
extern "C" u32 __ctru_heap_size, __ctru_linear_heap, __ctru_linear_heap_size; // malloc's memory, and the GPU's
namespace nucleo {

// ---- Threads: where each one is, for the log ----
struct Hilo {
    Thread t; void (*f)(void *); void *arg; Aviso *volatile aviso; // aviso: what it waits for
    u32 alta, baja;                  // its stack, from its first function down
    volatile u32 sp, lr;             // while it waits in one of our calls: its stack and who called; 0: it runs
    volatile bool acabado; bool ajeno; // ajeno: a thread the game did not make (drawing), known from its first new
};
constexpr unsigned kHilos = 48;
extern Hilo hilos[kHilos]; extern volatile unsigned nHilos;
extern Hilo *volatile principal;     // the one that runs the game's steps
Hilo *esteHilo();                    // null: the program's first thread
void describeHilos();                // to the log
u32 huella();                        // of the program itself: which build this is
void vigilaEste();                   // from here on a fault of this thread goes to the log and ends the program in order
bool esPrimero(); void apuntaAjeno(); void cierraPorEl(void *);
void cierraDisco();
extern volatile bool conGiro; extern float giro[3]; // aiming by turning the console, asked for in the terminal; what it reads: x, y, z in degrees a second
void miraMando(bool paraElJuego);    // after hidScanInput(); false: the terminal has the buttons

// ---- How long each step takes ---- From the first wait after a step was handed over to the next one, without the waits.
struct Paso { u32 numero; float entero, logica, montaje, gpu; u16 dibujos; u16 triangulos4; float sonido; }; // ms; triangles in fours (tools/lee_volcado.py reads it)
constexpr unsigned kPasos = 512; extern Paso historia[kPasos]; extern volatile unsigned nPasos; // the last ones

// ---- Pause: HOME, sleep ----
extern volatile bool pausa; extern LightEvent sigue;

// ---- Log: a ring in memory that a thread of low priority takes to the card, in few and large writes ----
namespace registro {
bool abre(const char *ruta);         // the one before stays as <name>.anterior.txt
void bytes(const char *t, size_t n);
void linea(const char *f, ...) __attribute__((format(printf, 1, 2)));
void vacia(), cierra();
void urgente(const char *t, size_t n); // from a fault: without locks, straight to the card
unsigned ultimo(char *b, unsigned cabe); // the end of the log
}

// ---- The end ----
struct Fin { volatile bool pedido, bien, fallo; char porque[400]; };
extern Fin fin; extern LightEvent despierta; // of the first thread, which watches and closes
void paraDibujo();                   // dibujo.cpp: when the threads of the game have ended
void esperaDibujo();                 // the GPU has read everything given to it
}
#endif
