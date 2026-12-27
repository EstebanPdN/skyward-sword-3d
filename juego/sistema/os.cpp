// Threads, mutexes, message queues, alarms and the clock the game expects (rvl/OS), on libctru.
// The Wii guards short sections by turning interrupts off. Here that is one lock for the whole program,
// which a thread lets go of while it sleeps.
#include "rvl/OS.h"
#include "nucleo.h"
#include <string.h>
#include <time.h>

extern OSThread MAIN_THREAD; // d_main.cpp
namespace {
// What the console keeps for each thread; it lives in the part of OSThread where the Wii saves its registers.
struct Hilo { nucleo::Aviso aviso; nucleo::Id id; OSThreadFunc func; void *arg; int nucleo; };
inline Hilo &de(OSThread *t) { return *(Hilo *)&t->context; }

nucleo::Cerrojo cerrojo;
OSThread *volatile dueno; // who holds the lock
OSThread ajenos[10];      // threads the game did not create: the one that starts it, and those that draw
int nAjenos;
__thread OSThread *yo;

inline OSThread *actual() {
    if (!yo) {
        const int i = __atomic_fetch_add(&nAjenos, 1, __ATOMIC_SEQ_CST); yo = &ajenos[i < 10 ? i : 9];
        yo->state = OS_THREAD_STATE_RUNNING; yo->priority = yo->base = 16;
        nucleo::prepara(de(yo).aviso);
    }
    return yo;
}
// When the program ends, this is where each thread of the game does: it holds nothing of ours here.
inline void cierra() { if (nucleo::cerrando && nucleo::delJuego()) nucleo::sal(); nucleo::coge(cerrojo); dueno = actual(); }
inline void abre() { dueno = 0; nucleo::suelta(cerrojo); }
struct Seccion { // leaves the lock as it found it
    BOOL antes;
    Seccion() : antes(OSDisableInterrupts()) {}
    ~Seccion() { OSRestoreInterrupts(antes); }
};

void mete(OSThreadQueue *q, OSThread *t) { // most urgent first
    OSThread *s = q->head;
    while (s && s->priority <= t->priority) s = s->next;
    t->queue = q; t->next = s; t->prev = s ? s->prev : q->tail;
    (t->prev ? t->prev->next : q->head) = t;
    (s ? s->prev : q->tail) = t;
}
void saca(OSThread *t) {
    OSThreadQueue *q = t->queue;
    if (!q) return;
    (t->prev ? t->prev->next : q->head) = t->next;
    (t->next ? t->next->prev : q->tail) = t->prev;
    t->queue = 0; t->next = t->prev = 0;
}
// With the lock held: lets go of it, waits to be woken and takes it again.
void duerme() {
    OSThread *t = actual();
    abre();
    nucleo::espera(de(t).aviso);
    cierra();
    t->state = OS_THREAD_STATE_RUNNING;
}
void despierta(OSThread *t) { saca(t); t->state = OS_THREAD_STATE_READY; nucleo::avisa(de(t).aviso); }

void acaba(OSThread *t, void *val) {
    t->val = (u32)val;
    t->state = t->flags & OS_THREAD_DETACHED ? OS_THREAD_STATE_EXITED : OS_THREAD_STATE_MORIBUND;
    while (t->mutexQueue.head) { t->mutexQueue.head->lock = 1; OSUnlockMutex(t->mutexQueue.head); }
    OSWakeupThread(&t->joinQueue);
}
void empieza(void *p) {
    OSThread *t = (OSThread *)p;
    yo = t; nucleo::soy((void *)de(t).func, t == &MAIN_THREAD);
    t->state = OS_THREAD_STATE_RUNNING;
    void *val = de(t).func(de(t).arg);
    Seccion s;
    acaba(t, val);
}
} // namespace

extern "C" {

// ---- Interrupts: the lock ----

BOOL OSDisableInterrupts(void) { if (dueno == actual()) return FALSE; cierra(); return TRUE; }
BOOL OSEnableInterrupts(void) { const BOOL antes = dueno != actual(); if (!antes) abre(); return antes; }
void swSueltaCerrojo(void) { if (yo && dueno == yo) abre(); } // a thread that failed lets the others end
BOOL OSRestoreInterrupts(BOOL antes) { return antes ? OSEnableInterrupts() : !OSDisableInterrupts() ? FALSE : TRUE; }
s32 OSDisableScheduler(void) { OSDisableInterrupts(); return 0; }
s32 OSEnableScheduler(void) { OSEnableInterrupts(); return 0; }

// ---- Threads ----

OSThread *OSGetCurrentThread(void) { return actual(); }
void OSInitThreadQueue(OSThreadQueue *q) { q->head = q->tail = 0; }
BOOL OSIsThreadTerminated(OSThread *t) { return t->state == OS_THREAD_STATE_MORIBUND || t->state == OS_THREAD_STATE_EXITED; }

BOOL OSCreateThread(OSThread *t, OSThreadFunc func, void *arg, void *pila, u32 tam, s32 prio, u16 flags) {
    memset(t, 0, sizeof *t);
    t->state = OS_THREAD_STATE_READY; t->flags = flags; t->suspend = 1;
    t->priority = t->base = prio;
    t->stackBegin = pila; t->stackEnd = (u8 *)pila - tam;
    de(t).func = func; de(t).arg = arg; de(t).nucleo = -2;
    nucleo::prepara(de(t).aviso);
    return TRUE; // it starts at the first OSResumeThread
}
void swNucleo(OSThread *t, int n) { de(t).nucleo = n; }
s32 OSResumeThread(OSThread *t) {
    Seccion s;
    const s32 antes = t->suspend;
    if (antes <= 0) return antes;
    if (--t->suspend == 0) {
        if (!de(t).id) de(t).id = nucleo::lanza(empieza, t, (u8 *)t->stackBegin - (u8 *)t->stackEnd, t->priority, de(t).nucleo);
        else if (t->state == OS_THREAD_STATE_READY) nucleo::avisa(de(t).aviso);
    }
    return antes;
}
// A thread can only stop itself: the console does not let one stop another. For the rest it is only counted.
s32 OSSuspendThread(OSThread *t) {
    Seccion s;
    const s32 antes = t->suspend++;
    if (t == actual()) while (t->suspend > 0) { t->state = OS_THREAD_STATE_READY; duerme(); }
    return antes;
}
void OSSleepThread(OSThreadQueue *q) {
    Seccion s;
    OSThread *t = actual();
    t->state = OS_THREAD_STATE_SLEEPING;
    mete(q, t);
    while (t->queue) duerme();
    t->state = OS_THREAD_STATE_RUNNING;
}
void OSWakeupThread(OSThreadQueue *q) { Seccion s; while (q->head) despierta(q->head); }
void OSYieldThread(void) { nucleo::cede(); }
void OSExitThread(OSThread *t) { { Seccion s; acaba(actual(), t); } nucleo::sal(); }
void OSDetachThread(OSThread *t) { Seccion s; t->flags |= OS_THREAD_DETACHED; if (t->state == OS_THREAD_STATE_MORIBUND) t->state = OS_THREAD_STATE_EXITED; OSWakeupThread(&t->joinQueue); }
void OSCancelThread(OSThread *t) { if (t == actual()) OSExitThread(0); Seccion s; saca(t); acaba(t, (void *)-1); }
BOOL OSJoinThread(OSThread *t, void *val) {
    Seccion s;
    while (!(t->flags & OS_THREAD_DETACHED) && !OSIsThreadTerminated(t)) OSSleepThread(&t->joinQueue);
    if (t->state != OS_THREAD_STATE_MORIBUND) return FALSE;
    if (val) *(u32 *)val = t->val;
    t->state = OS_THREAD_STATE_EXITED;
    return TRUE;
}
OSPriority OSGetThreadPriority(OSThread *t) { return t->base; }
BOOL OSSetThreadPriority(OSThread *t, s32 prio) {
    if (prio < 0 || prio > 31) return FALSE;
    Seccion s;
    t->priority = t->base = prio;
    if (OSThreadQueue *q = t->queue) { saca(t); mete(q, t); }
    if (de(t).id) nucleo::prioridad(de(t).id, prio);
    return TRUE;
}
OSSwitchThreadCallback OSSetSwitchThreadCallback(OSSwitchThreadCallback) { return 0; }
void OSClearStack(u8) {}
void OSSleepTicks(s64 ticks) { nucleo::duermeNs(ticks * 8000 / 486); }

// ---- Mutexes ----

void OSInitMutex(OSMutex *m) { memset(m, 0, sizeof *m); }
static void entregaMutex(OSMutex *m, OSThread *t) {
    m->thread = t; m->lock = 1;
    m->prev = t->mutexQueue.tail; m->next = 0;
    (m->prev ? m->prev->next : t->mutexQueue.head) = m; t->mutexQueue.tail = m;
}
BOOL OSTryLockMutex(OSMutex *m) {
    Seccion s;
    OSThread *t = actual();
    if (m->thread && m->thread != t) return FALSE;
    if (!m->thread) entregaMutex(m, t);
    else ++m->lock;
    return TRUE;
}
void OSLockMutex(OSMutex *m) {
    Seccion s;
    while (!OSTryLockMutex(m)) {
        OSSleepThread(&m->queue);
        if (m->thread == actual()) return; // Ownership already passed, not a recursive lock.
    }
}
void OSUnlockMutex(OSMutex *m) {
    Seccion s;
    OSThread *t = m->thread;
    if (!t || --m->lock > 0) return;
    (m->prev ? m->prev->next : t->mutexQueue.head) = m->next;
    (m->next ? m->next->prev : t->mutexQueue.tail) = m->prev;
    m->thread = 0; m->lock = 0;
    // Hand off while still inside the critical section. Otherwise a busy
    // sound thread can reacquire the lock before the woken game runs.
    if (OSThread *next = m->queue.head) {
        entregaMutex(m, next);
        despierta(next);
    }
}

// ---- Message queues ----

void OSInitMessageQueue(OSMessageQueue *q, OSMessage *buffer, s32 capacity) { memset(q, 0, sizeof *q); q->buffer = buffer; q->capacity = capacity; }
static BOOL pon(OSMessageQueue *q, OSMessage m, u32 flags, bool delante) {
    Seccion s;
    while (q->size >= q->capacity) { if (!(flags & OS_MESSAGE_FLAG_PERSISTENT)) return FALSE; OSSleepThread(&q->sendQueue); }
    if (delante) q->front = (q->front + q->capacity - 1) % q->capacity;
    q->buffer[delante ? q->front : (q->front + q->size) % q->capacity] = m;
    ++q->size;
    OSWakeupThread(&q->recvQueue);
    return TRUE;
}
BOOL OSSendMessage(OSMessageQueue *q, OSMessage m, u32 flags) { return pon(q, m, flags, false); }
BOOL OSJamMessage(OSMessageQueue *q, OSMessage m, u32 flags) { return pon(q, m, flags, true); }
BOOL OSReceiveMessage(OSMessageQueue *q, OSMessage *m, u32 flags) {
    Seccion s;
    while (!q->size) { if (!(flags & OS_MESSAGE_FLAG_PERSISTENT)) return FALSE; OSSleepThread(&q->recvQueue); }
    if (m) *m = q->buffer[q->front];
    q->front = (q->front + 1) % q->capacity; --q->size;
    OSWakeupThread(&q->sendQueue);
    return TRUE;
}

// ---- Clock ---- (60.75 MHz, as on the Wii)

OSTime __OSGetSystemTime(void) {
    const u64 t = nucleo::pulsos(), f = nucleo::kPulsos;
    return OSTime(t / f * 60750000u + t % f * 60750000u / f);
}
static OSTime alArrancar() { // the console's date, counted from the year 2000
    static OSTime t;
    if (!t) t = OSTime(time(0) - 946684800) * 60750000 - __OSGetSystemTime();
    return t;
}
OSTime OSGetTime(void) { return alArrancar() + __OSGetSystemTime(); }
OSTime __OSTimeToSystemTime(OSTime t) { return t - alArrancar(); }
OSTick OSGetTick(void) { return OSTick(__OSGetSystemTime()); }

// ---- Alarms ---- (a thread of ours that sleeps until the next one)

static OSAlarm *alarmas;
static OSThread vigia;
static u8 pilaVigia[0x2000] __attribute__((aligned(8)));
static void *vigila(void *) {
    OSDisableInterrupts();
    for (;;) {
        OSAlarm *a = alarmas;
        const OSTime falta = a ? a->end - __OSGetSystemTime() : OSTime(60750000);
        if (a && falta <= 0) {
            OSAlarmHandler h = a->handler;
            alarmas = a->next; if (alarmas) alarmas->prev = 0;
            a->handler = 0;
            if (a->period) { const OSTime s = __OSGetSystemTime(); OSTime f = a->end; do f += a->period; while (f <= s); OSSetAlarm(a, f - s, h); a->end = f; }
            if (h) h(a, 0);
            continue;
        }
        abre();
        nucleo::esperaNs(de(&vigia).aviso, falta * 8000 / 486);
        cierra();
    }
    return 0;
}
void OSCreateAlarm(OSAlarm *a) { memset(a, 0, sizeof *a); }
void OSCancelAlarm(OSAlarm *a) {
    Seccion s;
    if (a->handler) { (a->prev ? a->prev->next : alarmas) = a->next; if (a->next) a->next->prev = a->prev; }
    a->handler = 0; a->period = 0; a->next = a->prev = 0;
}
void OSSetAlarm(OSAlarm *a, s64 tick, OSAlarmHandler handler) {
    Seccion s;
    a->end = __OSGetSystemTime() + tick; a->handler = handler;
    OSAlarm *antes = 0, *sig = alarmas;
    while (sig && sig->end <= a->end) { antes = sig; sig = sig->next; }
    a->prev = antes; a->next = sig;
    (antes ? antes->next : alarmas) = a;
    if (sig) sig->prev = a;
    if (!vigia.stackBegin) { OSCreateThread(&vigia, vigila, 0, pilaVigia + sizeof pilaVigia, sizeof pilaVigia, 0, OS_THREAD_DETACHED); OSResumeThread(&vigia); }
    else if (alarmas == a) nucleo::avisa(de(&vigia).aviso);
}
void OSSetPeriodicAlarm(OSAlarm *a, s64 tick, s64 period, OSAlarmHandler handler) {
    Seccion s;
    const OSTime ahora = __OSGetSystemTime();
    OSTime primera = __OSTimeToSystemTime(tick); // the start is a date, not a wait
    if (primera <= ahora) primera += ((ahora - primera) / period + 1) * period;
    a->period = period;
    OSSetAlarm(a, primera - ahora, handler);
}
void OSSetAlarmTag(OSAlarm *a, u32 tag) { a->tag = tag; }
void OSSetAlarmUserData(OSAlarm *a, void *p) { a->userData = p; }
void *OSGetAlarmUserData(const OSAlarm *a) { return a->userData; }

// ---- Start ----

// What the Wii leaves written in low memory before the game starts.
void swIniciaSistema(void) {
    OS_BUS_CLOCK_SPEED = 243000000; OS_CPU_CLOCK_SPEED = 729000000;
    actual();
    __OSGetSystemTime();
}

} // extern "C"
