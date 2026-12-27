// The remote, the nunchuk and MotionPlus (rvl/KPAD, rvl/WPAD) out of the console's buttons, sticks and touch screen.
// Who plays has the controls of manos.cpp. A test (teclas.txt, prueba.txt) has the plain table below instead: the remote
// points where the screen is touched, and its lists do not change when the controls do.
#include "manos.h"
#include "rvl/WPAD.h"
#include <string.h>
#include <math.h>
extern "C" { u32 swTeclas(); bool swToque(float *, float *), swHayPrueba(), swMandoRecorrido(u32 *, float *, float *, float *); extern volatile unsigned swPasos; }
namespace {
const struct { u32 aqui, wii; } kBotones[] = {
    {nucleo::kA, WPAD_BUTTON_A}, {nucleo::kR, WPAD_BUTTON_B}, {nucleo::kL, WPAD_BUTTON_FS_Z}, {nucleo::kZL, WPAD_BUTTON_FS_C},
    {nucleo::kStart, WPAD_BUTTON_PLUS}, {nucleo::kSelect, WPAD_BUTTON_MINUS}, {nucleo::kX, WPAD_BUTTON_1}, {nucleo::kY, WPAD_BUTTON_2},
    {nucleo::kArriba, WPAD_BUTTON_UP}, {nucleo::kAbajo, WPAD_BUTTON_DOWN}, {nucleo::kIzquierda, WPAD_BUTTON_LEFT}, {nucleo::kDerecha, WPAD_BUTTON_RIGHT}};
enum { kComoJugador = 0x0F800000 }; // in a test's buttons: 0x00800000, the player's controls; the four above, the C-stick right, left, up, down
u32 pulsados, paso = ~0u; f32 miraX, miraY, vuelco; Vec apunta = {0, 0, 1}; Manos manos; // apunta: where the remote pointed at the step before
const f32 kLado = 0x1200 * 3.14159265f / 32768; // from the middle of the picture to its side (dPad::ex_c)
inline void pon(Vec &v, f32 x, f32 y, f32 z) { v.x = x; v.y = y; v.z = z; }
void sencillo(const nucleo::Mando &m, Manos &h) { // a test's remote: held still, or moved from one touch to the next
    if (m.toca) miraX = m.tx, miraY = m.ty;
    h.wii = 0; for (const auto &b : kBotones) if (m.botones & b.aqui) h.wii |= b.wii;
    for (Vec &a : h.acel) pon(a, 0, -1, 0); pon(h.sacude, 0, -1, 0);
    const f32 x = -tanf(miraX * kLado), y = -tanf(miraY * kLado), l = 1 / sqrtf(1 + x * x + y * y), n = 1 / sqrtf(1 + x * x);
    pon(h.z, x * l, y * l, l); pon(h.x, n, 0, -x * n); // z is where it points, x stays level, y = z by x
    pon(h.y, -y * l * x * n, l * n + x * l * x * n, -y * l * n);
    if (vuelco != 0) { // rolled to the right: x and y turn around z
        const Vec a = h.x, c = h.y; const f32 co = cosf(vuelco), se = sinf(vuelco);
        pon(h.x, a.x * co + c.x * se, a.y * co + c.y * se, a.z * co + c.z * se); pon(h.y, c.x * co - a.x * se, c.y * co - a.y * se, c.z * co - a.z * se);
    }
    pon(h.gira, -(h.z.y - apunta.y) * 30 / 6.2831853f, (h.z.x - apunta.x) * 30 / 6.2831853f, 0); // turns in a second: the sword swings over 2
}
s32 lee(s32 chan, KPADStatus *s, s32 n, s32 *res) {
    if (res) *res = chan == 0 ? WPAD_ERR_OK : WPAD_ERR_NO_CONTROLLER;
    if (chan != 0 || n < 1) return 0;
    // Varias consultas KPAD del mismo paso comparten la misma muestra.
    static nucleo::Mando muestra;
    if (swPasos != paso) nucleo::leeMando(muestra);
    nucleo::Mando m = muestra; const u32 t = swTeclas(); m.botones |= t & 0xFFFF; if (swToque(&m.tx, &m.ty)) m.toca = true;
    u32 b = t; f32 tx, ty; if (swMandoRecorrido(&b, &tx, &ty, &vuelco)) { // a test tour: nothing of the console's own. Its stick is four more bits
        memset(&m, 0, sizeof m); m.botones = b & 0xFFFF; if (tx != 999) m.toca = true, m.tx = tx, m.ty = ty;
        m.x = b >> 28 & 1 ? 1 : b >> 29 & 1 ? -1 : 0; m.y = b >> 30 & 1 ? 1 : b >> 31 ? -1 : 0;
    }
    if (b & kComoJugador) m.cx = b >> 24 & 1 ? 1 : b >> 25 & 1 ? -1 : 0, m.cy = b >> 26 & 1 ? 1 : b >> 27 & 1 ? -1 : 0;
    if (swPasos != paso) { // the hands move once for each step, however often they are asked for
        if (swHayPrueba() && !(b & kComoJugador)) sencillo(m, manos); else swManos(m, manos);
        apunta = manos.z; paso = swPasos;
    }
    const u32 hold = manos.wii;
    memset(s, 0, sizeof *s);
    s->hold = hold; s->trig = hold & ~pulsados; s->release = pulsados & ~hold; pulsados = hold;
    s->acc_vertical.x = 1.0f; s->horizon.x = 1.0f; s->dist = 1.5f;
    s->pos.x = m.tx; s->pos.y = m.ty; s->dpd_valid_fg = m.toca ? 2 : 0;
    s->dev_type = WPAD_DEV_MPLS_PT_FS; s->data_format = WPAD_FMT_MOTION_PLUS; s->wpad_err = WPAD_ERR_OK;
    s->ex_status.fs.stick.x = m.x; s->ex_status.fs.stick.y = m.y;
    s->ex_status.fs.acc = manos.sacude; s->ex_status.fs.acc_value = sqrtf(manos.sacude.x * manos.sacude.x + manos.sacude.y * manos.sacude.y + manos.sacude.z * manos.sacude.z);
    s->mpls_basis_x = manos.x; s->mpls_basis_y = manos.y; s->mpls_basis_z = manos.z; s->mpls_rot = manos.gira;
    const s32 hay = n < Manos::kMuestras ? n : Manos::kMuestras;
    for (s32 i = hay - 1; i >= 0; --i) { // the game keeps the last 120 pulls, to look for a stab or a shake in them
        if (i) s[i] = s[0];
        const Vec &a = manos.acel[i]; s[i].acc = a; s[i].acc_value = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
    }
    return hay;
}
} // namespace
extern "C" {
void swMandoRecto() { miraX = miraY = vuelco = 0; pon(apunta, 0, 0, 1); swManosQuietas(); } // a test's scene begins with it held straight
void KPADInitEx(void *, u32) {}
s32 KPADRead(s32 chan, KPADStatus *s, s32 n) { return lee(chan, s, n, 0); }
s32 KPADReadEx(s32 chan, UNKTYPE *s, s32 n, s32 *res) { return lee(chan, (KPADStatus *)s, n, res); }
void KPADGetUnifiedWpadStatus(s32, KPADUnifiedWpadStatus *s, int n) { memset(s, 0, n * sizeof *s); }
void KPADSetConnectCallback(u32 chan, KPADConnectCallback f) { if (chan == 0 && f) f(0, WPAD_ERR_OK); }
void KPADSetControlMplsCallback(s32, KPADConnectCallback) {}
s32 KPADGetMplsWorkSize() { return 32; }
s32 KPADGetMplsStatus(s32 chan) { return chan == 0 ? WPAD_DEV_MODE_MPLS_PT_FS : 0; }
f32 KPADIsEnableMplsDpdRevise(s32) { return -1.0f; } // what a real one answers when it is off
f32 KPADWorkMplsCalibration(s32) { return 0.0f; } // what is left to do
#define NADA(f, ...) void f(__VA_ARGS__) {}
NADA(KPADSetPosParam, s32, f32, f32) NADA(KPADSetHoriParam, s32, f32, f32) NADA(KPADSetDistParam, s32, f32, f32) NADA(KPADSetAccParam, s32, f32, f32)
NADA(KPADSetBtnRepeat, s32, f32, f32) NADA(KPADSetReviseMode, s32, s32) NADA(KPADEnableMpls, s32, s32) NADA(KPADDisableMpls, s32) NADA(KPADResetMpls, s32)
NADA(KPADStartMplsCalibration, s32) NADA(KPADStopMplsCalibration, s32) NADA(KPADSetMplsWorkarea, void *) NADA(KPADDisableMplsZeroPlay, s32) NADA(KPADSetMplsZeroPlayParam, s32, f32)
NADA(KPADSetMplsZeroDriftMode, s32, s32) NADA(KPADEnableMplsDirRevise, s32) NADA(KPADDisableMplsDirRevise, s32) NADA(KPADSetMplsDirReviseParam, s32, f32) NADA(KPADSetMplsDirReviseBase, s32, Vec *)
NADA(KPADEnableMplsAccRevise, s32) NADA(KPADDisableMplsAccRevise, s32) NADA(KPADSetMplsAccReviseParam, s32, f32, f32) NADA(KPADEnableMplsDpdRevise, s32) NADA(KPADDisableMplsDpdRevise, s32) NADA(KPADSetMplsDpdReviseParam, s32, f32)

WPADResult WPADProbe(WPADChannel chan, WPADDeviceType *tipo) { if (tipo) *tipo = chan == 0 ? WPAD_DEV_MPLS_PT_FS : WPAD_DEV_NOT_FOUND; return chan == 0 ? WPAD_ERR_OK : WPAD_ERR_NO_CONTROLLER; }
u32 WPADGetWorkMemorySize(void) { return 32; }
u8 WPADGetRadioSensitivity(WPADChannel) { return 100; }
u8 WPADGetSpeakerVolume(void) { return 0; }
BOOL WPADCanSendStreamData(WPADChannel) { return FALSE; } // the remote's speaker: there is none
WPADResult WPADSendStreamData(WPADChannel, void *, u16) { return WPAD_ERR_NO_CONTROLLER; }
WPADResult WPADControlSpeaker(WPADChannel chan, WPADSpeakerCommand, WPADCallback *f) { if (f) f(chan, WPAD_ERR_OK); return WPAD_ERR_OK; }
WPADResult WPADGetInfoAsync(WPADChannel chan, WPADInfo *info, WPADCallback *f) { memset(info, 0, sizeof *info); info->battery = 4; if (f) f(chan, WPAD_ERR_OK); return WPAD_ERR_OK; }
void WPADControlMotor(WPADChannel, WPADMotorCommand) {}
NADA(WPADRegisterAllocator, WPADAllocFunc *, WPADFreeFunc *) NADA(WPADDisconnect, WPADChannel) NADA(WPADSetAutoSleepTime, int) NADA(WPADResetAutoSleepTimeCount, WPADChannel) NADA(WPADSetAcceptConnection, int)
}
