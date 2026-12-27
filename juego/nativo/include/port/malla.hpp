#pragma once
// Suelos cuyos vértices mueve el propio juego (dBgWSv: la arena, 8192 triángulos). La Wii rehacía cada paso los planos, la
// clasificación y las cajas de todos aunque nada se moviera; aquí solo los de los vértices que han cambiado, y sale lo mismo.
#include "common.h"
class cBgW;
struct cBgD_Vtx_t;
namespace nw4r { namespace math { struct VEC3; } }
namespace port::malla {
extern const u8 *sBloques; // mientras se rehace solo una parte: qué bloques tienen algo que rehacer
inline bool quieto(int bloque) { return sBloques != nullptr && !sBloques[bloque]; }
bool iguales(const nw4r::math::VEC3 *a, const nw4r::math::VEC3 *b, int n);
void mueve(cBgW &w);           // en cBgW::Move, en lugar de rehacerlo todo
void olvida(const cBgW *w);    // la malla se va, o va a ser otra
} // namespace port::malla
