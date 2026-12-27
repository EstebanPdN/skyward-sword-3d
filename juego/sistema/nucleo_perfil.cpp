// Where the time of the game's own thread goes, function by function (objetos.py -p, enlaza.py -p; perfil.py reads the file).
// Every function compiled with -pg calls __gnu_mcount_nc at its start, and the hooks below keep a list of the functions the
// thread is in. A second thread on the third core reads that list five thousand times a second. From the Wind Waker port.
// perfil.txt on the card: "first step, how many", a line for each measurement. The file: perfil-<first step>.txt. In a tour
// (prueba.txt) the steps are those of each scene, which has the whole plan to itself: perfil-<scene>-<first step>.txt.
#ifndef PERFIL
extern "C" void swPerfil(unsigned) {}
#else
#include <3ds.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "recorrido.h"

extern "C" void OSReport(const char*, ...);
#define UNSEEN __attribute__((no_instrument_function))

extern "C" {
struct ProfileThread {
    u32* top;                        // +0: the next free entry
    u32* limit;                      // +4
    u32* table;                      // +8: calls and prologue of the function at pc: table + (pc >> 4) * 8
    u32* base;                       // +12: the first entry
};
__thread ProfileThread* sw_perfil_state = nullptr;
void sw_perfil_exit();
u32 sw_perfil_decode(u32 pc);
extern const u32 __start__[];
extern const char __exidx_start[];
}

namespace {

constexpr unsigned kEntry = 4, kDepth = 512; // Words of an entry: return address, function, its place on the stack, the stack at entry
constexpr unsigned kEdges = 32768;
constexpr u32 kOwn = 0xFFFFFFFF;     // In place of the caller: time in the function itself
constexpr s64 kPeriod = 200'000;     // Nanoseconds
struct Edge { u32 from, function, count; };
ProfileThread gThread;
Edge* gEdges;
u32 *gTable, gText, gWords;          // The table starts at address gText, one pair for every 16 bytes
std::atomic<bool> gOn{false}, gReading{false};
u32 gSamples, gEmpty, gDropped;
u64 gBegan;

// ---- What GCC writes before the call: how far the stack pointer has come, and where the return address was put ----

constexpr u32 kSkip = 1, kKnown = 0x80000000;
UNSEEN unsigned bits(u32 v) { unsigned n = 0; for (; v; v &= v - 1) ++n; return n; }
UNSEEN int wordsOf(u32 w, bool& saves) { // Of the stack that one instruction takes; -1: not one of a prologue
    saves = false;
    if ((w & 0xFFFF0000) == 0xE92D0000) { // push
        if (w & 0x8000) return -1;
        saves = w & 0x4000;
        return int(bits(w & 0xFFFF));
    }
    if ((w & 0xFFFF0FFF) == 0xE52D0004) { saves = (w >> 12 & 15) == 14; return 1; } // str rX, [sp, #-4]!
    if ((w & 0xFFBF0E00) == 0xED2D0A00) return int(w & 0xFF); // vpush
    if ((w & 0xFFFFF000) == 0xE24DD000) { // sub sp, sp, #n
        const unsigned turn = (w >> 8 & 15) * 2;
        const u32 v = w & 0xFF, bytes = turn ? v >> turn | v << (32 - turn) : v;
        return bytes & 3 ? -1 : int(bytes / 4);
    }
    if ((w & 0xFFFFF000) == 0xE28DB000 || w == 0xE1A0B00D) return 0; // add fp, sp, #n; mov fp, sp
    return -1;
}
UNSEEN u32 decode(const u32* site, const u32* first) {
    const u32* from = site;
    bool saves = false;
    for (unsigned n = 0; n < 6 && from > first && wordsOf(from[-1], saves) >= 0; ++n) --from;
    unsigned words = 0, link = 0;
    for (const u32* at = from; at < site; ++at) {
        const int taken = wordsOf(*at, saves);
        if (taken < 0) return kSkip;
        if (saves) link = words + 1;
        words += unsigned(taken);
    }
    if (words > 0xFFF) return kSkip;
    return kKnown | words << 12 | (link ? words - link + 1 : 0);
}

[[noreturn]] UNSEEN void under() {
    OSReport("perfil: mas vueltas que llamadas\n");
    std::abort();
}

// ---- Reading ----

UNSEEN void count(u32 from, u32 function) {
    u32 at = (from * 0x9E3779B1u ^ function * 0x85EBCA6Bu) >> 17;
    for (unsigned n = 0; n < 64; ++n, at = (at + 1) & (kEdges - 1)) {
        Edge& e = gEdges[at];
        if (e.count && e.from == from && e.function == function) { ++e.count; return; }
        if (!e.count) { e = {from, function, 1}; return; }
    }
    ++gDropped;
}
UNSEEN void sample() {
    const u32* top = *static_cast<u32* const volatile*>(&gThread.top);
    ++gSamples;
    if (top <= gThread.base) { ++gEmpty; return; }
    unsigned depth = unsigned(top - gThread.base) / kEntry;
    if (depth > kDepth) depth = kDepth;
    u32 from = 0;
    for (unsigned i = 0; i < depth; ++i) {
        const u32 f = gThread.base[i * kEntry + 1];
        count(from, f);
        from = f;
    }
    count(kOwn, from);
}
UNSEEN void read(void*) {
    for (;;) {
        svcSleepThread(gOn ? kPeriod : 5'000'000);
        gReading = true;
        if (gOn) sample();
        gReading = false;
    }
}

UNSEEN bool make() {
    gText = u32(__start__);
    gWords = (u32(__exidx_start) - gText + 15) / 16;
    gTable = static_cast<u32*>(std::calloc(gWords, 8));
    gEdges = static_cast<Edge*>(std::calloc(kEdges, sizeof(Edge)));
    auto* stack = static_cast<u32*>(std::malloc(4 * kEntry * (kDepth + 1)));
    if (!gTable || !gEdges || !stack) {
        OSReport("perfil: no hay memoria\n");
        return false;
    }
    stack[0] = u32(&under), stack[1] = stack[2] = 0, stack[3] = 0xFFFFFFFF; // Below the first entry: no return gets past it
    gThread.base = gThread.top = stack + kEntry;
    gThread.limit = stack + kEntry * (kDepth + 1);
    gThread.table = gTable - std::size_t(gText >> 4) * 2;
    if (!threadCreate(read, nullptr, 16 * 1024, 0x18, 2, true)) return false;
    OSReport("perfil: %lu KB de programa, tabla %lu KB\n", gWords / 64, gWords / 128);
    return true;
}

} // namespace

namespace {

UNSEEN void profileStart() {
    static const bool made = make();
    if (!made) return;
    std::memset(gEdges, 0, kEdges * sizeof(Edge));
    for (u32 i = 0; i < gWords; ++i) gTable[2 * i] = 0; // The prologues stay
    gSamples = gEmpty = gDropped = 0;
    gBegan = svcGetSystemTick();
    sw_perfil_state = &gThread;
    gOn = true;
}

UNSEEN void profileEnd(const char* name) {
    if (!gOn) return;
    gOn = false;
    while (gReading) svcSleepThread(10'000);
    const double seconds = double(svcGetSystemTick() - gBegan) / double(SYSCLOCK_ARM11);
    char line[96]; // The game's thread gets its memory from the game's heaps: nothing is asked for here
    std::snprintf(line, sizeof line, "sdmc:/3ds/Skyward/perfil-%s.txt", name);
    std::FILE* f = std::fopen(line, "wb");
    if (!f) { OSReport("%s: no se pudo crear\n", line); return; }
    static char buffer[1 << 16];
    std::setvbuf(f, buffer, _IOFBF, sizeof buffer);
    const auto add = [&](const char* format, auto... v) UNSEEN { std::fprintf(f, format, v...); };
    add("profile seconds=%.3f samples=%lu empty=%lu dropped=%lu\n", seconds, gSamples, gEmpty, gDropped);
    for (unsigned i = 0; i < kEdges; ++i)
        if (const Edge& e = gEdges[i]; e.count) {
            if (e.from == kOwn) add("x %lx %lu\n", e.function, e.count);
            else add("e %lx %lx %lu\n", e.from, e.function, e.count);
        }
    for (u32 i = 0; i < gWords; ++i)
        if (gTable[2 * i]) add("c %lx %lu\n", gText + i * 16, gTable[2 * i]);
    OSReport("%s: %s\n", line, std::fclose(f) == 0 ? "guardado" : "no se pudo guardar");
}

} // namespace

// Called by the game's thread at the end of every step.
extern "C" UNSEEN void swPerfil(unsigned step) {
    static struct { int first, count; } plan[8];
    static int n = -1, now = 0, scene = -1;
    static char name[48];
    if (n < 0) {
        n = 0;
        if (std::FILE* f = std::fopen("sdmc:/3ds/Skyward/perfil.txt", "r")) {
            while (n < 8 && std::fscanf(f, "%d %d", &plan[n].first, &plan[n].count) == 2) ++n;
            std::fclose(f);
        }
    }
    if (!n) return;
    const SwRecorrido tour = swRecorrido();
    if (tour.cuantas && tour.cual != scene) profileEnd(name), scene = tour.cual, now = 0;
    const int at = tour.cuantas ? tour.paso : int(step);
    if (now >= n || at < 0) return;
    if (!gOn && at >= plan[now].first) {
        std::snprintf(name, sizeof name, tour.cuantas ? "%s-%d" : "%.0s%d", tour.id, plan[now].first);
        profileStart();
    } else if (gOn && at >= plan[now].first + plan[now].count) {
        ++now;
        profileEnd(name);
    }
}

extern "C" UNSEEN u32 sw_perfil_decode(u32 pc) {
    const u32* site = reinterpret_cast<const u32*>(pc - 8); // `push {lr}` and the call
    return site[0] == 0xE52DE004 ? decode(site, __start__) : kSkip;
}

// An entry's words: return address, function, the place on the stack that held the return address, the stack pointer at
// entry. Threads without a list pass through.
__asm__(R"hooks(
    .arch armv6k
    .fpu vfpv2
    .arm
    .text
    .align 4
    .global __gnu_mcount_nc
    .type __gnu_mcount_nc,%function
__gnu_mcount_nc:
    @ [sp] = the function's own return address, lr = inside the function
    push  {r0-r3}
    mrc   p15, 0, r0, c13, c0, 3
    ldr   r0, [r0, #12]             @ thread pointer (as __aeabi_read_tp)
    ldr   r1, .Lstate
    ldr   r1, [r0, r1]
    cmp   r1, #0
    beq   .Lplain
    ldmia r1, {r2, r3}              @ top, limit
    cmp   r2, r3
    bhs   .Lplain
    ldr   r0, [r1, #8]
    mov   r3, lr, lsr #4
    add   r0, r0, r3, lsl #3
    ldmia r0, {r3, ip}              @ calls, info
    add   r3, r3, #1
    str   r3, [r0]
    cmp   ip, #1
    beq   .Lplain
    blo   .Lslow
.Lknown:
    ldr   r3, [sp, #16]             @ return address
    stmia r2, {r3, lr}              @ entry: return, function
    mov   r0, ip, lsl #20
    movs  r0, r0, lsr #20           @ words to the saved lr plus one; 0: lr only
    add   lr, sp, #16
    streq r0, [r2, #8]              @ entry: no slot
    beq   1f
    add   r0, lr, r0, lsl #2
    ldr   lr, [r0]
    cmp   lr, r3                    @ the slot must hold the return address
    bne   .Lrestore
    ldr   lr, .Lexit
    str   lr, [r0]
    str   r0, [r2, #8]              @ entry: slot
1:  ldr   lr, .Lexit
    str   lr, [sp, #16]
    mov   r0, ip, lsl #8
    mov   r0, r0, lsr #20           @ words to the entry stack pointer
    add   r3, sp, #20
    add   r0, r3, r0, lsl #2
    str   r0, [r2, #12]             @ entry: stack pointer at entry
    add   r0, r2, #16
    str   r0, [r1]
    ldr   ip, [r2, #4]
    pop   {r0-r3}
    pop   {lr}
    bx    ip
.Lrestore:
    ldr   lr, [r2, #4]
.Lplain:
    mov   ip, lr
    pop   {r0-r3}
    pop   {lr}
    bx    ip
.Lslow:
    push  {r0, r1, r2, lr}
    vpush {d0-d7}
    mov   r0, lr
    bl    sw_perfil_decode
    vpop  {d0-d7}
    mov   ip, r0
    pop   {r0, r1, r2, lr}
    str   ip, [r0, #4]
    cmp   ip, #1
    beq   .Lplain
    b     .Lknown
    .size __gnu_mcount_nc,.-__gnu_mcount_nc

    .global sw_perfil_exit
    .type sw_perfil_exit,%function
sw_perfil_exit:
    @ a profiled function returned here; r0, r1 and the VFP registers hold its result
    mrc   p15, 0, r2, c13, c0, 3
    ldr   r2, [r2, #12]
    ldr   r3, .Lstate
    ldr   r2, [r2, r3]
    ldr   r3, [r2]
1:  ldr   ip, [r3, #-4]
    cmp   ip, sp                    @ entries of frames left without returning are below
    sublo r3, r3, #16
    blo   1b
    ldr   lr, [r3, #-16]!
    str   r3, [r2]
    bx    lr
    .size sw_perfil_exit,.-sw_perfil_exit
    .align 2
.Lstate:
    .word sw_perfil_state(tpoff)
.Lexit:
    .word sw_perfil_exit
)hooks");

#endif // PERFIL
