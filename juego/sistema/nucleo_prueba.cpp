// Tests without hands: teclas.txt presses buttons, escena.txt starts a new game in a chosen place.
#include <stdio.h>
#include <string.h>
#include "nucleo_dentro.h"
#include "recorrido.h"
extern "C" {
volatile unsigned swPasos; // steps handed over to the renderer
struct Tecla { int t, boton, dura, x, y; bool toca; }; static Tecla teclas[64]; static int nTeclas = -1;
static bool ahora(const Tecla &k) { return int(swPasos) >= k.t && int(swPasos) < k.t + k.dura; }
u32 swTeclas() { // a line for each: step, bits, steps held, and perhaps where the screen is touched (-100 to 100)
    if (!swArranquePrueba()) return 0;
    if (nTeclas < 0) {
        nTeclas = 0; char l[96];
        if (FILE *f = fopen(CARPETA "teclas.txt", "r")) { while (nTeclas < 64 && fgets(l, sizeof l, f)) { Tecla &k = teclas[nTeclas]; const int n = sscanf(l, "%d %x %d %d %d", &k.t, (unsigned *)&k.boton, &k.dura, &k.x, &k.y); if (n >= 3) k.toca = n == 5, ++nTeclas; } fclose(f); }
    }
    u32 b = 0; for (int i = 0; i < nTeclas; ++i) if (ahora(teclas[i])) b |= teclas[i].boton;
    return b;
}
bool swHayPrueba() { swTeclas(); return nTeclas > 0 || swRecorrido().cuantas > 0; } // nobody holds the console
bool swToque(float *x, float *y) { for (int i = 0; i < nTeclas; ++i) if (teclas[i].toca && ahora(teclas[i])) { *x = teclas[i].x / 100.0f; *y = teclas[i].y / 100.0f; return true; } return false; }

static char escena[16]; static int esPaso = -1, esSala, esCapa, esEntrada; // escena.txt: "step stage room layer entrance"
bool swEmpieza() {
    if (!swArranquePrueba()) { esPaso = 0; return false; }
    if (esPaso < 0) { esPaso = 0; if (FILE *f = fopen(CARPETA "escena.txt", "r")) { if (fscanf(f, "%d %15s %d %d %d", &esPaso, escena, &esSala, &esCapa, &esEntrada) != 5) esPaso = 0, escena[0] = 0; fclose(f); } }
    if (!esPaso || int(swPasos) < esPaso) return false;
    esPaso = 0; return true;
}
const char *swEscena(const char *de, int que) { static char n[4]; if (esPaso < 0) swEmpieza(); return escena[0] ? que == 0 ? escena : (n[0] = char(que == 1 ? esSala : que == 2 ? esCapa : esEntrada), n) : que == 0 ? de : (n[0] = 0, n); }
void swAspecto(const u32 *r, unsigned n) { // a look nobody prepared: its registers, for aspectos.py
    if (FILE *f = fopen(CARPETA "aspectos_nuevos.txt", "a")) { for (unsigned i = 0; i < n; ++i) fprintf(f, "%x%c", unsigned(r[i]), i + 1 < n ? ' ' : '\n'); fclose(f); }
}
}
