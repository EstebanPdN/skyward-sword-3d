// One file with everything that is known of a moment: L+R+SELECT, the terminal, or a program that has to stop. On the Mac
// tools/lee_volcado.py reads it.
#ifndef SW_NUCLEO_VOLCADO_H
#define SW_NUCLEO_VOLCADO_H
namespace volcado {
void pide(const char *motivo, bool soloListas = false); // soloListas: just what the GPU was told, 100 to 300 KB. At the next steps of the game, on its own thread: nothing moves meanwhile
bool ocupado();
bool haz(const char *motivo);        // now, on this thread: the game has ended or does not move any more
}
extern "C" void swVolcadoPaso(void); // every step of the game asks (recorrido.cpp)
#endif
