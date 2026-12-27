// The button controls, after those of Skyward Sword HD: the C-stick is the sword. The game itself tells a slash from a
// stab, a throw or a shield bash, out of how a hand moves the remote; so here a remote only has to be moved as a hand would.
//   Touch     drag to aim, swipe to swing in eight directions. In menus it only points.
//   C-stick   flicked, a slash that way; held, the sword stays there (up: raised to the sky). While a menu or a sight is
//             on the screen, it moves the pointer, and so does the touch screen; in a ring of items it chooses
//   Y  stab       R  shield, bash, roll; with the C-stick, the spin       L  target       X  look, dowse
//   B, ZR  item   A  action   ZL  pouch   START  map   SELECT  gear   cross  its own; its sides also help
//   Circle Pad    walks; it leans the bird, the cart, the beetle and Link under water
#define private public
#define protected public
#include "d/a/d_a_player.h"
#include "d/d_base.h"
#include "d/d_cs_game.h"
#include "d/d_pad.h"
#include "d/d_pad_nav.h"
#include "d/d_sc_title.h"
#undef private
#undef protected
#include "manos.h"
#include <math.h>
#include <string.h>
namespace {
using namespace nucleo;
const f32 kGrado = 3.14159265f / 180;
struct Postura { f32 lado, alto, vuelco; } pose; // to the right, up, rolled to the right
Vec ejeX = {1, 0, 0}, ejeY = {0, 1, 0}, ejeZ = {0, 0, 1};
u32 antes; f32 cxAntes, cyAntes;                 // the step before: buttons, C-stick
int tajo = -1, aguarda, centrado; f32 tajoX, tajoY; bool gastado; // a slash: its step, its direction
int alza; f32 miraX, miraY, giraX, giraY; Vec centro; // what is carried: up or down. The pointer: by the stick, by turning the console, and where it is straight ahead
bool rueda, enRueda; f32 ruedaX, ruedaY;         // a ring of items is open; where it points

inline void pon(Vec &v, f32 x, f32 y, f32 z) { v.x = x; v.y = y; v.z = z; }
inline f32 limita(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }
inline void acerca(f32 &v, f32 a, f32 paso) { v = v < a - paso ? v + paso : v > a + paso ? v - paso : a; }
void acerca(const Postura &a, f32 grados) { const f32 p = grados * kGrado; acerca(pose.lado, a.lado, p); acerca(pose.alto, a.alto, p); acerca(pose.vuelco, a.vuelco, p); }
void ejes() { // z where it points; x stays level, then both roll around z
    const f32 sl = sinf(pose.lado), cl = cosf(pose.lado), sa = sinf(pose.alto), ca = cosf(pose.alto), sv = sinf(pose.vuelco), cv = cosf(pose.vuelco);
    pon(ejeZ, -sl * ca, sa, cl * ca); const Vec y = {sa * sl, ca, -sa * cl};
    pon(ejeX, cl * cv + y.x * sv, y.y * sv, sl * cv + y.z * sv); pon(ejeY, y.x * cv - cl * sv, y.y * cv, y.z * cv - sl * sv);
}
void giraMundo(f32 lado, f32 alto, f32 vuelco) { // turned from where it is, seen from the front
    for (Vec *v : {&ejeX, &ejeY, &ejeZ}) {
        f32 s = sinf(lado), c = cosf(lado); *v = {v->x * c - v->z * s, v->y, v->z * c + v->x * s};
        s = sinf(alto); c = cosf(alto); *v = {v->x, v->y * c + v->z * s, v->z * c - v->y * s};
        s = sinf(vuelco); c = cosf(vuelco); *v = {v->x * c - v->y * s, v->y * c + v->x * s, v->z};
    }
}
void empieza(f32 x, f32 y) { // drawn back first, unless it already is
    tajoX = x; tajoY = y; tajo = pose.lado * x + pose.alto * y < -40 * kGrado ? 1 : 0;
}
// What the C-stick does with a sword, a net or a whip. True: this step turns the remote for the game to see
bool espada(const Mando &m, int accion) {
    const f32 cx = m.cx, cy = m.cy;
    const bool tactil = m.toca || m.corte.hay();
    if (tactil) {
        aguarda = 0; centrado = 99; gastado = true;
        if (m.corte.hay() && accion != 0x86) {
            // Igual que la palanca C, pero la direccion la da el desplazamiento.
            const f32 a = roundf(atan2f(m.corte.y, m.corte.x) / (45 * kGrado)) * 45 * kGrado;
            empieza(cosf(a), sinf(a));
        }
    } else {
        // Reservar la deteccion de impulsos de la C para la palanca fisica.
        const f32 largo = sqrtf(cx * cx + cy * cy), previo = sqrtf(cxAntes * cxAntes + cyAntes * cyAntes);
        if (largo < 0.35f) { if (aguarda) aguarda = 0, empieza(0, 1); centrado = 0; gastado = false; } else if (centrado < 99) ++centrado;
        const bool cruza = largo > 0.75f && previo > 0.75f && cx * cxAntes + cy * cyAntes < -0.5f * largo * previo; // from side to side at once
        if (largo > 0.75f && (cruza || (!gastado && centrado <= 3))) {
            const f32 a = roundf(atan2f(cy, cx) / (45 * kGrado)) * 45 * kGrado; gastado = true;
            if (sinf(a) > 0.9f) aguarda = 4; else aguarda = 0, empieza(cosf(a), sinf(a)); // up: let go of at once it is a slash, held it raises the sword
        } else if (largo > 0.35f && centrado > 3) gastado = true;
        if (aguarda) --aguarda;
    }
    if (tajo >= 0) { // forty degrees each step, over the two turns a second of a swing
        const f32 a = (40 * tajo - 45) * kGrado; pose = {tajoX * a, tajoY * a, 0};
        const bool cuenta = tajo > 0; if (++tajo > 3) tajo = -1;
        return cuenta;
    }
    if (accion == 0x86) acerca({0, 0, (m.toca ? m.tx : cx) * 90 * kGrado}, 15);
    else if (m.toca) {
        // Orientar sin producir velocidad angular de ataque. Mantener arriba carga la espada.
        if (m.ty < -0.75f && fabsf(m.tx) < 0.35f) acerca({0, 90 * kGrado, 0}, 22);
        else acerca({m.tx * 70 * kGrado, -m.ty * 70 * kGrado, 0}, 15);
    }
    else if (cy > 0.75f && fabsf(cx) < 0.35f) acerca({0, 90 * kGrado, 0}, 22); // to the sky, and steady
    else acerca({cx * 70 * kGrado, cy * 70 * kGrado, 0}, cx * cx + cy * cy < 0.35f * 0.35f ? 10 : 15);
    return false;
}
// Things carried: the C-stick held up lifts them to throw, down lowers them to roll, and letting go does it
f32 carga(f32 cy, bool puede) {
    if (fabsf(cy) > 0.6f) alza = cy > 0 ? 20 : -20;
    acerca({0, alza ? alza > 0 ? 60 * kGrado : -60 * kGrado : 0, 0}, 20);
    if (!alza || fabsf(cy) > 0.35f) return 0;
    if (puede) { const f32 g = alza > 0 ? 4 : -4; alza = 0; return g; }
    alza += alza > 0 ? -1 : 1; return 0; // not there yet: a few steps more
}
// Inside the square that the game takes for the screen. In a menu it stays where it is left. A sight turns Link while it is
// near a side, so there letting go of the stick has to stop him: looking around it goes back to the middle, aiming only
// back to where it does not turn him, so that the aim stays
void puntero(const Mando &m, const dPad::ex_c &ex, int tipo) {
    const Vec &z = ex.field_0x8C; if (z.x != centro.x || z.y != centro.y || z.z != centro.z) centro = z, miraX = miraY = giraX = giraY = 0; // it was centred
    if (tipo == dCsGame_c::CS_PLAYERCAM || tipo == dCsGame_c::CS_DOWSING) acerca(miraX, m.cx, 0.2f), acerca(miraY, -m.cy, 0.2f);
    else {
        const f32 v = 0.02f + 0.05f * (m.cx * m.cx + m.cy * m.cy); miraX = limita(miraX + m.cx * v, -1, 1); miraY = limita(miraY - m.cy * v, -1, 1);
        if (tipo >= dCsGame_c::CS_BOW) { if (!m.cx && fabsf(miraX) > 0.38f) acerca(miraX, miraX > 0 ? 0.38f : -0.38f, 0.12f); if (!m.cy && fabsf(miraY) > 0.38f) acerca(miraY, miraY > 0 ? 0.38f : -0.38f, 0.12f); }
    }
    if (m.toca) miraX = m.tx, miraY = m.ty, giraX = giraY = 0;
    const f32 lado = s16(ex.field_0x70) * 3.14159265f / 32768;
    if (!m.toca && tipo >= dCsGame_c::CS_BOW && lado != 0) giraX = limita(giraX + m.lado / lado, -1 - miraX, 1 - miraX), giraY = limita(giraY - m.alto / lado, -1 - miraY, 1 - miraY); else giraX = giraY = 0;
    const f32 a = -tanf((miraX + giraX) * lado), b = -tanf((miraY + giraY) * lado);
    const Vec &X = ex.field_0x74, &Y = ex.field_0x80; const Vec p = {X.x * a + Y.x * b + z.x, X.y * a + Y.y * b + z.y, X.z * a + Y.z * b + z.z};
    const f32 norma = p.x * p.x + p.y * p.y + p.z * p.z;
    if (norma < 0.0001f) { pose = {}; return; }
    const f32 n = 1 / sqrtf(norma); pose = {atan2f(-p.x, p.z), asinf(limita(p.y * n, -1, 1)), 0};
}
} // namespace

extern "C" void swRueda() { rueda = true; } // d_a_player.cpp: it looks at how far the remote leans, eleven degrees over straight ahead
void swManosQuietas() { antes = 0; cxAntes = cyAntes = 0; pose = {0, 0, 0}; tajo = -1; aguarda = centrado = alza = 0; gastado = false; miraX = miraY = giraX = giraY = 0; rueda = enRueda = false; ejes(); }
void swManos(const Mando &m, Manos &s) {
    const struct { u32 aqui, wii; } kBotones[] = {
        {kA, WPAD_BUTTON_A}, {kB | kZR, WPAD_BUTTON_B}, {kX, WPAD_BUTTON_FS_C}, {kL, WPAD_BUTTON_FS_Z}, {kZL, WPAD_BUTTON_MINUS}, {kStart, WPAD_BUTTON_PLUS},
        {kSelect, WPAD_BUTTON_1}, {kArriba, WPAD_BUTTON_UP}, {kAbajo, WPAD_BUTTON_DOWN}, {kIzquierda, WPAD_BUTTON_LEFT}, {kDerecha, WPAD_BUTTON_RIGHT}};
    s.wii = 0; for (const auto &b : kBotones) if (m.botones & b.aqui) s.wii |= b.wii;
    for (Vec &a : s.acel) pon(a, 0, -1, 0); pon(s.sacude, 0, -1, 0); pon(s.gira, 0, 0, 0); // at rest
    const u32 nuevos = m.botones & ~antes; const Vec z = ejeZ;
    const dAcPy_c *const link = dAcPy_c::GetLink(); const dCsGame_c *const cs = dCsGame_c::GetInstance(); const dPad::ex_c &ex = dPad::ex_c::m_ex[0];
    const int accion = link ? link->mCurrentAction : 0; dAcObjBase_c *const lleva = link ? const_cast<dAcPy_c *>(link)->mCarriedActorRef.get() : nullptr;
    bool cuenta = false, sacude = nuevos & kR, menu = false; f32 empuja = 0;
    const f32 manoX = m.toca ? m.tx : m.cx, manoY = m.toca ? -m.ty : m.cy;
    const bool enMenu = !link || dScTitle_c::sInstance || dBase_c::s_ExecuteControlFlags;
    const bool abierta = rueda; rueda = false; bool conEspada = false;
    if (abierta) { // it stays where the stick was left: the same thumb can then let go of the button
        if (!enRueda) ruedaX = ruedaY = 0;
        const f32 x = manoX, y = manoY, n = sqrtf(x * x + y * y); if (n > 0.5f) ruedaX = x / n, ruedaY = y / n;
        acerca({ruedaX * 32 * kGrado, (ruedaY * 32 + 11) * kGrado, 0}, 25); ejes(); menu = true;
    } else if (ex.field_0x22CE) giraMundo(manoX * 6 * kGrado, manoY * 6 * kGrado, m.x * 6 * kGrado); // the key of a boss's door, held in the hand
    else if (enMenu || (cs && cs->isCursorActive() && cs->mCursorType != dCsGame_c::CS_NONE)) {
        const int tipo = !enMenu && cs ? cs->mCursorType : 0; menu = tipo < dCsGame_c::CS_BOW; puntero(m, ex, tipo); ejes();
        if (menu && (m.cx || m.cy || m.toca)) dPadNav::stopFSStickNav(); // the Circle Pad goes through a menu without the pointer, which would take four seconds to come back
    } else if (link->mRidingActorType == 2) { // the bird: thirty degrees is all it leans. A flick or R beats its wings
        const f32 x = m.toca ? manoX : m.x, y = m.toca ? manoY : m.y;
        acerca({0, y * (y > 0 ? 45 : 60) * kGrado, x * 40 * kGrado}, 12); ejes();
        if (m.corte.hay() || nuevos & kR || (m.cx * m.cx + m.cy * m.cy > 0.5f && cxAntes * cxAntes + cyAntes * cyAntes <= 0.5f)) s.gira.x = -4;
    } else if (link->mRidingActorType == 1 || link->getBeetleInFlight() || accion == 0x12 || accion == 0x13 || const_cast<dAcPy_c *>(link)->isSwimming()) {
        const f32 x = limita(m.x + manoX, -1, 1), y = limita(m.y + manoY, -1, 1);
        acerca({x * 30 * kGrado, y * 45 * kGrado, x * 50 * kGrado}, 12); ejes();
    } else if (link->mCurrentItem == 9) { // the harp: across the strings and back
        acerca({(m.toca || m.cx ? manoX : m.x) * 60 * kGrado, 0, 0}, 25); ejes(); cuenta = true;
    } else if (lleva && lleva->mProfileName != fProfile::ASURA_SWORD) {
        s.gira.x = carga(manoY, const_cast<dAcPy_c *>(link)->canThrowObject() || const_cast<dAcPy_c *>(link)->canRollObject()); ejes();
    } else {
        if (accion == 0x9B || const_cast<dAcPy_c *>(link)->isInEvent()) { // the sword in or out of its stone: pointed there, then a pull
            if (nuevos & kY || m.corte.hay() || fabsf(cyAntes) - fabsf(m.cy) > 0.5f) for (Vec &a : s.acel) a.z = 2; else acerca({0, manoY * 80 * kGrado, 0}, 20);
        } else if (nuevos & kY) { // a stab: straight ahead, drawn back and pushed (Girahim holding the sword: the other way)
            pose = {0, 0, 0}; tajo = -1; empuja = accion == 0xA9 ? -3 : 3;
            for (int i = 0; i < Manos::kMuestras; ++i) s.acel[i].z = i < Manos::kMuestras / 2 ? empuja : -empuja;
        } else {
            const bool ya = tajo < 0; conEspada = true; cuenta = espada(m, accion);
            if (ya && tajo >= 0 && m.botones & kR) sacude = true; // both hands at once: the spin
        }
        ejes();
    }
    enRueda = abierta; if (!conEspada) tajo = -1, aguarda = 0, centrado = 99, gastado = true; // a stick held since before is not a slash
    if (!menu && m.botones & (kIzquierda | kDerecha)) s.wii |= WPAD_BUTTON_2; // the help
    if (cuenta) pon(s.gira, -(ejeZ.y - z.y) * 30 / 6.2831853f, (ejeZ.x - z.x) * 30 / 6.2831853f, 0);
    if (cuenta) if (const f32 v = sqrtf(s.gira.x * s.gira.x + s.gira.y * s.gira.y); v > 0.5f) for (Vec &a : s.acel) a.y = -1 - limita(v * 0.7f, 0, 2.5f);
    if (sacude) pon(s.sacude, 0, -3, 0);
    s.x = ejeX; s.y = ejeY; s.z = ejeZ; antes = m.botones; cxAntes = m.cx; cyAntes = m.cy;
}
