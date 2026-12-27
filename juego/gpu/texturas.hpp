// The game's images as the PICA200 reads them, made when they are first drawn with and kept until their memory goes.
#pragma once
#include "render/native_format.h"
#include <cstdint>
namespace sw {
struct Textura { const void* datos; std::uint32_t tam; std::uint8_t formato, tlutFormato, niveles; const void* tlut; std::uint16_t colores; }; // tam: width - 1 | height - 1 << 10
const native::Image* textura(const Textura&); // Its header without wrap and filter; null: no room, or a format nobody knows
// An image the processor makes again and again (include/luces_cpu.inc). Here only its version is noted: its texels are asked
// for with swPuntos(cual) when something is drawn with it.
void esfera(const void* datos, unsigned lado, const void* cual, unsigned version);
void olvidaTexturas(std::uintptr_t de, std::uintptr_t a);
void pasoTexturas(unsigned paso);             // A new step begins
void* lineal(std::size_t);                    // Linear memory, making room when there is none
void sueltaLuego(void*);                      // Freed when no step being drawn can use it
bool sueltaMallas(unsigned paso);              // gpu.cpp: frees the meshes that have not been drawn for some steps
unsigned bytesTexturas();
}
