#include <algorithm>
#include "render/cadence.hpp"
// From one place of the game to another without starting again, for the terminal and for the test tour (prueba.txt), and
// what the game tells of itself. The tour follows the rules of the original's on the Mac (referencia/recorrido.cpp), so
// that their pictures can be laid side by side: step 0 is the first dStage_c::execute of a scene, picture N is the one
// drawn after step N, and chance, the sky and the remote begin alike. Its calls in the game are patches of gekko.py. The
// lists' format is told in referencia/escenas.txt; here, besides, an id that begins with + is reached within the same game
// +b116 puts a thing in the bag and 60v, among the pictures, leaves a dump too; ~70 tells who asks for each number by chance from step 70 on (tiradas.txt). With rapido.txt on the card its steps do
// not wait for the screen and only the pictures and the few before each are drawn: to look for faults, not to measure.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define private public
#define protected public
#include "common.h"
#include "c/c_counter.h"
#include "c/c_math.h"
#include "d/a/d_a_player.h"
#include "d/d_heap.h"
#include "d/d_pouch.h"
#include "d/d_sc_game.h"
#include "d/d_sc_title.h"
#include "d/d_scene.h"
#include "d/d_stage.h"
#include "d/d_zev.h"
#include "d/d_camera.h"
#include "d/flag/itemflag_manager.h"
#include "d/flag/sceneflag_manager.h"
#include "d/flag/storyflag_manager.h"
#include "d/snd/d_snd_rng_mgr.h"
#include "f/f_base.h"
#include "f/f_manager.h"
#include "f/f_profile_name.h"
#include "m/m_dvd.h"
#include "m/m_heap.h"
#include "toBeSorted/actor_info.h"
#include "toBeSorted/d_particle.h"
#include "toBeSorted/file_manager.h"
#include "JSystem/JParticle/JPAEmitter.h"
#include "JSystem/JParticle/JPAEmitterManager.h"
#include "rvl/GX.h"
#include "rvl/OS.h"
#undef private
#undef protected
#include "render/render.hpp"
#include "dibujo.h"
#include "recorrido.h"
#include "port/huella.hpp"
#define CARPETA "sdmc:/3ds/Skyward/"
extern u16 RootActorID; extern bool gameStateIsActive; // d_scene.cpp
extern "C" { extern u32 TITLE_SCREEN_CHANGE; void swCieloDeCero() __attribute__((weak)), swMandoRecto(), swQuienDibuja(bool di); } // d_sc_title.cpp, d_t_vr_box.cpp, mando.cpp, gx.cpp

extern const char swListaFija[] __attribute__((weak));
extern const char swListaDentro[] __attribute__((weak)); // the tour that a test program carries (cia.sh --prueba)
extern "C" { u32 swAzar(); void swVolcadoPaso(), swPideVolcado(bool soloListas); unsigned swFrecuencia; SwLugar swLugar; SwMonton swMontones[kMontones]; volatile bool swMiraTodo, swRapido, swSinDibujo; }
namespace {
enum { kSemilla = 100, kTope = 1800, kSale = 600, kQuieta = 1200, kFotos = 60, kTeclas = 40, kEscenas = 4096 }; // pictures: without a first step before giving up; before the one before has gone; without another step (Link is dead)
struct Tecla { int paso, dura; u32 bits; int x, y, vuelco; }; // x, y: where the screen is touched (-100 to 100); 999: nowhere; vuelco: degrees the remote is rolled
struct Bandera { char que; int cual, valor; };                 // que: h of the story, o an item, b something for the bag (its item, 112, goes first), e of the scene
struct Escena { char id[32], nombre[12]; u64 volcados, listas, entre, costes; int hz, vram, sala, capa, entrada, noche, nFotos, nTeclas, nBanderas, fotos[kFotos]; Tecla teclas[kTeclas]; Bandera banderas[12]; bool conSitio; f32 x, y, z; int giro, tiradas; };
Escena escena, otra;                          // where it is, where the terminal wants to go
volatile bool pedida, fotoSuelta; const char *volatile listaPedida; // asked for by the terminal
bool pendiente, nueva, viajando;              // the scene before is still leaving; the new one is about to be made; it leaves by the game's own way
bool enLista;                                 // the scene is the tour's: its photos, its buttons, its random numbers
int paso = -1, foto, espera, saliendo, porHacer = -1; // foto: the next one; porHacer: the step whose picture was drawn and is not on the screen yet
char momentos[4000]; int nMomentos;           // what went on in each picture of this scene, for the results
char *lista; int nLineas, *lineas, cual = -1, fallos; bool leida, tictac = true; u32 faltasAntes, mideDesde, marca; u64 cuando; f32 carga, primero; int quieto, visto; // tictac: this step counts for the limits, thirty in a second however fast it goes; primero: the longest of the first two steps, which still load

bool lee(const char *l, Escena &e) { // id stage room layer entrance night pictures [step:buttons:steps[:x:y[:roll]] ...] [@x,y,z,turn] [+hN[=v] | +oN[=v] | +eN[=v] ...]
    char b[1200]; strncpy(b, l, sizeof b - 1); b[sizeof b - 1] = 0; if (char *c = strchr(b, '#')) *c = 0;
    char *resto, *p[7]; int n = 0; memset(&e, 0, sizeof e); e.tiradas = -1; e.vram = 3;
    for (char *t = strtok_r(b, " \t\r", &resto); t; t = strtok_r(0, " \t\r", &resto)) { p[n++] = t; if (n == 7) break; }
    if (n < 7) return false;
    strncpy(e.id, p[0], sizeof e.id - 1); strncpy(e.nombre, p[1], sizeof e.nombre - 1); e.sala = atoi(p[2]); e.capa = atoi(p[3]); e.entrada = atoi(p[4]); e.noche = atoi(p[5]);
    char *r; for (char *t = strtok_r(p[6], ",", &r); t && e.nFotos < kFotos; t = strtok_r(0, ",", &r)) { if (strchr(t, 'p')) e.costes |= 1ull << e.nFotos; if (strchr(t, 'v')) e.volcados |= 1ull << e.nFotos; if (strchr(t, 'i')) e.entre |= 1ull << e.nFotos; if (strchr(t, 'o')) e.listas |= 1ull << e.nFotos; e.fotos[e.nFotos++] = atoi(t); }
    while (char *t = strtok_r(0, " \t\r", &resto)) {
        if (!strcmp(t, "hz=30") || !strcmp(t, "hz=60")) { e.hz = atoi(t + 3); continue; }
        if (!strncmp(t, "vram=", 5)) { e.vram = atoi(t + 5) & 3; continue; }
        if (*t == '@') { e.conSitio = sscanf(t + 1, "%f,%f,%f,%d", &e.x, &e.y, &e.z, &e.giro) >= 3; continue; }
        if (*t == '~') { e.tiradas = atoi(t + 1); continue; }
        if (*t == '+') { if (e.nBanderas == 12) continue; Bandera &v = e.banderas[e.nBanderas]; v.que = t[1]; v.valor = 1; if (sscanf(t + 2, "%d=%d", &v.cual, &v.valor) >= 1) ++e.nBanderas; continue; }
        if (e.nTeclas == kTeclas) continue;
        Tecla &k = e.teclas[e.nTeclas]; unsigned v = 0; const int m = sscanf(t, "%d:%x:%d:%d:%d:%d", &k.paso, &v, &k.dura, &k.x, &k.y, &k.vuelco);
        k.bits = v; if (m < 5) k.x = 999; if (m < 6) k.vuelco = 0; if (m >= 3) ++e.nTeclas;
    }
    return e.nFotos > 0;
}

// Count only consecutive LCD refreshes between snapshots. Waiting for
// the camera and writing PNGs must not enter the display rate.
render::Cadence inicial;
unsigned pasoInicial, imagenes, repeticiones, medias, caras, pasosLCD;
unsigned long long ticksLCD, montajeUs, gpuUs, esperaDibujo;
bool midiendo;
void intervalo() {
    if (!midiendo) return;
    const auto v = render::cadence();
    if (v.tick > inicial.tick && swPasos > pasoInicial) {
        ticksLCD += v.tick - inicial.tick;
        esperaDibujo += v.waitTicks - inicial.waitTicks;
        pasosLCD += swPasos - pasoInicial;
        imagenes += v.shown - inicial.shown;
        repeticiones += v.repeats - inicial.repeats;
        medias += v.intermediate - inicial.intermediate;
        caras += v.over10ms - inicial.over10ms;
        montajeUs += v.buildUs - inicial.buildUs;
        gpuUs += v.gpuUs - inicial.gpuUs;
    }
    midiendo = false;
}
// ---- Results ----
void apuntaVa(int estado) { if (FILE *f = fopen(CARPETA "prueba_va.txt", "wb")) { fprintf(f, "%d %d %d %x\n", cual, fallos, estado, unsigned(marca)); fclose(f); } } // 0: left on purpose, 1: inside, 2: it failed
void resultado(const char *nota) { // a line for each scene, on the card at once: the next one may be the last
    char b[128]; snprintf(b, sizeof b, "%sresultados.csv", swSalida(false)); struct stat st; const bool ya = stat(b, &st) == 0;
    FILE *f = fopen(b, "ab"); if (!f) return;
    if (!ya) fputs("id;escenario;sala;capa;entrada;noche;pasos;carga_s;primer_ms;fps;logica;logica_peor;montaje;montaje_peor;gpu;gpu_peor;libre_pct;dibujos;triangulos;sin_sitio;lineal_kb;monton_justo;monton_kb;actores;sin_hacer;momentos;nota\n", f);
    SwMedida m; swMide(&m, swMide(0, 0) - mideDesde); SwNumeros r; swNumeros(&r); const f32 mas = std::max({m.logica, m.montaje, m.gpu, m.sonido});
    int j = 0; for (int i = 1; i < kMontones; ++i) if (swMontones[i].total && (!swMontones[j].total || swMontones[i].libre < swMontones[j].libre)) j = i;
    fprintf(f, "%s;%s;%d;%d;%d;%d;%d;%.1f;%.0f;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%.0f;%u;%u;%u;%u;%s;%u;%d;", escena.id, escena.nombre, escena.sala, escena.capa, escena.entrada, escena.noche, paso, double(carga), double(primero), double(m.fps), double(m.logica), double(m.logicaPeor), double(m.montaje), double(m.montajePeor), double(m.gpu), double(m.gpuPeor), double(100 - mas * 3), r.dibujos, r.triangulos, r.sinSitio, swLinealLibre() / 1024, swMontones[j].nombre ? swMontones[j].nombre : "", swMontones[j].libre / 1024, swLugar.actores);
    for (u32 i = faltasAntes; i < swFaltas; ++i) if (const char *n = swFalta(i)) fprintf(f, "%s%s", i > faltasAntes ? " " : "", n);
    fprintf(f, ";%s;%s\n", nMomentos ? momentos : "", nota); fclose(f);
    if (!*nota && !swRapido && m.pasos) {
        if (ticksLCD && imagenes) {
            const double hz = 268111856.0 / ticksLCD;
            const double gpu = gpuUs / (1000.0 * imagenes), cpu = montajeUs / (1000.0 * imagenes);
            const double porImagen = std::max({gpu, cpu, double(m.logica) / 2.0, double(m.sonido) / 2.0});
            OSReport("lcd %s modo=%d pasos=%u logica_hz=%.3f nuevos=%u fps=%.3f repetidos=%u intermedios=%u gpu_ms=%.3f montaje_ms=%.3f sobre10=%u margen60=%.2f espera_ms=%.3f\n",
                     escena.id, escena.hz, pasosLCD, pasosLCD * hz, imagenes, imagenes * hz, repeticiones, medias, gpu, cpu, caras, 100.0 - 6.0 * porImagen, esperaDibujo / (268111.856 * pasosLCD));
        }
        const SwMargen w = swMargen(m.pasos);
        const auto aspecto = render::projectionCheck();
        OSReport("proyeccion %s vistas=%u diferencia_pct=%.6f\n", escena.id, aspecto.views,
                 double(aspecto.worstRelativeError) * 100.0);
        const render::Numbers v = render::numbers();
        OSReport("margen %s: muestras %u, FPS %.3f, libre %.2f, coste_p95 %.2f, intervalo_p95 %.2f, sobre20 %u, VRAM_KB %u %u, desalineadas %u, perdidas %u\n",
                 escena.id, m.pasos, double(m.fps), double(100 - mas * 3), double(w.p95), double(w.intervalo95), w.fuera,
                 v.imageBytes / 1024, v.meshBytes / 1024, v.crooked, v.lost);
    }
    OSReport("resultado %s: %.1f FPS, %.0f%% libre; logica %.1f (peor %.1f), montaje %.1f (%.1f), GPU %.1f (%.1f), sonido %.1f (%.1f) ms; %u triangulos, %u dibujos, lineal libre %u KB; carga %.1f s%s%s\n", escena.id, double(m.fps), double(100 - mas * 3), double(m.logica), double(m.logicaPeor), double(m.montaje), double(m.montajePeor), double(m.gpu), double(m.gpuPeor), double(m.sonido), double(m.sonidoPeor), r.triangulos, r.dibujos, swLinealLibre() / 1024, double(carga), *nota ? "; " : "", nota);
}

void huellaEscribe(int cual1);
// What goes on in a picture: the event, the cuts it waits for (who:cut(what is left to do), with > when another's cut has
// to end first), Link's action, what is in the hand, room and place, and where the camera is and looks. It tells a scene that has stopped from
// one that plays, and which cut does not end.
void momento(int cual1) {
    char b[600]; const int cabe = sizeof b; int n = 0;
    auto pon = [&](const char *f, auto... x) { if (n < cabe) n += snprintf(b + n, cabe - n, f, x...); if (n >= cabe) n = cabe - 1; };
    pon("%d: ", cual1);
    if (EventManager::isInEvent()) {
        const EVNT *v = EventManager::getCurrentExecutedEVNT(); dZevEvent_c &z = dZevEvent_c::sInstance;
        pon("evento %.32s", EventManager::getCurrentEventName()); if (v) pon(" (%.32s)", v->name); pon(" estado %d", EventManager::sInstance->mState);
        if (z.mIsStart) pon(" cuadro %d", z.mCurrentFrame);
        for (int i = 0; z.mIsStart && i < int(ARRAY_LENGTH(z.mActors)); ++i) {
            dZevActor_c &a = z.mActors[i]; const ZevCut *c = z.isOutstandingActor(1u << i) ? a.getCut(a.mCurrentCutIdx) : 0; if (!c) continue;
            pon(" %.32s:%.16s(", a.getName(), c->name); bool otro = false;
            for (int j = 0; j < c->advanceConditionNum; ++j) if (!(a.mAdvanceSignal >> j & 1)) { const u32 o = a.getCommand(j); pon(otro ? " %c%c%c%c" : "%c%c%c%c", char(o >> 24), char(o >> 16), char(o >> 8), char(o)); otro = true; }
            pon(otro ? ")" : ">)");
        }
    } else pon("sin evento");
    dAcPy_c *const link = dAcPy_c::GetLinkM(); // up to the camera, compara.py reads it as it is
    if (link) pon(", Link %d en sala %d, %.0f %.0f %.0f giro %d", int(link->mCurrentAction), int(link->mRoomID), double(link->mPosition.x), double(link->mPosition.y), double(link->mPosition.z), int(s16(link->mRotation.y))); else pon(", sin Link");
    if (dCamera_c *c = dScGame_c::getCamera()) { const auto &v = c->mView; pon(", camara %.0f %.0f %.0f a %.0f %.0f %.0f", double(v.mPosition.x), double(v.mPosition.y), double(v.mPosition.z), double(v.mTarget.x), double(v.mTarget.y), double(v.mTarget.z)); }
    pon(" azar %08x", unsigned(swAzar())); // where chance is: the same as the original's if as many numbers have been asked for
    if (link) pon(link->mRidingActorType ? ", en la mano %d, montado en %d" : ", en la mano %d", int(link->mCurrentItem), int(link->mRidingActorType));
    for (int i = 0; i < n; ++i) if (u8(b[i]) < ' ' || b[i] == ';') b[i] = ' ';
    OSReport("foto %s_%s\n", escena.id, b); if (nMomentos + n + 4 < int(sizeof momentos)) nMomentos += snprintf(momentos + nMomentos, sizeof momentos - nMomentos, "%s%s", nMomentos ? " / " : "", b);
    // Separate inventory from the per-animation visibility checks. These
    // are permissions to draw, not proof that the camera sees the model.
    if (link) {
        OSReport("equipo %s_%d tunica=%d espada=%d funda_permitida=%d espada_permitida=%d escudo=%d escudo_permitido=%d\n",
                 escena.id, cual1, int(link->getTunicType()), int(link->getCurrentSwordTypeInline()),
                 int(link->shouldDrawSheith()), int(link->shouldDrawSword()),
                 int(link->getCurrentlyEquippedShieldId()), int(link->fn_801C9B70()));
    }
    // Which actors run, by profile, as the original's list has them: ramas/p2/referencia/compara.py names the ones that are missing
    static u16 cuantos[1024]; memset(cuantos, 0, sizeof cuantos);
    for (fLiNdBa_c *q = fManager_c::m_executeManage.getFirst(); q; q = q->getNext()) if (q->p_owner) ++cuantos[q->p_owner->mProfileName & 1023];
    if (FILE *f = fopen(CARPETA "actores.txt", cual || cual1 != escena.fotos[0] ? "ab" : "wb")) {
        fprintf(f, "%s_%d actores:", escena.id, cual1); for (int i = 0; i < 1024; ++i) if (cuantos[i]) fprintf(f, " %dx%d", i, cuantos[i]);
        fputs("\n", f); fclose(f);
    }
    huellaEscribe(cual1);
}

// ---- What each actor asks for ---- (port/huella.hpp) For a list, if huella.txt is on the card: a line for each picture is added to it, with
// what has been asked for since the scene began, as profile:kind:which:times. Kinds have 4 more while the scene loads. As the original's.
int tiradasDe = -1, tiradasDesde, nTiradas; FILE *tiradas; // whose numbers by chance to tell one by one (-3: everybody's, from a step on)
u32 azares[768]; // where chance was at the beginning of each step: referencia/primera.py finds the first one that is not as the original's
struct Huella { u32 cual, cuenta; } *huellas; enum { kHuellas = 2048 }; // cuenta: profile << 22 | kind << 19 | how many times
void huellaNueva() {
    struct stat st; swHuellaSi = !stat(CARPETA "huella.txt", &st); if (!swHuellaSi) return;
    if (escena.tiradas >= 0) tiradasDe = -3, tiradasDesde = escena.tiradas;
    else if (FILE *f = tiradasDe < 0 ? fopen(CARPETA "huella.txt", "rb") : 0) { if (fscanf(f, "t%d", &tiradasDesde) == 1) tiradasDe = -3; else if (fscanf(f, "%d", &tiradasDe) != 1 || fgetc(f) == ':') tiradasDe = -2; fclose(f); }
    if (tiradas) fclose(tiradas), tiradas = 0;
    nTiradas = 0; if (tiradasDe >= 0 || tiradasDe == -3) if ((tiradas = fopen(CARPETA "tiradas.txt", "ab"))) fprintf(tiradas, "%s\n", escena.id);
    if (!huellas) huellas = (Huella *)malloc(kHuellas * sizeof(Huella)); if (huellas) memset(huellas, 0, kHuellas * sizeof(Huella)); else swHuellaSi = false;
}
void huellaEscribe(int cual1) {
    if (!swHuellaSi) return;
    if (tiradas) fflush(tiradas);
    FILE *f = fopen(CARPETA "huella.txt", "ab"); if (!f) return;
    fprintf(f, "%s_%d:", escena.id, cual1); for (int i = 0; i < kHuellas; ++i) if (const Huella &h = huellas[i]; h.cuenta) fprintf(f, " %u:%u:%x:%u", unsigned(h.cuenta >> 22), unsigned(h.cuenta >> 19 & 7), unsigned(h.cual), unsigned(h.cuenta & 0x7FFFF));
    fputs("\n", f); fclose(f);
    if ((f = fopen(CARPETA "azares.txt", "ab"))) { fprintf(f, "%s_%d: ", escena.id, cual1); for (int i = 0; i <= paso && i < int(ARRAY_LENGTH(azares)); ++i) fprintf(f, "%04x", unsigned(azares[i] >> 16)); fputs("\n", f); fclose(f); }
    if ((f = fopen(CARPETA "sitios.txt", "ab"))) { // where each actor is, and Link's head now and one step before: referencia/sitios.py
        fprintf(f, "%s_%d:", escena.id, cual1); auto di = [&](const dAcBase_c *a, const mVec3_c &v) { fprintf(f, " %d:%d:%.3f:%.3f:%.3f", a->mProfileName, s16(a->mRotation.y), double(v.x), double(v.y), double(v.z)); };
        for (fLiNdBa_c *q = fManager_c::m_executeManage.getFirst(); q; q = q->getNext()) if (q->p_owner->mGroupType == fBase_c::ACTOR) {
            const dAcBase_c *a = (const dAcBase_c *)q->p_owner; di(a, a->mPosition); if (const dAcPy_c *l = dAcPy_c::LINK; a == l) di(a, l->mPositionAboveLink), di(a, l->field_0x4734);
        }
        if (const dCamera_c *c = dScGame_c::getCamera()) for (const auto &v : {c->mView.mPosition, c->mView.mTarget}) fprintf(f, " 65535:0:%.3f:%.3f:%.3f", double(v.x), double(v.y), double(v.z));
        fputs("\n", f); fclose(f);
    }
}

// For the same reason each step begins with all that was asked of the disc already here, in the original's too: how long a file takes
// must not change what happens. Not when the speed is what is looked at (no huella.txt).
void esperaCargas() {
    const mDvd_param_c *const d = mDvd_param_c::mInstance; const OSThread *const h = mDvd::getOSThread();
    for (int i = 0; i < 6000 && d && h && (d->mFirstRequest || h->queue != &d->mThreadQueue1); ++i) OSSleepTicks(OS_USEC_TO_TICKS(500));
}

// ---- Pictures ---- What the upper screen shows, as a file of its own.
void hazFoto(const char *nombre, bool entre = false) {
    swAparte(true); GXDrawDone(); render::finish(); render::waitRefresh(render::refreshes() + 2);
    static u8 *p; if (!p) p = (u8 *)malloc(render::kCaptureBytes);
    char b[160]; snprintf(b, sizeof b, "%s%s.png", swSalida(true), nombre);
    const bool alDia = render::awaitLatest();
    if (!p || !alDia || !render::capture(p) || !swGuardaFoto(b, p)) OSReport("foto %s: no se ha podido guardar\n", nombre);
    if (entre && alDia && p) {
        snprintf(b, sizeof b, "%s%s-medio.png", swSalida(true), nombre);
        if (!render::captureBetween(p) || !swGuardaFoto(b, p)) OSReport("sin intermedia %s\n", nombre);
    }
    swAparte(false);
}

// The scene before does not end: something of it is never ready to go. Only a new start goes on.
void noSale() {
    int cual1 = -1; unsigned clase = 0; for (fLiNdBa_c *q = fManager_c::m_deleteManage.getFirst(); q; q = q->getNext()) if (fBase_c *p = q->p_owner; p && !p->getConnectChild()) cual1 = p->mProfileName, clase = *(const unsigned *)p;
    char b[96]; snprintf(b, sizeof b, "NO SE PUEDE SALIR DE ELLA: espera al perfil %d (clase %x)", cual1, clase); OSReport("%s\n", b);
    if (enLista && cual > 0) { lee(lista + lineas[cual - 1], escena); ++fallos; resultado(b); }
    if (enLista) swAcaba(false, b);
}

// ---- The places ----
bool esTitulo(const Escena &e) { return !strncmp(e.nombre, "TITLE", 5); }
// So that a scene is the same whatever came before it and however long it takes to load: at every picture while it loads
// (its objects are made then) and at its first step the game's two kinds of chance begin again, and so do the sky and what
// counts pictures since the console started (grass, flags).
void deCero() {
    cM::initRnd(kSemilla); cCounter_c::clear(); dParticle::mgr_c *m = dParticle::mgr_c::GetInstance(); if (m && m->mpEmitterMgr) m->mpEmitterMgr->pWd->mRndm.set_seed(kSemilla);
    if (swCieloDeCero) swCieloDeCero(); dScGame_c::resetUpdateFrameCount(); if (dSndRngMgr_c *s = dSndRngMgr_c::GetInstance()) s->init();
}
void crea() { // the scene before is gone
    const u8 dia = escena.noche ? SpawnInfo::NIGHT : SpawnInfo::DAY;
    if (enLista) huellaNueva(), deCero(), swMandoRecto();
    if (esTitulo(escena)) { dScGame_c::actuallyTriggerEntrance("F000", 0, escena.capa, escena.entrada, SpawnInfo::DAY, SpawnInfo::NO_TRIAL, dFader_c::FADER_BLACK, 15, -1); return; }
    FileManager::GetInstance()->clearTempFileData(); dScGame_c::startNewGameFile(); // as the title does: nothing of the scene before is left
    for (int i = 0; i < escena.nBanderas; ++i) { const Bandera &b = escena.banderas[i]; if (b.que == 'o') ItemflagManager::sInstance->setFlagOrCounterToValue(b.cual, b.valor); else if (b.que == 'h') StoryflagManager::sInstance->setFlagOrCounterToValue(b.cual, b.valor); }
    ItemflagManager::sInstance->commit(); StoryflagManager::sInstance->commit();
    for (int i = 0; i < escena.nBanderas; ++i) if (const int c = escena.banderas[i].cual; escena.banderas[i].que == 'b' && collectPouchItem(c) && c >= ITEM_WOODEN_SHIELD && c <= ITEM_HYLIAN_SHIELD) FileManager::GetInstance()->setShieldPouchSlot(adventurePouchFindItemSlot((ITEM_ID)c)); // on the arm
    dScGame_c::actuallyTriggerEntrance(escena.nombre, escena.sala, escena.capa, escena.entrada, dia, SpawnInfo::NO_TRIAL, dFader_c::FADER_BLACK, 15, -1);
}
void ponSitio(dScGame_c *g) { // not at an entrance: at a place, as after a reload
    if (!escena.conSitio) return;
    g->mSpawnInfo.setSpawnData(escena.nombre, escena.sala, escena.capa, escena.entrada, mVec3_c(escena.x, escena.y, escena.z), mAng(escena.giro)); g->setType0PosFlag(1);
}
void sale(bool sigue) { // sigue: within the same game, as through a door; else a new game that starts there
    swFrecuencia = enLista ? 30 : 0;
    midiendo = false;
    imagenes = repeticiones = medias = caras = pasosLCD = 0;
    ticksLCD = montajeUs = gpuUs = esperaDibujo = 0;
    paso = porHacer = visto = -1; foto = espera = quieto = nMomentos = 0; primero = 0; cuando = OSGetTime(); dScGame_c *g = dScGame_c::sInstance;
    if (esTitulo(escena)) { // as dScTitle_c::loadTitleScreen, with saved games (layer 28, entrance 48) or without them (26, 55)
        pendiente = true; dScTitle_c::sPreventEmptyFilesTitle = escena.capa == 28; FileManager::GetInstance()->updateEmptyFiles(); TITLE_SCREEN_CHANGE = escena.sala;
        dScene_c::setRootActor(fProfile::TITLE, escena.sala, dFader_c::FADER_BLACK, dFader_c::FADER_BLACK); return;
    }
    if (!sigue || !g || dScTitle_c::sInstance) { pendiente = true; dScene_c::setRootActor(fProfile::GAME, 0, 0, 0); return; }
    viajando = true; g->triggerEntrance(escena.nombre, escena.sala, escena.capa, escena.entrada, escena.noche ? SpawnInfo::NIGHT : SpawnInfo::DAY, SpawnInfo::NO_TRIAL); ponSitio(g);
}
// A scene called FALLA makes the program fail on purpose, to see that it ends in order and goes on with the next one: its
// room says how (0 OSPanic, 1 a bad address, 2 it stands still).
void falla(int como) {
    if (como == 1) *(volatile int *)0x3 = 1;
    while (como == 2) OSSleepTicks(OS_TIME_SPEED);
    OSPanic(__FILE__, __LINE__, "un fallo a proposito");
}
bool siguiente() {
    if (++cual >= nLineas) {
        char b[80]; snprintf(b, sizeof b, "recorrido de %d escenas, %d fallos", nLineas, fallos); unlink(CARPETA "prueba_va.txt"); nLineas = 0; enLista = swRapido = swSinDibujo = false;
        swAcaba(fallos == 0, b); return false;
    }
    lee(lista + lineas[cual], escena); enLista = true; render::useVideoMemory(escena.vram & 1, escena.vram & 2); faltasAntes = swFaltas; apuntaVa(1);
    OSReport("escena %d de %d: %s (%s %d %d %d)\n", cual + 1, nLineas, escena.id, escena.nombre, escena.sala, escena.capa, escena.entrada); if (!strcmp(escena.nombre, "FALLA")) falla(escena.sala); sale(escena.id[0] == '+'); return true;
}
bool leeLista(const char *ruta, const char *dentro) { // the file or, without it, the text
    leida = true; nLineas = 0; cual = -1; fallos = 0; free(lista); lista = 0;
    if (dentro && swListaFija) lista = strdup(dentro);
    else if (FILE *f = fopen(ruta, "rb")) { fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); lista = (char *)malloc(n + 1); if (lista) lista[fread(lista, 1, n, f)] = 0; fclose(f); }
    else if (dentro) lista = strdup(dentro);
    if (!lista) return false;
    marca = 5381; for (const char *l = lista; *l; ++l) marca = marca * 33 + u8(*l);
    if (!lineas) lineas = (int *)malloc(kEscenas * sizeof(int));
    for (char *l = lista; lineas && *l && nLineas < kEscenas;) { char *a = strchr(l, '\n'); if (a) *a = 0; if (lee(l, escena)) lineas[nLineas++] = l - lista; l = a ? a + 1 : l + strlen(l); }
    return nLineas > 0;
}
void sigueLista() { // where the program left the tour
    int estado = 0; unsigned suya = 0;
    if (FILE *f = fopen(CARPETA "prueba_va.txt", "rb")) { if (fscanf(f, "%d %d %d %x", &cual, &fallos, &estado, &suya) != 4 || suya != marca || cual < 0 || cual >= nLineas) cual = -1, fallos = 0; fclose(f); } // another list begins at its start
    if (cual >= 0 && estado == 1) { ++fallos; lee(lista + lineas[cual], escena); resultado("EL PROGRAMA NO SALIO DE ELLA"); } else if (cual >= 0 && estado == 0) --cual;
    struct stat st; swRapido = nLineas && !stat(CARPETA "rapido.txt", &st);
    if (nLineas) OSReport("recorrido: %d escenas, sigue en la %d%s\n", nLineas, cual + 2, swRapido ? ", deprisa" : "");
}
bool enJuego() { return RootActorID == fProfile::PROFILE_MAX && gameStateIsActive && dScGame_c::sInstance; }

// ---- What there is ----
void mira() {
    const struct { const char *n; EGG::Heap *h; } m[kMontones] = {{"juego", mHeap::g_gameHeaps[0]}, {"juego 1", mHeap::g_gameHeaps[1]}, {"archivos", mHeap::g_archiveHeap}, {"ordenes", mHeap::g_commandHeap}, {"dylink", mHeap::g_dylinkHeap}, {"trabajo 1", dHeap::work1Heap.heap}, {"trabajo 2", dHeap::work2Heap.heap}, {"trabajo ex", dHeap::workExHeap.heap}, {"menus", dHeap::layoutHeap.heap}, {"menus ex", dHeap::layoutExHeap.heap}, {"menus ex2", dHeap::layoutEx2Heap.heap}, {"menus arch", dHeap::layoutResHeap.heap}, {"letras", dHeap::fontHeap.heap}};
    for (int i = 0; i < kMontones; ++i) { EGG::Heap *h = m[i].h; if (h) swMontones[i].nombre = m[i].n, swMontones[i].total = h->mHeapHandle->end - (u8 *)h, swMontones[i].libre = h->getTotalFreeSize(); }
    SwLugar l; memset(&l, 0, sizeof l); const SpawnInfo &s = dScGame_c::currentSpawnInfo; strncpy(l.escenario, s.stageName, sizeof l.escenario - 1);
    l.sala = s.room; l.capa = s.layer; l.entrada = s.entrance; l.noche = s.night; l.paso = paso; if (dStage_c *e = dStage_c::GetInstance()) if (e->getCurrRoomId() >= 0) l.sala = e->getCurrRoomId();
    for (fLiNdBa_c *n = fManager_c::m_executeManage.getFirst(); n; n = n->getNext()) ++l.actores;
    if (const dAcPy_c *p = dAcPy_c::GetLink()) { l.hayLink = true; l.link[0] = p->mPosition.x; l.link[1] = p->mPosition.y; l.link[2] = p->mPosition.z; l.giro = p->mRotation.y; }
    swLugar = l;
}
} // namespace

extern "C" {
bool swHuellaSi; unsigned swHuellaDe = 1023;
// ---- Called by the game, on its own thread ----
void swHuella(int tipo, unsigned cual1) {
    if (!enLista || pendiente) return;
    if (tipo == port::AZAR) {
        if (tiradas && (tiradasDe == -3 ? paso >= tiradasDesde && nTiradas < 3072 : int(swHuellaDe) == tiradasDe)) fprintf(tiradas, "%d %x\n", int(paso), cual1), ++nTiradas;
        cual1 = 0;
    }
    const u32 quien = swHuellaDe << 22 | u32(paso < 0 ? tipo | 4 : tipo) << 19; u32 i = (cual1 * 0x9E3779B1 ^ quien >> 13) >> 7;
    for (int n = 0; n < kHuellas; ++n, ++i) {
        Huella &h = huellas[i & (kHuellas - 1)];
        if (!h.cuenta) { h.cual = cual1; h.cuenta = quien | 1; return; }
        if (h.cual == cual1 && h.cuenta >> 19 == quien >> 19) { if ((h.cuenta & 0x7FFFF) != 0x7FFFF) ++h.cuenta; return; }
    }
}
// f_base.cpp: an object that is taken away because it could not be made. Once for each kind and scene, told in the log.
void swSinCrear(int perfil, const char *porque) {
    static u8 dicho[fProfile::PROFILE_MAX + 1]; static u32 deCual; if (deCual != u32(cual) + escena.sala * 64u) memset(dicho, 0, sizeof dicho), deCual = u32(cual) + escena.sala * 64u;
    if (perfil < 0 || perfil > fProfile::PROFILE_MAX || dicho[perfil]++) return;
    const char *n = getNameForProfileId(perfil); OSReport("SIN CREAR %d %s: %s\n", perfil, n ? n : "?", porque);
}
void swPasoNuevo() { // dSys_c::execute: the picture that was drawn in the step before is on its way to the screen
    if (!leida) {
        leida = true;
        if (swArranquePrueba() && leeLista(CARPETA "prueba.txt", swListaDentro)) sigueLista();
    }
    swVolcadoPaso();
    if (swRapido) { swSonidoPaso(); static u64 antes; const u64 ya = OSGetTime(); if ((tictac = ya - antes > OS_TIME_SPEED / 30)) antes = ya; } else tictac = true;
    if (fotoSuelta) { fotoSuelta = false; char b[24]; snprintf(b, sizeof b, "paso_%u", unsigned(swPasos)); hazFoto(b); }
    if (porHacer >= 0) {
        char b[48]; snprintf(b, sizeof b, "%s_%d", escena.id, porHacer); hazFoto(b, foto > 0 && ((escena.entre >> (foto - 1)) & 1)); porHacer = -1;
        if (enLista && foto >= escena.nFotos) { mira(); swQuienDibuja(true); resultado(""); siguiente(); }
    } else if (enLista && espera > kTope) { ++fallos; resultado("NO EMPIEZA"); siguiente(); }
    else if (enLista && quieto > kQuieta) { ++fallos; resultado("SE QUEDA QUIETA"); siguiente(); }
    if (pendiente || viajando) { if (tictac && ++saliendo == kSale) noSale(); } else saliendo = 0;
    if (listaPedida && enJuego()) { const char *r = listaPedida; listaPedida = 0; if (leeLista(r, 0)) siguiente(); }
    if (pedida && enJuego()) {
        pedida = false; escena = otra; sale(true);
    }
    if (viajando && !dStage_c::GetInstance()) viajando = false; // the one before is gone
    if (swMiraTodo && !(swPasos & 7)) mira();
    swSinDibujo = swRapido && (!enLista || pendiente || viajando || foto >= escena.nFotos || paso < escena.fotos[foto] - 4);
}
void swPasoEscena();
void swDibujado() { // dSys_c::execute: drawn, what the last step left
    if (!enLista || pendiente || viajando) return;
    if (paso >= 12 && !midiendo && !swRapido) {
        inicial = render::cadence(); pasoInicial = swPasos; midiendo = true;
    }
    if (foto < escena.nFotos && paso >= escena.fotos[foto]) intervalo();
    if (paso < 0) espera += tictac, deCero(); else if (foto < escena.nFotos && paso >= escena.fotos[foto]) { if ((escena.volcados | escena.listas) >> foto & 1) swPideVolcado(!(escena.volcados >> foto & 1)); momento(porHacer = escena.fotos[foto++]); }
    if (paso == visto) quieto += tictac; else visto = paso, quieto = 0;
}
void swCreaEscena() { // instead of dScene_c::staticExecute
    if (enLista && swHuellaSi) esperaCargas();
    if (pendiente && !gameStateIsActive) { // the scene before is gone: a new game that starts in the wanted one
        pendiente = false; nueva = true; crea();
    }
    if (dScene_c::staticExecute() && nueva && dScGame_c::sInstance) nueva = false, ponSitio(dScGame_c::sInstance);
    // Behind a menu (map, bag, pause) the stage does not run; for a list it is a step like any other, or menus could not be tested
    dStage_c *const s = dStage_c::GetInstance(); const u32 solo = dBase_c::s_ExecuteControlFlags;
    if (paso >= 0 && s && s->mLifecycleState == fBase_c::ACTIVE && solo && !s->checkBaseProperty(solo)) swPasoEscena();
}
void swPasoEscena() { // dStage_c::execute
    if (pendiente || viajando) return;
    if (enLista && foto < escena.nFotos && (escena.costes >> foto & 1) && paso + 1 == escena.fotos[foto]) {
        render::finish(); // Measure only the next draw. The scene is diagnostic, not a timing baseline.
        OSReport("perfil %s %d\n", escena.id, paso + 1);
        render::costs([](const char* line) { OSReport("%s", line); }, 1);
    }
    const u32 ya = swMide(0, 0);
    if (++paso == 0) {
        swFrecuencia = enLista ? unsigned(escena.hz) : 0;
        render::projectionCheck(true);
        carga = f32(OSGetTime() - cuando) / OS_TIME_SPEED; mideDesde = ya; if (enLista) deCero();
        for (int i = 0; enLista && i < escena.nBanderas; ++i) if (const Bandera &b = escena.banderas[i]; b.que == 'e') { // the scene's own are read from the game file when it is entered
            if (b.valor) SceneflagManager::sInstance->setFlag(escena.sala, b.cual); else SceneflagManager::sInstance->unsetFlag(escena.sala, b.cual);
        }
    }
    if (paso < int(ARRAY_LENGTH(azares))) azares[paso] = swAzar();
    if (paso == 2) { SwMedida m; swMide(&m, ya - mideDesde); primero = m.logicaPeor; mideDesde = ya; swQuienDibuja(false); }
}
bool swSinTitulo() { return nLineas && siguiente(); } // dScTitle_c::loadTitleScreen: a tour does not go through the title
// The tour's buttons, by the original's rule: the ones of the step that comes. Before the first scene, A through the first screens.
bool swMandoRecorrido(u32 *b, f32 *x, f32 *y, f32 *vuelco) {
    if (!nLineas) return false;
    *b = 0; *x = 999; if (!enLista) { *b = (swPasos >> 3) & 1; return true; }
    if (!pendiente) for (int i = 0; i < escena.nTeclas; ++i) { const Tecla &t = escena.teclas[i]; if (paso + 1 < t.paso || paso + 1 >= t.paso + t.dura) continue; *b |= t.bits; if (t.x != 999) *x = t.x / 100.0f, *y = t.y / 100.0f, *vuelco = t.vuelco * 3.14159265f / 180; }
    return true;
}

// ---- Called by the console's side ----
bool swVe(const char *linea) {
    if (pedida || nLineas || !enJuego() || !lee(linea, otra)) return false;
    __sync_synchronize(); pedida = true; return true;
}
bool swRecorre(const char *ruta) {
    if (!ruta) { swFrecuencia = 0; enLista = false; nLineas = 0; unlink(CARPETA "prueba_va.txt"); return true; }
    struct stat s; if (nLineas || stat(ruta, &s)) return false;
    listaPedida = ruta; return true;
}
void swQuiereFoto() { fotoSuelta = true; }
int swPasoVa() { return enLista ? paso : -1; }
SwRecorrido swRecorrido() { SwRecorrido r = {enLista ? cual : -1, nLineas, fallos, enLista ? escena.id : "", enLista ? paso : -1}; return r; }
unsigned swActores(char *b, unsigned cabe) { // for the dumps: address, table of its class, profile, kind, numbers, room, place, turn
    u32 n = 0;
    for (fLiNdBa_c *q = fManager_c::m_executeManage.getFirst(); q && n + 160 < cabe; q = q->getNext()) {
        const fBase_c *p = q->p_owner; if (!p) continue;
        n += snprintf(b + n, cabe - n, "%08x %08x %d %d %08x", unsigned(p), *(const unsigned *)p, p->mProfileName, p->mGroupType, unsigned(p->mParams));
        if (p->mGroupType == fBase_c::ACTOR) { const dAcBase_c *a = (const dAcBase_c *)p; n += snprintf(b + n, cabe - n, " %d %.1f %.1f %.1f %d", a->mRoomID, double(a->mPosition.x), double(a->mPosition.y), double(a->mPosition.z), s16(a->mRotation.y)); }
        b[n++] = '\n';
    }
    return n;
}
void swRecorridoAcaba(bool bien, const char *porque) {
    if (!nLineas || !enLista) return;
    if (bien) { apuntaVa(0); return; }
    char b[200]; int n = 0; for (; porque[n] && n < 199; ++n) b[n] = porque[n] == '\n' || porque[n] == ';' ? ' ' : porque[n]; b[n] = 0;
    ++fallos; resultado(b); apuntaVa(2);
}
}
