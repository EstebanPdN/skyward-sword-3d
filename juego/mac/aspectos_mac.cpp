// Prepares the looks on the Mac: aspectos_mac out.bin registers.txt... (one look a line, as the trace build notes them).
#include "../gpu/material.hpp"
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>
#include <vector>
using namespace aspectos;
int main(int argc, char** argv) {
    std::map<uint64_t, Registros> todos;
    for (int i = 2; i < argc; ++i) if (FILE* f = fopen(argv[i], "r")) {
        Registros r; unsigned k = 0; while (fscanf(f, "%x", reinterpret_cast<uint32_t*>(&r) + k) == 1) if (++k == kPalabras) k = 0, todos[clave(r)] = r;
        fclose(f);
    }
    std::vector<std::pair<uint64_t, Registros>> v(todos.begin(), todos.end()); std::vector<Entrada> sale(v.size()); std::vector<std::string> que(v.size());
    std::mutex m; std::size_t va = 0; std::vector<std::thread> h;
    for (unsigned t = 0; t < 6; ++t) h.emplace_back([&] { for (;;) { std::size_t i; { std::lock_guard g(m); if (va == v.size()) return; i = va++; } sale[i] = Entrada{}; sale[i].clave = v[i].first; sale[i].a = compila(v[i].second, que[i]); } });
    for (auto& t : h) t.join();
    unsigned mal = 0;
    for (std::size_t i = 0; i < v.size(); ++i) if (!que[i].empty()) {
        const Registros& r = v[i].second; ++mal; printf("%016llx: %u etapas, %u hechas, niebla %u: %s\n", static_cast<unsigned long long>(v[i].first), etapas(r), sale[i].a.look.stageCount, r.niebla, que[i].c_str());
        for (unsigned k = 0; k < etapas(r); ++k) printf("    orden %03x color %06x alfa %06x konst %03x\n", r.orden[k / 2] >> (k & 1 ? 12 : 0) & 0x3FF, r.etapa[2 * k], r.etapa[2 * k + 1], r.konst[k / 2] >> (k & 1 ? 14 : 4) & 0x3FF);
    }
    const uint32_t c[4]{kMagia, sizeof(Entrada), uint32_t(sale.size()), 0}; FILE* f = fopen(argv[1], "wb"); if (!f) return 1;
    fwrite(c, 4, 4, f); fwrite(sale.data(), sizeof(Entrada), sale.size(), f); fclose(f);
    printf("%zu aspectos, %u con avisos, %zu bytes por aspecto\n", sale.size(), mal, sizeof(Entrada));
}
