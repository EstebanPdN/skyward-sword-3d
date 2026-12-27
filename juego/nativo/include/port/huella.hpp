// What each actor asks for, counted by the test tour (sistema/recorrido.cpp) when there is a huella.txt on the card. The same is counted
// in the original on the Mac (referencia/recorrido.cpp), and referencia/huella.py tells where they differ. If huella.txt has the number of a profile, tiradas.txt
// tells the step and the caller of each number by chance that it asks for (original.py -a).
#pragma once
extern "C" { extern bool swHuellaSi; extern unsigned swHuellaDe; void swHuella(int tipo, unsigned cual); } // swHuellaDe: the profile that is running
namespace port {
enum { AZAR, EFECTO, SONIDO, ESTADO };
inline void huella(int tipo, unsigned cual) { if (__builtin_expect(swHuellaSi, 0)) swHuella(tipo, cual); }
#define SW_AZAR() port::huella(port::AZAR, unsigned(__builtin_return_address(0))) // who has asked for a number by chance
inline unsigned resumen(const char *c) { unsigned h = 0x811C9DC5; while (c && *c) h = (h ^ (unsigned char)*c++) * 0x01000193; return h; }
}
