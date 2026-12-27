// See nucleo_terminal.h. The look is that of the Wind Waker port's terminal. The text is a table of 40 x 30 letters that is
// made anew four times a second; only the letters that differ from the ones on the screen are drawn. It is done on the
// third core, after everything else there.
#include <algorithm>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nucleo_dentro.h"
#include "nucleo_terminal.h"
#include "nucleo_volcado.h"
#include "dibujo.h"
#include "recorrido.h"
namespace terminal {
using namespace nucleo;
namespace {
constexpr int kFilas = 30, kColumnas = 40, kLista = 6, kEnLista = 19; // the list of places: its first row and how many
enum Color : u8 { Gris, Blanco, Titulo, Tecla, Bien, Mal, Boton, Puesto, Aviso, Par };
constexpr u16 kTinta[][2] = {{0xBDF7, 0}, {0xFFFF, 0}, {0xFFE0, 0}, {0x07FF, 0}, {0x07E0, 0}, {0xF9E7, 0}, {0xFFFF, 0x0010}, {0x0000, 0x2589}, {0x0000, 0x055F}, {0xFFFF, 0x10A2}}; // ink, paper
struct Celda { u8 letra, color; bool operator!=(const Celda &o) const { return letra != o.letra || color != o.color; } };
Celda quiere[kFilas][kColumnas], hay[kFilas][kColumnas];

enum Pagina { Datos, Lugares, Prueba, Registro, Mando, Salir, kPaginas };
struct Zona { int fila, columna, alto, ancho; };
constexpr Zona kPestanas[kPaginas] = {{1, 0, 3, 7}, {1, 7, 3, 7}, {1, 14, 3, 7}, {1, 21, 3, 5}, {1, 26, 3, 7}, {1, 33, 3, 7}}, kFoto{5, 0, 3, 40}, kVolcado{9, 0, 3, 40}, kTodo{13, 0, 3, 40}, kGiro{23, 0, 3, 40};
constexpr const char *kNombres[kPaginas] = {"DATOS", "LUGAR", "PRUEBA", "LOG", "MANDO", "SALIR"};

// A scene of the common list (escenas.txt): the terminal shows its stages, and of the chosen one its rooms, layers and hours.
struct Sitio { char nombre[8]; u8 sala, capa, entrada, noche; bool conSitio; float x, y, z; int giro; };
Sitio *sitios; int nSitios; struct Escenario { u16 primero, cuantos; } escenarios[128]; int nEscenarios;
struct Letrero { const char *codigo, *texto; }; constexpr Letrero kLetreros[] = {
#include "nucleo_lugares.inc"
};

Thread pintor; LightEvent cambia; volatile bool acaba, todo; volatile int pagina; int elegido, variante, arriba, entradaMas, capaMas, atras; u32 juntos, repite; u64 salirHasta, notaHasta; char nota[41];

u64 dentroDe(unsigned s) { return svcGetSystemTick() + u64(s) * SYSCLOCK_ARM11; }
void di(const char *f, ...) __attribute__((format(printf, 1, 2)));
void di(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(nota, sizeof nota, f, a); va_end(a); notaHasta = dentroDe(4); }

// ---- Letters ----
u8 letra(const char *&t) { // UTF-8 to the letters of libctru's console
    const u8 c = u8(*t++); if (c < 0x80) return c;
    if (c == 0xC3) switch (u8(*t++)) { case 0xA1: return 0xA0; case 0xA9: return 0x82; case 0xAD: return 0xA1; case 0xB3: return 0xA2; case 0xBA: return 0xA3; case 0xB1: return 0xA4; case 0x91: return 0xA5; case 0xBC: return 0x81; default: return '?'; }
    while ((u8(*t) & 0xC0) == 0x80) ++t; return '?';
}
void pon(int f, int c, Color color, const char *formato, ...) __attribute__((format(printf, 4, 5)));
void pon(int f, int c, Color color, const char *formato, ...) {
    char b[200]; va_list a; va_start(a, formato); vsnprintf(b, sizeof b, formato, a); va_end(a);
    for (const char *t = b; *t && c < kColumnas && f < kFilas; ++c) quiere[f][c] = {letra(t), color};
}
void boton(const Zona &z, const char *t, Color color) {
    for (int f = z.fila; f < z.fila + z.alto; ++f) for (int c = z.columna; c < z.columna + z.ancho; ++c) quiere[f][c] = {' ', color};
    pon(z.fila + z.alto / 2, z.columna + std::max(0, (z.ancho - int(strlen(t))) / 2), color, "%s", t);
    if (z.ancho < 40) for (int f = z.fila; f < z.fila + z.alto; ++f) quiere[f][z.columna + z.ancho - 1].color = Gris; // a gap between them
}
void limpia() { for (auto &f : quiere) for (Celda &c : f) c = {' ', Gris}; }
void vuelca() {
    u16 *p = reinterpret_cast<u16 *>(gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, nullptr, nullptr)); if (!p) return;
    const u8 *forma = consoleGetDefault()->font.gfx; int de = kColumnas, a = -1;
    for (int f = 0; f < kFilas; ++f) for (int c = 0; c < kColumnas; ++c) {
        if (!todo && !(quiere[f][c] != hay[f][c])) continue;
        const Celda q = hay[f][c] = quiere[f][c]; const u8 *g = forma + q.letra * 8; de = std::min(de, c); a = std::max(a, c);
        for (int x = 0; x < 8; ++x) { u16 *d = p + (c * 8 + x) * 240 + 239 - f * 8; for (int y = 0; y < 8; ++y) *d-- = kTinta[q.color][g[y] >> (7 - x) & 1 ? 0 : 1]; } // the screen's columns go from below up
    }
    todo = false; if (a >= de) GSPGPU_FlushDataCache(p + de * 8 * 240, (a - de + 1) * 8 * 240 * 2);
}

// ---- Pages ----
void pintaDatos() {
    SwMedida m; swMide(&m, 30); SwNumeros r; swNumeros(&r); const SwLugar l = swLugar; const float mas = std::max({m.logica * .5f, m.montaje, m.gpu, m.sonido * .5f}); const struct mallinfo q = mallinfo();
    pon(5, 0, Titulo, " TIEMPO"); pon(5, 20, Gris, "media   peor  (ms)");
    pon(6, 1, Gris, "Logica"); pon(6, 18, m.logica < 30 ? Blanco : Mal, "%7.1f", double(m.logica)); pon(6, 26, Gris, "%6.0f", double(m.logicaPeor));
    pon(7, 1, Gris, "Montaje"); pon(7, 18, m.montaje < 30 ? Blanco : Mal, "%7.1f", double(m.montaje)); pon(7, 26, Gris, "%6.0f", double(m.montajePeor));
    pon(8, 1, Gris, "GPU"); pon(8, 18, m.gpu < 30 ? Blanco : Mal, "%7.1f", double(m.gpu)); pon(8, 26, Gris, "%6.0f", double(m.gpuPeor));
    pon(9, 1, Gris, "Sonido"); pon(9, 18, Blanco, "%7.1f", double(m.sonido)); pon(9, 26, Gris, "%6.0f", double(m.sonidoPeor));
    pon(10, 1, Gris, "Logica %4.1f Hz", double(m.fps));
    pon(10, 18, mas <= 10 ? Bien : mas < 1000.f / 60 ? Titulo : Mal, "Libre a 60: %4.0f %%", double(100 - mas * 6));
    pon(11, 0, Titulo, " ESCENA"); pon(11, 10, Blanco, "%s", l.escenario); pon(11, 17, Gris, "sala %d capa %d entrada %d", l.sala, l.capa, l.entrada);
    if (l.hayLink) { pon(12, 1, Gris, "Link"); pon(12, 7, Blanco, "%.0f %.0f %.0f", double(l.link[0]), double(l.link[1]), double(l.link[2])); pon(12, 28, Gris, "giro %d", l.giro); }
    pon(13, 1, Gris, "Actores %d  dibujos %u  tri %u", l.actores, r.dibujos, r.triangulos);
    pon(14, 1, r.sinSitio ? Mal : Gris, "Sin sitio %u", r.sinSitio); pon(14, 16, swFaltas ? Titulo : Gris, "funciones sin hacer %u", swFaltas);
    pon(16, 0, Titulo, " MEMORIA"); pon(16, 20, Gris, "KB libres de");
    pon(17, 1, Gris, "GPU"); pon(17, 10, linearSpaceFree() < 4 << 20 ? Mal : Blanco, "%7lu", linearSpaceFree() / 1024); pon(17, 20, Gris, "puerto"); pon(17, 31, Blanco, "%7u", unsigned(__ctru_heap_size - q.arena + q.fordblks) / 1024);
    for (int i = 0, k = 0; i < kMontones; ++i) if (const SwMonton &s = swMontones[i]; s.total) { const int f = 18 + k / 2, c = k & 1 ? 20 : 0; ++k; pon(f, c + 1, Gris, "%s", s.nombre); pon(f, c + 10 + (c ? 1 : 0), s.libre < s.total / 32 ? Mal : Blanco, "%7u", s.libre / 1024); }
    pon(25, 1, Tecla, "Tactil: lento apunta / rapido corta");
    pon(27, 1, Tecla, "L+R+SELECT"); pon(27, 12, Gris, "volcado"); pon(27, 21, Tecla, "START+SELECT"); pon(27, 34, Gris, "salir");
}
const Sitio &elSitio() { return sitios[escenarios[elegido].primero + variante]; }
const char *letrero(const char *codigo) { for (const Letrero &l : kLetreros) if (!strcasecmp(l.codigo, codigo)) return l.texto; return ""; }
void pintaLugares() {
    if (!nEscenarios) { pon(8, 1, Gris, "Falta /3ds/Skyward/escenas.txt"); return; }
    for (int n = 0; n < kEnLista && arriba + n < nEscenarios; ++n) {
        const int i = arriba + n; const Escenario &e = escenarios[i]; const Color c = i == elegido ? Puesto : i & 1 ? Par : Gris; const char *cod = sitios[e.primero].nombre;
        pon(kLista - 1 + n, 0, c, " %-7s%-28.28s %3u", cod, letrero(cod), e.cuantos);
    }
    const Sitio &s = elSitio(); pon(25, 0, Titulo, " Sala %u  capa %u  entrada %u  %s", s.sala, u8(s.capa + capaMas), u8(s.entrada + entradaMas), s.noche ? "noche" : "dia"); pon(25, 32, Gris, "%3d/%u", variante + 1, escenarios[elegido].cuantos);
    pon(26, 0, Tecla, " A"); pon(26, 3, Gris, "ir"); pon(26, 7, Tecla, "<>"); pon(26, 10, Gris, "sala, capa y hora"); pon(26, 29, Tecla, "L R"); pon(26, 33, Gris, "pagina");
    pon(27, 0, Tecla, " X"); pon(27, 3, Gris, "otra entrada"); pon(27, 17, Tecla, "Y"); pon(27, 19, Gris, "otra capa"); pon(27, 30, Tecla, "B"); pon(27, 32, Gris, "volver");
}
void pintaPrueba() {
    boton(kFoto, "GUARDAR UNA FOTO", Boton); boton(kVolcado, "GUARDAR UN VOLCADO (L+R+SELECT)", volcado::ocupado() ? Aviso : Boton);
    const SwRecorrido r = swRecorrido(); boton(kTodo, r.cuantas ? "PARAR EL RECORRIDO" : atras ? "TOCA OTRA VEZ: SON HORAS" : "RECORRER TODO EL JUEGO", r.cuantas || atras ? Aviso : Boton);
    if (r.cuantas) { pon(17, 0, Titulo, " Escena %d de %d", r.cual + 1, r.cuantas); pon(18, 1, Blanco, "%s", r.id); pon(19, 1, r.fallos ? Mal : Gris, "%d fallos", r.fallos); }
    else if (!swArranquePrueba()) {
        pon(17, 1, Gris, "Arranque manual. Para un recorrido");
        pon(18, 1, Gris, "usa escenas.txt y confirma arriba.");
    }
    else { pon(17, 1, Gris, "Una lista propia va en prueba.txt"); pon(18, 1, Gris, "(id escenario sala capa entrada noche"); pon(19, 1, Gris, " fotos), y empieza al abrir el juego."); }
    pon(21, 1, Gris, "Todo queda en /3ds/Skyward/: fotos/,"); pon(22, 1, Gris, "resultados.csv y volcados/");
}
void pintaRegistro() {
    static char b[8192]; const unsigned n = registro::ultimo(b, sizeof b - 1); b[n] = 0; const char *fin = b + n; int f = kFilas - 3; // from the last line up
    for (int saltos = atras; f >= 5 && fin > b;) {
        const char *l = fin - 1; while (l > b && l[-1] != '\n') --l;
        int largo = int(fin - l); if (largo && l[largo - 1] == '\n') --largo;
        if (saltos > 0) --saltos; else { const int filas = std::max(1, (largo + kColumnas - 1) / kColumnas); for (int k = filas - 1; k >= 0 && f >= 5; --k, --f) pon(f, 0, !strncmp(l, "FALTA", 5) || !strncmp(l, "FALLO", 5) || !strncmp(l, "PARADO", 6) ? Titulo : Gris, "%.*s", std::clamp(largo - k * kColumnas, 0, kColumnas), l + k * kColumnas); }
        fin = l;
    }
}
void pintaMando() {
    static constexpr const char *const kMapa[][2] = {
#include "nucleo_mapa.inc"
    };
    int f = 5; for (const auto &m : kMapa) { pon(f, 1, Tecla, "%s", m[0]); pon(f, 15, Gris, "%s", m[1]); ++f; }
    boton(kGiro, conGiro ? "APUNTAR MOVIENDO LA CONSOLA: SI" : "APUNTAR MOVIENDO LA CONSOLA: NO", conGiro ? Puesto : Boton);
    if (conGiro) pon(26, 1, Gris, "giro x %.0f  y %.0f  z %.0f grados/s", double(giro[0]), double(giro[1]), double(giro[2]));
}
void pinta() {
    const float fps = swFpsPantalla(); limpia(); const int p = pagina; const u64 ya = svcGetSystemTick(); swMiraTodo = p == Datos;
    pon(0, 0, Tecla, " SKYWARD SWORD"); pon(0, 16, Gris, "%s", swLugar.escenario); pon(0, 24, fps >= 59 ? Bien : fps >= 29 ? Titulo : Mal, "%5.1f FPS", double(fps)); pon(0, 34, Gris, "%6u", swPasos);
    for (int i = 0; i < kPaginas; ++i) boton(kPestanas[i], kNombres[i], i == p ? Puesto : i == Salir && ya < salirHasta ? Aviso : Boton);
    if (p == Datos) pintaDatos(); else if (p == Lugares) pintaLugares(); else if (p == Prueba) pintaPrueba(); else if (p == Registro) pintaRegistro(); else if (p == Mando) pintaMando();
    if (ya < salirHasta) pon(kFilas - 1, 1, Titulo, "Toca SALIR otra vez para salir"); else if (ya < notaHasta) pon(kFilas - 1, 1, Titulo, "%s", nota); else if (p != Datos) pon(kFilas - 1, 1, Tecla, "B: el mando vuelve al juego");
    vuelca();
}

// ---- The list of places ----
void leeLugares() {
    FILE *f = fopen(CARPETA "escenas.txt", "rb"); if (!f) return;
    char l[256]; int cabe = 0;
    while (fgets(l, sizeof l, f)) {
        Sitio s{}; char id[40], nombre[12]; int sala, capa, entrada, noche; if (l[0] == '#' || sscanf(l, "%39s %11s %d %d %d %d", id, nombre, &sala, &capa, &entrada, &noche) != 6) continue;
        strncpy(s.nombre, nombre, sizeof s.nombre - 1); s.sala = u8(sala); s.capa = u8(capa); s.entrada = u8(entrada); s.noche = noche != 0; if (const char *a = strchr(l, '@')) s.conSitio = sscanf(a + 1, "%f,%f,%f,%d", &s.x, &s.y, &s.z, &s.giro) >= 3;
        if (nSitios == cabe) { cabe += 256; Sitio *n = static_cast<Sitio *>(realloc(sitios, cabe * sizeof(Sitio))); if (!n) break; sitios = n; }
        if (!nEscenarios || strcmp(sitios[nSitios - 1].nombre, s.nombre)) { if (nEscenarios == 128) break; escenarios[nEscenarios++] = {u16(nSitios), 0}; }
        ++escenarios[nEscenarios - 1].cuantos; sitios[nSitios++] = s;
    }
    fclose(f);
}
void trabaja(void *) { leeLugares(); while (!acaba) { if (!pausa) pinta(); LightEvent_WaitTimeout(&cambia, 250000000); } }

// ---- Buttons and touches ----
void ve(int p) { pagina = p; atras = 0; }
void viaja() {
    if (!nEscenarios) return;
    const Sitio &s = elSitio(); char l[160]; int n = snprintf(l, sizeof l, "terminal %s %u %u %u %u 1", s.nombre, s.sala, u8(s.capa + capaMas), u8(s.entrada + entradaMas), s.noche); if (s.conSitio) snprintf(l + n, sizeof l - n, " @%.0f,%.0f,%.0f,%d", double(s.x), double(s.y), double(s.z), s.giro);
    if (swVe(l)) di("A %s...", s.nombre), ve(Datos); else di("Ahora no se puede: espera a la escena");
}
void mueve(int cuanto) { if (!nEscenarios) return; elegido = std::clamp(elegido + cuanto, 0, nEscenarios - 1); variante = capaMas = entradaMas = 0; arriba = std::clamp(arriba, std::max(0, elegido - kEnLista + 1), elegido); }
void botones(u32 b) {
    if (b & KEY_B) { ve(Datos); return; }
    if (pagina == Registro) { if (b & KEY_UP) ++atras; if (b & KEY_DOWN) atras = std::max(0, atras - 1); if (b & KEY_L) atras += 20; if (b & KEY_R) atras = std::max(0, atras - 20); }
    if (pagina != Lugares || !nEscenarios) return;
    const int n = escenarios[elegido].cuantos;
    if (b & KEY_UP) mueve(-1); if (b & KEY_DOWN) mueve(1); if (b & KEY_L) mueve(-kEnLista); if (b & KEY_R) mueve(kEnLista);
    if (b & KEY_LEFT) variante = (variante + n - 1) % n, capaMas = entradaMas = 0; if (b & KEY_RIGHT) variante = (variante + 1) % n, capaMas = entradaMas = 0;
    if (b & KEY_X) ++entradaMas; if (b & KEY_Y) ++capaMas; if (b & KEY_A) viaja();
}
bool en(const Zona &z, int f, int c) { return f >= z.fila && f < z.fila + z.alto && c >= z.columna && c < z.columna + z.ancho; }
bool toque(int f, int c) { // true: leave
    for (int i = 0; i < kPaginas; ++i) if (en(kPestanas[i], f, c)) {
        if (i != Salir) { ve(i); return false; }
        if (svcGetSystemTick() < salirHasta) return true; // two touches: a stray one does not end the game
        salirHasta = dentroDe(3); return false;
    }
    if (pagina == Lugares && f >= kLista - 1 && f < kLista - 1 + kEnLista && arriba + f - kLista + 1 < nEscenarios) { const int i = arriba + f - kLista + 1; if (i == elegido) viaja(); else elegido = i, variante = capaMas = entradaMas = 0; }
    if (pagina == Mando && en(kGiro, f, c)) conGiro = !conGiro;
    if (pagina == Prueba) {
        if (en(kFoto, f, c)) swQuiereFoto(), di("Foto en /3ds/Skyward/fotos");
        if (en(kVolcado, f, c)) volcado::pide("terminal");
        if (en(kTodo, f, c)) { if (swRecorrido().cuantas) swRecorre(nullptr), di("Recorrido parado"); else if (!atras) atras = 1; else { atras = 0; di(swRecorre(CARPETA "escenas.txt") ? "Empieza el recorrido" : "Falta escenas.txt"); } }
    }
    return false;
}
} // namespace

void abre() { gfxSetDoubleBuffering(GFX_BOTTOM, false); gfxSwapBuffersGpu(); todo = true; limpia(); vuelca(); LightEvent_Init(&cambia, RESET_ONESHOT); }
void mensaje(const char *titulo, const char *texto) {
    limpia(); pon(2, 1, Mal, "%s", titulo); int f = 4, c = 1;
    for (const char *t = texto; *t && f < kFilas - 1;) { if (*t == '\n') { ++t; ++f; c = 1; continue; } if (c == kColumnas - 1) ++f, c = 1; quiere[f][c++] = {letra(t), Blanco}; }
    todo = true; vuelca();
}
void empieza() { todo = true; pintor = threadCreate(trabaja, nullptr, 0x4000, 0x3B, 2, false); if (!pintor) pintor = threadCreate(trabaja, nullptr, 0x4000, 0x3B, -2, false); }
void cierra() { if (!pintor) return; acaba = true; LightEvent_Signal(&cambia); if (threadJoin(pintor, 2000000000) == 0) threadFree(pintor); pintor = nullptr; }
void repinta() { todo = true; LightEvent_Signal(&cambia); }
bool turno() {
    const u32 h = hidKeysHeld(), d = hidKeysDown(); bool sale = false;
    juntos = (h & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT) ? juntos + 1 : 0; if (juntos > 60) return true;
    if ((h & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && d & KEY_SELECT) volcado::pide("L+R+SELECT");
    if (d & KEY_TOUCH) { touchPosition t; hidTouchRead(&t); sale = toque(t.py / 8, t.px / 8); LightEvent_Signal(&cambia); }
    if (tieneMando()) {
        const u32 cruz = h & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT); repite = cruz ? repite + 1 : 0; // held: it goes on by itself
        if (const u32 b = d | (repite > 20 && repite % 4 == 0 ? cruz : 0); b & ~KEY_TOUCH) botones(b), LightEvent_Signal(&cambia);
    }
    return sale;
}
bool tieneMando() { return pagina != Datos; }
}
