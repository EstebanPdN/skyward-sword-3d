#pragma once

namespace port::dibujo {
// ScnMdl rotates its view buffers. Only the instance address stays the same
// when the next step draws that skeleton. Restore the caller on nested draws.
struct Instancia {
    const void* objeto;
    const void* matrices;
    const Instancia* previa;
    static inline const Instancia* actual = nullptr;
    Instancia(const void* o, const void* m) : objeto(o), matrices(m), previa(actual) { actual = this; }
    ~Instancia() { actual = previa; }
    Instancia(const Instancia&) = delete;
    static const void* clave(const void* matriz) {
        return actual && matriz == actual->matrices ? actual->objeto : matriz;
    }
};
}
