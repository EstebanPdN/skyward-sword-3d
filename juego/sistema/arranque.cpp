// From the console's main() to the game's own, and what happens when the game stops: a function that is not decompiled
// yet, a failed check, or the game itself asking to leave.
#include "common.h"
#include "rvl/OS.h"
#include "nucleo.h"
#include <stdarg.h>
#include <stdio.h>

extern "C" {
void sw_main(int argc, char **argv);
void swIniciaSistema(void);
void swPreparaMemoria(u32 mem1, u32 mem2);
BOOL swAbreDisco(const char *ruta, const char *encima);

unsigned swFaltas; // functions called that nobody has decompiled yet
static const char *faltas[256];
int sw_falta(const char *nombre) { // says it once for each function
    for (unsigned i = 0; i < swFaltas; i++) if (faltas[i] == nombre) return 0;
    if (swFaltas < 256) faltas[swFaltas++] = nombre;
    OSReport("FALTA %s\n", nombre);
    return 0;
}
const char *swFalta(unsigned i) { return i < swFaltas ? faltas[i] : nullptr; }
int sw_falta_virtual(void) { return sw_falta("una funcion virtual"); }

void swArranca(void *) { // the game's first thread
    swIniciaSistema();
    if (!swAbreDisco("sdmc:/3ds/Skyward/data.skyward", "sdmc:/3ds/Skyward/cambios.skyward")) nucleo::falla("Falta sdmc:/3ds/Skyward/data.skyward\nSe hace en el Mac a partir de tu disco.");
    swPreparaMemoria(0x12C0000, 0x4100000);
    static char *argv[] = {(char *)"skyward", nullptr};
    sw_main(1, argv);
}

// What the Wii's menu did: here, back to the console's.
void OSReturnToMenu(void) { nucleo::pideFin(true, "el juego vuelve al menu"); OSSuspendThread(OSGetCurrentThread()); }
void OSShutdownSystem(void) { OSReturnToMenu(); }
void OSRebootSystem(void) { OSReturnToMenu(); }
void OSRestart(u32) { OSReturnToMenu(); }
}

// The game's failed checks end in a loop without end; here in the log and in order. They stand before the game's own
// objects when it is linked, and so win over them.
namespace sAssert { void assert() { nucleo::falla("el juego ha encontrado algo imposible (sAssert)"); } }
namespace EGG { namespace Assert {
void system_halt(const char *archivo, u32 linea, const char *f, va_list a) { char b[256]; vsnprintf(b, sizeof b, f, a); nucleo::falla("%s:%u: %s", archivo, unsigned(linea), b); }
} }
