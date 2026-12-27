// Added to the original game (original.py puts it in the free memory under 0x80700000): it goes through a list of scenes,
// counts their steps, presses buttons and keeps pictures of the frame buffer in the console's own memory card (NAND),
// which Dolphin leaves as files on the Mac. Nothing of the game is changed besides the calls listed in original.py.
#define private public
#define protected public
#include "common.h"
#include "c/c_counter.h"
#include "d/a/d_a_player.h"
#include "d/d_camera.h"
#include "d/d_message.h"
#include "d/d_pad_manager.h"
#include "d/d_sc_game.h"
#include "d/d_sc_title.h"
#include "d/d_scene.h"
#include "d/d_stage.h"
#include "d/d_sys.h"
#include "d/d_zev.h"
#include "d/flag/itemflag_manager.h"
#include "d/flag/sceneflag_manager.h"
#include "d/flag/storyflag_manager.h"
#include "f/f_manager.h"
#include "toBeSorted/d_particle.h"
#include "toBeSorted/file_manager.h"
#include "JSystem/JParticle/JPAEmitter.h"
#include "JSystem/JParticle/JPAEmitterManager.h"
#include "rvl/GX.h"
#include "rvl/KPAD.h"
#include "rvl/NAND.h"
#include "rvl/OS.h"
#include "rvl/WPAD.h"
#include <cmath>
#include <cstring>

namespace cM { void initRnd(s32); }

struct Tecla { u16 paso, dura; u32 bits; s16 x, y, vuelco, nada; }; // x, y: where the screen is touched (-100 to 100; 999: nowhere); vuelco: degrees the remote is rolled
struct Bandera { u16 cual, valor; };                             // cual: a story flag, an item flag with 0x8000 or one of the scene's with 0x4000
struct Escena { char nombre[12]; u8 sala, capa, entrada, noche; u16 nFotos, nTeclas; u16 fotos[60]; Tecla teclas[40]; f32 x, y, z; s16 giro; u8 conSitio, nBanderas; Bandera banderas[12]; };
struct Lista { u32 marca; s32 cuantas, semilla, tope, traza, nada[3]; Escena e[1]; }; // tope: images without a first step before giving up; traza: steps of which to tell where everything is

// Where Link and the camera are, the event that is running and the actors there are (the number of each one's profile, in u16 after
// this), at the end of each picture's file
struct Donde { Vec link; s32 sala, accion, estado; char evento[32], escena[32]; Vec ojo, mira; f32 campo, vuelco; s32 actores, giro; f32 marcha;
    s32 tendencia, modo, estilo, choque; f32 lejos, subida, vuelta; Vec tope;   // the game's own camera: what it follows, and what it hits
    u32 azar, azarP; s32 nada[3]; };                                                          // where the two kinds of chance are

#define LISTA ((const Lista *)0x80698000)
#define TIRA ((u8 *)0x806A0000)     // a third of a picture
enum { ANCHO = 608, ALTO = 456, TROZO = 152, BYTES = ANCHO * TROZO * 4 };

extern "C" {
extern u16 RootActorID;             // d_scene.cpp
extern u8 gameStateIsActive;
extern u32 TITLE_SCREEN_CHANGE;    // d_sc_title.cpp
extern f32 sRotation0, sRotation1; // d_t_vr_box.cpp: how much the sky has turned since the console started
// The same in d_t_weather.cpp, statics inside its functions: sStarRot of the stars, and sRot and sPrevAngle of the moon and of the two
// layers of clouds.
extern f32 lbl_80575720, lbl_8057572C, lbl_80575734, lbl_8057573C;
extern s16 lbl_80575728, lbl_80575730, lbl_80575738;
extern u32 s_rnd__2cM[1];          // c_rand.cpp
s32 swCual = -1, swPaso = -1, swFoto, swEspera, swImagenes, swVisto, swQuieto;
bool swPendiente;
static u32 sAntes;
static f32 sMiraX, sMiraY, sVuelco;
static Vec sApunta = {0.0f, 0.0f, 1.0f};
static Vec sGiro;
static s32 sLeida;
static void pon(Vec &v, f32 x, f32 y, f32 z) { v.x = x; v.y = y; v.z = z; }

// So that a scene is the same whatever came before it and however long it takes to load. Done at every image while it loads (its
// objects are made then) and at its first step: the game's two kinds of chance start again, and so do the sky and what counts images
// since the console started.
static void deCero() {
    cM::initRnd(LISTA->semilla);
    dParticle::mgr_c *m = dParticle::mgr_c::GetInstance();
    if (m && m->mpEmitterMgr) m->mpEmitterMgr->pWd->mRndm.set_seed(LISTA->semilla);
    sRotation0 = sRotation1 = lbl_80575720 = lbl_8057572C = lbl_80575734 = lbl_8057573C = 0.0f;
    lbl_80575728 = lbl_80575730 = lbl_80575738 = 0;
    cCounter_c::clear();            // images since the console started: grass, flags
    dScGame_c::resetUpdateFrameCount();
}

static void nombre(char *b, char que, s32 a, s32 c) {
    b[0] = que;
    for (int i = 4; i > 0; --i, a /= 10) b[i] = '0' + a % 10;
    b[5] = '_';
    for (int i = 9; i > 5; --i, c /= 10) b[i] = '0' + c % 10;
    b[10] = 0;
}

static void aviso(char que, s32 n) {   // an empty file whose name says what has happened
    char b[12];
    nombre(b, que, swCual, n);
    NANDCreate(b, 0x3F, 0);
}

static void donde(NANDFileInfo *f, void *sitio) {
    Donde &d = *(Donde *)sitio;
    memset(&d, 0, sizeof d);
    d.sala = d.estado = -1;
    if (const dAcPy_c *l = dAcPy_c::LINK) {
        d.link = l->mPosition; d.sala = l->mRoomID; d.accion = l->mCurrentAction; d.giro = l->mRotation.y; d.marcha = l->mSpeed;
    }
    if (const char *e = EventManager::getCurrentEventName()) {
        const EVNT *v = EventManager::getCurrentExecutedEVNT();
        strncpy(d.evento, e, 31);
        if (v) strncpy(d.escena, v->name, 31);
        d.estado = EventManager::sInstance->mState;
    }
    if (const dCamera_c *c = dScGame_c::getCamera()) {
        d.ojo = c->mView.mPosition; d.mira = c->mView.mTarget; d.campo = c->mView.mFov; d.vuelco = c->mView.mTilt;
        const dCameraGame_c &g = c->mGameCam1;
        d.tendencia = g.mCurrentTrendIdx; d.modo = g.field_0x06C; d.estilo = g.field_0x070; d.choque = g.field_0x22C; d.tope = g.field_0x234;
        memcpy(&d.lejos, &g.field_0x02C, 12);
    }
    d.azar = s_rnd__2cM[0];
    if (dParticle::mgr_c *m = dParticle::mgr_c::GetInstance()) if (m->mpEmitterMgr) d.azarP = m->mpEmitterMgr->pWd->mRndm.mSeed;
    u16 *q = (u16 *)(&d + 1);
    for (fLiNdBa_c *n = fManager_c::m_executeManage.getFirst(); n && d.actores < 4000; n = n->getNext()) q[d.actores++] = n->p_owner->mProfileName;
    NANDWrite(f, &d, (sizeof d + d.actores * 2 + 31) & ~31);
}

static void foto() {
    char b[12];
    NANDFileInfo f;
    nombre(b, 'f', swCual, swPaso);
    if (NANDCreate(b, 0x3F, 0) != 0 || NANDOpen(b, &f, 2) != 0) return;
    for (int i = 0; i < ALTO / TROZO; ++i) {
        DCInvalidateRange(TIRA, BYTES);
        GXSetCopyFilter(GX_FALSE, nullptr, GX_FALSE, nullptr);
        GXSetTexCopySrc(0, i * TROZO, ANCHO, TROZO);
        GXSetTexCopyDst(ANCHO, TROZO, GX_TF_RGBA8, GX_FALSE);
        GXCopyTex(TIRA, GX_FALSE);
        GXPixModeSync();
        GXDrawDone();
        DCInvalidateRange(TIRA, BYTES);
        NANDWrite(&f, TIRA, BYTES);
    }
    donde(&f, TIRA);
    NANDClose(&f);
}

static void traza() {      // the same without the picture
    char b[12];
    NANDFileInfo f;
    nombre(b, 'd', swCual, swPaso);
    if (NANDCreate(b, 0x3F, 0) != 0 || NANDOpen(b, &f, 2) != 0) return;
    donde(&f, TIRA);
    NANDClose(&f);
}

static bool esTitulo(const Escena &e) { return e.nombre[0] == 'T' && e.nombre[1] == 'I'; }

static void siguiente() {
    swPaso = swVisto = -1; swFoto = 0; swEspera = 0; swQuieto = 0;
    if (++swCual >= LISTA->cuantas) { aviso('z', 0); return; }
    swPendiente = true;
    const Escena &e = LISTA->e[swCual];
    if (esTitulo(e)) {   // as dScTitle_c::loadTitleScreen(room), with saved games (layer 28, entrance 48) or without (26, 55)
        dScTitle_c::sPreventEmptyFilesTitle = e.capa == 28;
        FileManager::GetInstance()->updateEmptyFiles();
        TITLE_SCREEN_CHANGE = e.sala;
        dScene_c::setRootActor(fProfile::TITLE, e.sala, dFader_c::FADER_BLACK, dFader_c::FADER_BLACK);
    } else dScene_c::setRootActor(fProfile::GAME, 0, 0, 0);
}

// Instead of going to the title when the console has started
void swTitulo(u32) { siguiente(); }

// Before a new root is made: when the old one is gone, a new game that starts in the wanted scene
dBase_c *swEscena() {
    if (swPendiente && !gameStateIsActive) {
        const Escena &e = LISTA->e[swCual];
        swPendiente = false;
        deCero();
        sMiraX = sMiraY = sVuelco = 0.0f;   // the remote starts straight in every scene
        pon(sApunta, 0.0f, 0.0f, 1.0f);
        pon(sGiro, 0.0f, 0.0f, 0.0f);
        if (esTitulo(e)) dScGame_c::actuallyTriggerEntrance("F000", 0, e.capa, e.entrada, SpawnInfo::DAY, SpawnInfo::NO_TRIAL, dFader_c::FADER_BLACK, 15, -1);
        else {
            FileManager::GetInstance()->clearTempFileData();   // as the title does: nothing of the scene before is left
            dScGame_c::startNewGameFile();
            for (int i = 0; i < e.nBanderas; ++i) {
                const Bandera &b = e.banderas[i];
                if (b.cual & 0x4000) continue;
                if (b.cual & 0x8000) ItemflagManager::sInstance->setFlagOrCounterToValue(b.cual & 0x7FFF, b.valor);
                else StoryflagManager::sInstance->setFlagOrCounterToValue(b.cual, b.valor);
            }
            ItemflagManager::sInstance->commit();
            StoryflagManager::sInstance->commit();
            dScGame_c::actuallyTriggerEntrance(e.nombre, e.sala, e.capa, e.entrada, e.noche ? SpawnInfo::NIGHT : SpawnInfo::DAY,
                SpawnInfo::NO_TRIAL, dFader_c::FADER_BLACK, 15, -1);
        }
        aviso('a', 0);
    }
    dBase_c *b = dScene_c::staticExecute();
    dScGame_c *g = dScGame_c::sInstance;
    if (b && g && swCual >= 0 && swCual < LISTA->cuantas && LISTA->e[swCual].conSitio) {   // not at an entrance: at a place, as after a reload
        const Escena &e = LISTA->e[swCual];
        g->mSpawnInfo.setSpawnData(e.nombre, e.sala, e.capa, e.entrada, mVec3_c(e.x, e.y, e.z), mAng(e.giro));
        g->setType0PosFlag(1);
    }
    return b;
}

// dStage_c::execute: a step of the scene
int swPasoEscena(dStage_c *s) {
    if (!swPendiente && swCual >= 0 && swCual < LISTA->cuantas && ++swPaso == 0) {
        deCero();
        const Escena &e = LISTA->e[swCual];
        for (int i = 0; i < e.nBanderas; ++i)     // the scene's flags are read from the game file when it is entered, so now
            if (e.banderas[i].cual & 0x4000) {
                if (e.banderas[i].valor) SceneflagManager::sInstance->setFlag(e.sala, e.banderas[i].cual & 0x3FFF);
                else SceneflagManager::sInstance->unsetFlag(e.sala, e.banderas[i].cual & 0x3FFF);
            }
        aviso('b', swEspera);
    }
    return s->dStage_c::execute();
}

// The picture is drawn and not yet shown: it is the one of the last step done
void swFinDibujo() {
    ++swImagenes;
    dPadManager_c *p = dPadManager_c::sInstance;
    if (p) p->mCalibrationFinished = true;
    if (swCual >= 0 && swPaso < 0 && !swPendiente) deCero();
    if (swCual >= 0 && swCual < LISTA->cuantas && !swPendiente) {
        const Escena &e = LISTA->e[swCual];
        if (swPaso >= 0 && swPaso == swVisto && dBase_c::s_ExecuteControlFlags & 0x211) ++swPaso;   // the map, the pause or the end hold the stage: their images are steps too
        if (swPaso >= 0 && swPaso < LISTA->traza && swPaso != swVisto) traza();
        if (swPaso >= 0 && swFoto < e.nFotos && swPaso >= e.fotos[swFoto]) { foto(); ++swFoto; }
        if (swPaso != swVisto) {
            swVisto = swPaso; swQuieto = 0;
            if (swPaso > 0 && swPaso % 60 == 0) aviso('p', swPaso);   // still going
        } else ++swQuieto;
        if (swFoto >= e.nFotos) siguiente();
        else if (swPaso < 0 && ++swEspera > LISTA->tope) { aviso('x', 0); siguiente(); }
        else if (swPaso >= 0 && swQuieto > 1200) { aviso('q', swPaso); siguiente(); }   // the scene has stopped (Link is dead)
    }
    dSys_c::endRender();
}

void swLimpia() {   // OSInit: the free memory starts at 0x80700000, so that this stays
    u8 *hi = (u8 *)OSGetArenaHi();
    DCZeroRange((void *)0x80700000, hi - (u8 *)0x80700000);
    DCFlushRange((void *)0x80700000, hi - (u8 *)0x80700000);
}

// The remote, as the port gives it (juego/sistema/mando.cpp): same buttons, same pointer, held still
static const u32 kBotones[][2] = {
    {1, WPAD_BUTTON_A}, {0x100, WPAD_BUTTON_B}, {0x200, WPAD_BUTTON_FS_Z}, {0x4000, WPAD_BUTTON_FS_C}, {8, WPAD_BUTTON_PLUS},
    {4, WPAD_BUTTON_MINUS}, {0x400, WPAD_BUTTON_1}, {0x800, WPAD_BUTTON_2}, {0x40, WPAD_BUTTON_UP}, {0x80, WPAD_BUTTON_DOWN},
    {0x20, WPAD_BUTTON_LEFT}, {0x10, WPAD_BUTTON_RIGHT}};

s32 swMando(s32 chan, KPADStatus *s, s32 n, s32 *res) {
    if (res) *res = chan == 0 ? 0 : -1;
    if (chan != 0 || n < 1) return 0;
    u32 b = 0;
    bool toca = false;
    f32 px = 0.0f, py = 0.0f;
    if (swCual < 0) b = (swImagenes >> 3) & 1;   // through the first screens
    else if (swCual < LISTA->cuantas && !swPendiente) {
        const Escena &e = LISTA->e[swCual];
        for (int i = 0; i < e.nTeclas; ++i) {
            const Tecla &t = e.teclas[i];
            if (swPaso + 1 < t.paso || swPaso + 1 >= t.paso + t.dura) continue;
            b |= t.bits;
            if (t.x != 999) toca = true, px = t.x / 100.0f, py = t.y / 100.0f, sVuelco = t.vuelco * 3.14159265f / 180;
        }
    }
    if (toca) sMiraX = px, sMiraY = py;
    u32 hold = 0;
    for (int i = 0; i < 12; ++i) if (b & kBotones[i][0]) hold |= kBotones[i][1];
    memset(s, 0, sizeof *s);
    s->hold = hold; s->trig = hold & ~sAntes; s->release = sAntes & ~hold; sAntes = hold;
    pon(s->acc, 0.0f, -1.0f, 0.0f);
    s->acc_value = 1.0f; s->acc_vertical.x = 1.0f; s->horizon.x = 1.0f; s->dist = 1.5f;
    s->pos.x = px; s->pos.y = py; s->dpd_valid_fg = toca ? 2 : 0;
    s->dev_type = WPAD_DEV_MPLS_PT_FS; s->data_format = WPAD_FMT_MOTION_PLUS; s->wpad_err = 0;
    // the circle pad, as four more bits: 0x10000000 right, 0x20000000 left, 0x40000000 up, 0x80000000 down
    s->ex_status.fs.stick.x = (b >> 28 & 1) ? 1.0f : (b >> 29 & 1) ? -1.0f : 0.0f;
    s->ex_status.fs.stick.y = (b >> 30 & 1) ? 1.0f : (b >> 31 & 1) ? -1.0f : 0.0f;
    pon(s->ex_status.fs.acc, 0.0f, -1.0f, 0.0f); s->ex_status.fs.acc_value = 1.0f;
    const f32 lado = 0x1200 * 3.14159265f / 32768;
    const f32 x = -std::tan(sMiraX * lado), y = -std::tan(sMiraY * lado);
    const f32 l = 1.0f / std::sqrt(1.0f + x * x + y * y), h = 1.0f / std::sqrt(1.0f + x * x);
    pon(s->mpls_basis_z, x * l, y * l, l);
    pon(s->mpls_basis_x, h, 0.0f, -x * h);
    pon(s->mpls_basis_y, -y * l * x * h, l * h + x * l * x * h, -y * l * h);
    if (sVuelco != 0.0f) {   // rolled to the right: x and y turn around z
        const Vec a = s->mpls_basis_x, b = s->mpls_basis_y;
        const f32 c = std::cos(sVuelco), d = std::sin(sVuelco);
        pon(s->mpls_basis_x, a.x * c + b.x * d, a.y * c + b.y * d, a.z * c + b.z * d);
        pon(s->mpls_basis_y, b.x * c - a.x * d, b.y * c - a.y * d, b.z * c - a.z * d);
    }
    // how fast it turns, in turns for each second (the sword swings over 2): what it has moved since the step before
    if (swImagenes != sLeida) {
        const Vec &z = s->mpls_basis_z;
        sGiro.x = -(z.y - sApunta.y) * 30 / 6.2831853f;
        sGiro.y = (z.x - sApunta.x) * 30 / 6.2831853f;
        sApunta = z;
        sLeida = swImagenes;
    }
    s->mpls_rot = sGiro;
    return 1;
}
s32 swMando3(s32 chan, KPADStatus *s, s32 n) { return swMando(chan, s, n, 0); }
void swUnificado(s32, u8 *s, int n) { memset(s, 0, n * sizeof(KPADUnifiedWpadStatus)); }
void swConecta(u32 chan, KPADConnectCallback f) { if (chan == 0 && f) f(0, 0); }
s32 sw32() { return 32; }
s32 swMpls(s32 chan) { return chan == 0 ? WPAD_DEV_MODE_MPLS_PT_FS : 0; }
f32 swMenosUno() { return -1.0f; }
f32 swCero() { return 0.0f; }
s32 swTipo(s32 chan, u32 *tipo) { if (tipo) *tipo = chan == 0 ? WPAD_DEV_MPLS_PT_FS : WPAD_DEV_NOT_FOUND; return chan == 0 ? 0 : -1; }
s32 swInfo(s32 chan, WPADInfo *info, WPADCallback *f) { memset(info, 0, sizeof *info); info->battery = 4; if (f) f(chan, 0); return 0; }
s32 swAltavoz(s32 chan, u32, WPADCallback *f) { if (f) f(chan, 0); return 0; }
}
