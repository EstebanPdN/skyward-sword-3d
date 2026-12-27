// The GPU as a machine, on libctru's GSP service. No drawing library: jobs go to the GSP module as they are.
//
// A picture is three jobs: empty the buffers, run the command list, copy the result to a buffer of the LCD. Where the
// game shows its own picture again the list is in parts, with a copy between them. One job runs at a time and only its
// own interrupt ends it. The last copy waits while no LCD buffer is free, which is what keeps the pictures at the pace
// of the screen: everything behind it waits in turn, up to the game.
#include "device.hpp"

#include <3ds.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>

extern "C" {
extern u32 __ctru_linear_heap;
extern u32 __ctru_linear_heap_size;
}

namespace render::device {
namespace {

constexpr unsigned kLcdBuffers = 3;
constexpr unsigned kRow = 256;       // Pixels in a row of the buffers drawn into (the LCD's columns: 240)
constexpr std::size_t kBufferBytes = kRow * kScreenWidth * 4;
constexpr std::size_t kLcdBytes = kScreenHeight * kScreenWidth * 3;
constexpr std::size_t kCopyBytes[kCopies]{128 * 256 * 3, 256 * 512 * 4, 256 * 512 * 4};
constexpr double kTicksPerMs = 268111.856;
constexpr u32 kVideoPhysical = 0x18000000, kVideoVirtual = 0x1F000000;
constexpr u32 kJobEnds[]{GSPGPU_EVENT_PSC0, GSPGPU_EVENT_PSC1, GSPGPU_EVENT_PPF, GSPGPU_EVENT_P3D}; // Interrupts

enum class JobKind : u8 { Clear, List, Copy, Transfer };
struct Job {
    u32 words[8];
    u8 events;                       // Interrupts that end it, as bits
    JobKind kind;
    bool last;                       // Of a picture's lists
    unsigned picture;
    unsigned firstQuestion, questions; // Answered when the last list is done
    void* read;                      // What a copy writes for the CPU
    u32 readBytes;
    const u32* audit{};
    bool intermediate{};
    float buildMs{};                 // On the transfer job of a normally built picture
};

LightLock gLock;
LightEvent gListEvent[unsigned(Waiter::Count)];
volatile unsigned gRefreshes;
Job gJobs[256];                      // Of four pictures at most, 46 jobs each
unsigned gHead, gTail;               // Next free place, job being done
u8 gWaiting;                         // Interrupts still to come of the job being done; 0: none runs
bool gStarved;                       // The next job waits for an LCD buffer
u64 gStarted;
std::atomic<unsigned> gListsDone;
std::atomic<bool> gStalled;
void (*gReport)(const char*);

void *gColor, *gDepth, *gCopy[kCopies], *gOutlines;
float gClearTime, gListTime, gCopyTime;          // Of the parts of the picture being drawn
volatile float gJobTime;
Target gScreen, gSilhouettes, gMist;
void* gMistPixels;
void* gLcd[kLcdBuffers];
u32 gFree;                           // LCD buffers nobody uses, as bits
int gPrevious = -1, gShown = -1, gPending = -1, gFilling = -1;
int gReady[kLcdBuffers];
unsigned gReadyCount, gSwap, gShownBefore;
Times gTimes;
// Work for a picture is complete before the LCD displays it. Keep the costs
// with that buffer so an interval does not count frames still in the queue.
PictureTime gCost[kLcdBuffers];
u32 gLinearPhysical;

struct Question { u16 x, y; u32 depth; bool answered; };
Question gQuestions[256];
unsigned gAsked;

// Reads the depth buffer at the places asked for. Nothing draws in it now: the next job is the copy to the LCD.
void answerAll(unsigned first, unsigned count) {
    for (unsigned n = first; n != first + count; ++n) {
        Question& q = gQuestions[n % std::size(gQuestions)];
        const auto* p = static_cast<const u32*>(gDepth) + depthWord(q.x, q.y);
        svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(p), 4); // The CPU may remember what was there before
        q.depth = 0xFFFFFF - (*const_cast<const volatile u32*>(p) & 0xFFFFFF);
        q.answered = true;
    }
}

// The last things that happened to jobs, for the report when the GPU stops.
struct Note { u64 tick; const char* what; unsigned number; };
Note gNotes[24];
unsigned gNoted;
void note(const char* what, unsigned number) { gNotes[gNoted++ % std::size(gNotes)] = {svcGetSystemTick(), what, number}; }

float milliseconds(u64 ticks) { return float(double(ticks) / kTicksPerMs); }

// Locked. Hands the next finished picture to the LCD once the one before it is on the screen.
void present() {
    if (gspIsPresentPending(GSP_SCREEN_TOP)) return;
    if (gPending >= 0) {
        if (gShown >= 0) gFree |= 1u << gShown;
        gPrevious = gShown;
        gShown = gPending;
        gPending = -1;
        ++gTimes.shown;
    }
    if (!gReadyCount) return;
    gPending = gReady[0];
    for (unsigned i = 1; i < gReadyCount; ++i) gReady[i - 1] = gReady[i];
    --gReadyCount;
    gSwap ^= 1;
    gspPresentBuffer(GSP_SCREEN_TOP, gSwap, gLcd[gPending], gLcd[gPending], kScreenHeight * 3, GSP_BGR8_OES | BIT(6) | 3 << 8);
}

// Locked. Starts the next job if none runs.
void kick() {
    gStarved = false;
    if (gStalled || gWaiting || gHead == gTail) return;
    Job& j = gJobs[gTail % std::size(gJobs)];
    if (j.kind == JobKind::Transfer) {
        if (!gFree) {
            gStarved = true;
            return;
        }
        gFilling = __builtin_ctz(gFree);
        gFree &= ~(1u << gFilling);
        j.words[2] = u32(gLcd[gFilling]);
    }
    gWaiting = j.events;
    gStarted = svcGetSystemTick();
    note("start", unsigned(j.kind));
    const Result r = gspSubmitGxCommand(j.words);
    note("given", unsigned(r));
}

void onInterrupt(void* event) {
    LightLock_Lock(&gLock);
    ++gTimes.interrupts[u32(event)];
    note("interrupt", u32(event));
    const u8 bit = u8(1u << u32(event));
    if (!gStalled && (gWaiting & bit)) {
        gWaiting &= u8(~bit);
        if (!gWaiting) {
            const Job& j = gJobs[gTail % std::size(gJobs)];
            const float ms = milliseconds(svcGetSystemTick() - gStarted);
            gJobTime = ms;
            switch (j.kind) {
            case JobKind::Clear:
                gClearTime = ms;
                gListTime = gCopyTime = 0;
                break;
            case JobKind::Copy:
                gCopyTime += ms;
                if (j.readBytes) flush(j.read, j.readBytes); // The CPU may remember what was there before
                break;
            case JobKind::List:
                gListTime += ms;
                if (!j.last) break;
                answerAll(j.firstQuestion, j.questions);
                gListsDone = j.picture + 1;
                for (LightEvent& e : gListEvent) LightEvent_Signal(&e);
                break;
            case JobKind::Transfer:
                gCost[gFilling] = {j.buildMs, gClearTime, gListTime, gCopyTime, ms, j.intermediate, j.picture};
                gReady[gReadyCount++] = gFilling;
                gFilling = -1;
                present();
                break;
            }
            ++gTail;
            kick();
        }
    }
    LightLock_Unlock(&gLock);
}

void onRefresh(void*) {
    LightLock_Lock(&gLock);
    ++gTimes.interrupts[GSPGPU_EVENT_VBlank0];
    gTimes.refreshTick = svcGetSystemTick();
    present();
    if (gTimes.shown && gTimes.shown == gShownBefore) ++gTimes.late; // The screen shows the same picture again
    if (gTimes.shown != gShownBefore && gShown >= 0) {
        const PictureTime& cost = gCost[gShown];
        gTimes.displayed = cost;
        if (cost.build > 0 && cost.gpu() > 0) {
            ++gTimes.timed;
            gTimes.intermediate += cost.intermediate;
            gTimes.over10ms += cost.build > 10.f || cost.gpu() > 10.f;
            gTimes.buildUs += unsigned(cost.build * 1000.f + 0.5f);
            gTimes.gpuUs += unsigned(cost.gpu() * 1000.f + 0.5f);
            gTimes.peakBuild = std::max(gTimes.peakBuild, cost.build);
            gTimes.peakGpu = std::max(gTimes.peakGpu, cost.gpu());
        }
    }
    gShownBefore = gTimes.shown;
    if (gStarved) kick();
    LightLock_Unlock(&gLock);
    gRefreshes = gRefreshes + 1;
    syncArbitrateAddress(const_cast<s32*>(reinterpret_cast<const volatile s32*>(&gRefreshes)), ARBITRATION_SIGNAL, -1); // Everybody who waits
}

void add(const Job& j) {
    gJobs[gHead % std::size(gJobs)] = j;
    ++gHead;
}

ListSink gSink;
unsigned gToKeep;

void reportStall() {
    const Job& j = gJobs[gTail % std::size(gJobs)];
    if (gSink) {
        unsigned first = gTail, part = 0;
        while (first && gTail - first < 4 * kMostParts + kMostLoads + 2 && gJobs[(first - 1) % std::size(gJobs)].picture == j.picture) --first;
        for (; first <= gTail; ++first)
            if (const Job& l = gJobs[first % std::size(gJobs)]; l.kind == JobKind::List) {
                const u32* words = reinterpret_cast<const u32*>(l.words[1]);
                const unsigned count = l.words[2] / 4;
                if (l.audit) {
                    const bool same = !std::memcmp(words, l.audit, l.words[2]);
                    if (gReport) gReport(same ? "GPU list unchanged since submission\n" : "GPU list changed since submission; original in part + 10\n");
                    if (!same) gSink(l.picture, part + 10, l.audit, count);
                }
                gSink(l.picture, part++, words, count);
            }
    }
    if (!gReport) return;
    const unsigned(&n)[6] = gTimes.interrupts;
    char line[160];
    std::snprintf(line, sizeof line, "The GPU stopped: picture %u, job %u, interrupts %02x still to come; seen %u %u %u %u %u %u\n", j.picture, unsigned(j.kind), gWaiting,
                  n[0], n[1], n[2], n[3], n[4], n[5]);
    gReport(line);
    for (unsigned i = gNoted > std::size(gNotes) ? gNoted - std::size(gNotes) : 0; i < gNoted; ++i) {
        const Note& x = gNotes[i % std::size(gNotes)];
        std::snprintf(line, sizeof line, "  %9.3f ms ago: %s %x\n", milliseconds(svcGetSystemTick() - x.tick), x.what, x.number);
        gReport(line);
    }
}

// Both waiters can time out on the same job. Hold gLock through the dump and
// publish the stop only when the files are closed: the watchdog can exit then.
void checkStallLocked() {
    if (gStalled || !gWaiting || milliseconds(svcGetSystemTick() - gStarted) <= 4000) return;
    reportStall();
    gStalled = true;
    for (LightEvent& e : gListEvent) LightEvent_Signal(&e);
}

} // namespace

bool start(void (*report)(const char*)) {
    gReport = report;
    LightLock_Init(&gLock);
    for (LightEvent& e : gListEvent) LightEvent_Init(&e, RESET_ONESHOT);
    gHead = gTail = 0;
    gListsDone = 0;
    gWaiting = 0;
    gStalled = gStarved = false;
    gPrevious = gShown = gPending = gFilling = -1;
    gReadyCount = gShownBefore = 0;
    gTimes = {};
    gLinearPhysical = osConvertVirtToPhys(reinterpret_cast<void*>(__ctru_linear_heap));
    // The two buffers a pixel is written to at once lie in different banks of the memory.
    gColor = vramAllocAt(kBufferBytes, VRAM_ALLOC_A);
    gDepth = vramAllocAt(kBufferBytes, VRAM_ALLOC_B);
    if (!gColor || !gDepth) return false;
    for (unsigned i = 0; i < kCopies; ++i)
        if (!(gCopy[i] = vramAlloc(kCopyBytes[i]))) return false;
    constexpr std::size_t kOutlineBytes = 256 * 512 * 2;
    if (!(gOutlines = vramAlloc(kOutlineBytes))) return false;
    for (void*& p : gLcd)
        if (!(p = vramAlloc(kLcdBytes))) return false;
    gFree = (1u << kLcdBuffers) - 1;
    gScreen = {osConvertVirtToPhys(gColor), osConvertVirtToPhys(gDepth), kRow, kScreenWidth};
    gSilhouettes = {osConvertVirtToPhys(gOutlines), osConvertVirtToPhys(gDepth), 256, 512, 0x00040000};
    gMistPixels = vramAlloc(4u << (kMistX + kMistY));
    if (gMistPixels && !(u32(gMistPixels) & 127))
        gMist = {osConvertVirtToPhys(gMistPixels), gScreen.depth, 1u << kMistX, 1u << kMistY};
    else {
        if (gMistPixels) vramFree(gMistPixels);
        gMistPixels = nullptr;
        gMist = {};
    }
    gAsked = 0;
    for (const u32 e : kJobEnds) gspSetEventCallback(GSPGPU_Event(e), onInterrupt, reinterpret_cast<void*>(e), false);
    gspSetEventCallback(GSPGPU_EVENT_VBlank0, onRefresh, nullptr, false);
    return true;
}

void stop() {
    gspSetEventCallback(GSPGPU_EVENT_VBlank0, nullptr, nullptr, false);
    for (const u32 e : kJobEnds) gspSetEventCallback(GSPGPU_Event(e), nullptr, nullptr, false);
    for (void*& p : gLcd) vramFree(p), p = nullptr;
    for (void*& p : gCopy) vramFree(p), p = nullptr;
    if (gMistPixels) vramFree(gMistPixels);
    gMistPixels = nullptr;
    vramFree(gOutlines);
    gOutlines = nullptr;
    vramFree(gColor);
    vramFree(gDepth);
    gColor = gDepth = nullptr;
}

const Target& screen() { return gScreen; }
const Target& silhouettes() { return gSilhouettes; }
const Target& mist() { return gMist; }
void* mistPlace() { return gMistPixels; }
void* silhouettePlace() { return gOutlines; }
void* copyPlace(unsigned copy) { return gCopy[copy]; }

u32 physical(const void* p) {
    const u32 v = u32(p), offset = v - __ctru_linear_heap;
    return offset < __ctru_linear_heap_size ? offset + gLinearPhysical : osConvertVirtToPhys(p);
}
void* linear(std::size_t size, std::size_t align) { return linearMemAlign(size, align); }
void releaseLinear(void* p) { linearFree(p); }
void flush(const void* p, std::size_t size) {
    if (size && R_FAILED(svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(p), size))) GSPGPU_FlushDataCache(p, size);
}

namespace {

constexpr u32 kWhole = kScreenWidth << 16 | kRow, kToRgb8 = 1u << 12, kToRgb565 = 2u << 12, kTiled = 1u << 5, kHalf = 2u << 24;
constexpr u32 kUsed = kScreenWidth << 16 | kScreenHeight, kNarrower = 1u << 2; // Leaves out the 16 pixels a row has too many

// Depth 0 is the far plane. The system reports a fill of two buffers once, as the first one's interrupt.
void addClear(unsigned picture, u32 clear) {
    const u32 color = u32(gColor), depth = u32(gDepth);
    add({{0x01000102, color, clear, color + kBufferBytes, depth, 0, depth + kBufferBytes, 0x02010201}, 1u << GSPGPU_EVENT_PSC0, JobKind::Clear, false, picture, 0, 0});
}
void addLoad(unsigned picture, const Load& l) {
    add({{0x01000104, u32(l.from), l.to - kVideoPhysical + kVideoVirtual, l.bytes, 0, 0, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
}
void addList(unsigned picture, const u32* words, std::size_t count, bool last, unsigned firstQuestion, unsigned questions) {
    add({{0x01000101, u32(words), count * 4, 0, 0, 0, 0, 0}, 1u << GSPGPU_EVENT_P3D, JobKind::List, last, picture, firstQuestion, questions});
}
void addCopy(unsigned picture, const Part& p) {
    const u32 color = u32(gColor), depth = u32(gDepth);
    if (p.copy == kRead) {
        constexpr u32 bytes = kScreenWidth * kScreenHeight * 2;
        flush(p.to, bytes);
        add({{0x01000103, color, u32(p.to), kWhole, kUsed, kToRgb565 | kNarrower, 0, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0, p.to, bytes});
    } else if (p.copy == kReadDepth) {
        const u32 bytes = p.columns * kRow * 4;
        flush(p.to, bytes);
        add({{0x01000104, depth + p.first * kRow * 4, u32(p.to), bytes, 0, 0, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0, p.to, bytes});
    }
    if (p.copy == kKeep) add({{0x01000104, color, u32(p.to), kBufferBytes, 0, 0, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
    if (p.copy >= kCopies) return;
    const u32 to = u32(gCopy[p.copy]);
    // From tiles to tiles the unit only works when it halves the picture: at full size it leaves out every second row of
    // tiles. So a copy at full size is one of the bytes as they are.
    if (p.copy) add({{0x01000104, p.copy == 2 ? depth : color, to, kBufferBytes, 0, 0, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
    else add({{0x01000103, color, to, kWhole, kWhole, kToRgb8 | kTiled | kHalf, 0, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
    if (p.copy == 2) return;
    // Whoever looks at a copy a little to one side goes past its edges. On the left and below, the image ends with the picture
    // and the unit repeats its last pixels. Above and on the right it goes on, with what was there before: the tiles at those
    // edges are laid there once more. First above, so that the corner comes along.
    const u32 tile = p.copy ? 64 * 4 : 64 * 3, row = tile * (p.copy ? kRow : kRow / 2) / 8, lines = p.copy ? kScreenWidth / 8 : kScreenWidth / 16;
    const u32 above = to + tile * (p.copy ? kScreenHeight / 8 : kScreenHeight / 16), right = to + row * lines;
    const u32 shape = (row - tile) / 16 << 16 | tile / 16; // Of so many times 16 bytes: those left out after a line, and a line
    add({{0x01000104, above - tile, above, tile * lines, shape, shape, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
    add({{0x01000104, right - row, right, row, 0, 0, 1u << 3, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Copy, false, picture, 0, 0});
}
void addTransfer(unsigned picture) {
    add({{0x01000103, u32(gColor), 0, kWhole, kUsed, kToRgb8 | kNarrower, 0, 0}, 1u << GSPGPU_EVENT_PPF, JobKind::Transfer, false, picture, 0, 0});
}

} // namespace

void submit(unsigned picture, const Load* loads, unsigned loadCount, const Part* parts, unsigned count, u32 clear, unsigned firstQuestion, unsigned questions, float buildMs, bool intermediate) {
    if (gToKeep && gSink) {
        for (unsigned i = 0; i < count; ++i) gSink(picture, i, parts[i].words, parts[i].count);
        --gToKeep;
    }
    LightLock_Lock(&gLock);
    if (gStalled) {
        LightLock_Unlock(&gLock);
        return;
    }
    addClear(picture, clear);
    for (unsigned i = 0; i < loadCount; ++i) addLoad(picture, loads[i]);
    for (unsigned i = 0; i < count; ++i) {
        addList(picture, parts[i].words, parts[i].count, i + 1 == count, firstQuestion, questions);
        gJobs[(gHead - 1) % std::size(gJobs)].audit = parts[i].audit;
        addCopy(picture, parts[i]);
    }
    addTransfer(picture);
    Job& transfer = gJobs[(gHead - 1) % std::size(gJobs)];
    transfer.buildMs = buildMs;
    transfer.intermediate = intermediate;
    kick();
    LightLock_Unlock(&gLock);
}

bool submitSlowly(unsigned picture, const Load* loads, unsigned loadCount, const Part* parts, unsigned count, u32 clear, float* microseconds, unsigned most) {
    constexpr std::size_t kRoom = 48 * 1024;
    auto* one = static_cast<u32*>(linearMemAlign(kRoom * 4, 16));
    if (!one) return false;
    const auto idle = [] {
        for (;;) {
            LightLock_Lock(&gLock);
            checkStallLocked();
            const bool nothing = gHead == gTail && !gWaiting;
            LightLock_Unlock(&gLock);
            svcSleepThread(200'000);
            if (nothing || gStalled) return;
        }
    };
    const auto run = [&](auto&& job) {
        LightLock_Lock(&gLock);
        if (!gStalled) {
            job();
            kick();
        }
        LightLock_Unlock(&gLock);
        idle();
        return float(gJobTime);
    };
    const auto end = [&](std::size_t n) {
        one[n] = 1, one[n + 1] = commandHead(reg::PictureFlush, 15, 0, false); // Its pixels to the memory
        one[n + 2] = 0x12345678, one[n + 3] = commandHead(reg::Finalize, 15, 0, false);
        n += 4;
        while (n % 4) one[n] = 0x12345678, one[n + 1] = commandHead(reg::Finalize, 15, 0, false), n += 2;
        flush(one, n * 4);
        return n;
    };
    idle();
    float empty = 1e9f;
    for (unsigned i = 0; i < 16; ++i) empty = std::min(empty, run([&] { addList(picture, one, end(0), false, 0, 0); }));
    run([&] { addClear(picture, clear); });
    for (unsigned i = 0; i < loadCount; ++i) run([&] { addLoad(picture, loads[i]); });
    unsigned draw = 0;
    bool fine = true;
    for (unsigned i = 0; i < count; ++i) {
        const u32* w = parts[i].words;
        std::size_t from = 0, at = 0;
        bool drawn = false;
        while (!gStalled && at < parts[i].count) {
            const u32 head = w[at + 1], r = head & 0xFFFF, further = head >> 20 & 0xFF;
            // What follows a drawing and belongs to it: indexed() and arrays() in painter.cpp.
            if (drawn && r != reg::StartDraw && r != reg::GeometryConfig && r != reg::GeometryConfig2 && r != reg::VertexFunction && r != reg::PrimitiveConfig) {
                const std::size_t n = at - from;
                if (n + 8 > kRoom) fine = false;
                else {
                    std::copy(w + from, w + at, one);
                    const float ms = run([&] { addList(picture, one, end(n), false, 0, 0); });
                    if (draw < most) microseconds[draw] = (ms - empty) * 1000;
                }
                ++draw;
                from = at;
                drawn = false;
            }
            if (r == reg::DrawArrays || r == reg::DrawElements) drawn = true;
            at += 2 + further + (further & 1);
        }
        if (gStalled) return false; // The hung job may still be reading one; keep it until exit.
        std::size_t n = parts[i].count - from;
        while (n >= 2 && w[from + n - 1] == commandHead(reg::Finalize, 15, 0, false)) n -= 2; // end() writes it again
        if (n + 8 > kRoom) fine = false;
        else {
            std::copy(w + from, w + from + n, one);
            run([&] { addList(picture, one, end(n), i + 1 == count, 0, 0); }); // Its length has to be a multiple of 16 bytes too
        }
        if (parts[i].copy != kNoCopy) run([&] { addCopy(picture, parts[i]); });
    }
    run([&] { addTransfer(picture); });
    if (gStalled) return false;
    linearFree(one);
    return fine;
}

unsigned ask(unsigned x, unsigned y) {
    gQuestions[gAsked % std::size(gQuestions)] = {u16(x), u16(y), 0, false};
    return gAsked++;
}
bool answer(unsigned question, u32& depth) {
    if (gAsked - question - 1 >= std::size(gQuestions)) return false; // Not asked yet, or long ago
    LightLock_Lock(&gLock);
    const Question q = gQuestions[question % std::size(gQuestions)];
    LightLock_Unlock(&gLock);
    if (q.answered) depth = q.depth;
    return q.answered;
}

void keepLists(ListSink sink, unsigned pictures) { gSink = sink, gToKeep = pictures; }
unsigned listsDone() { return gListsDone; }
bool stalled() { return gStalled; }

// The GPU stopped when one job has been running for four seconds. The wait's own time limit says nothing by itself:
// it can end early (the emulator does that).
void waitList(unsigned picture, Waiter who) {
    while (!gStalled && int(gListsDone - picture) <= 0) {
        if (LightEvent_WaitTimeout(&gListEvent[unsigned(who)], 1'000'000'000ll) == 0) continue;
        LightLock_Lock(&gLock);
        checkStallLocked();
        LightLock_Unlock(&gLock);
    }
}

unsigned refreshes() { return gRefreshes; }
void waitRefresh(unsigned count) {
    while (int(gRefreshes - count) < 0) syncArbitrateAddress(const_cast<s32*>(reinterpret_cast<const volatile s32*>(&gRefreshes)), ARBITRATION_WAIT_IF_LESS_THAN, s32(count));
}

Times times(bool startInterval) {
    LightLock_Lock(&gLock);
    if (startInterval) {
        gTimes.timed = 0;
        gTimes.peakBuild = gTimes.peakGpu = 0;
    }
    Times t = gTimes;
    t.shown = gShownBefore; // present() may have run again between refreshes
    LightLock_Unlock(&gLock);
    return t;
}

bool capture(std::uint8_t* rows, bool intermediate) {
    LightLock_Lock(&gLock);
    int n = gShown;
    if (intermediate) {
        // Only queried with the game stopped for a photo. A recycled
        // buffer cannot be evidence of the last in-between picture.
        n = gPrevious;
        if (n < 0 || !gCost[n].intermediate || gShown < 0 || gCost[gShown].intermediate ||
            gCost[n].serial + 1 != gCost[gShown].serial || !(gFree & (1u << n))) n = -1;
    }
    LightLock_Unlock(&gLock);
    if (n < 0) return false;
    GSPGPU_InvalidateDataCache(gLcd[n], kLcdBytes);
    const auto* from = static_cast<const std::uint8_t*>(gLcd[n]);
    for (unsigned x = 0; x < kScreenWidth; ++x)
        for (unsigned y = 0; y < kScreenHeight; ++y) {
            const std::uint8_t* p = from + (x * kScreenHeight + y) * 3;
            std::uint8_t* q = rows + (y * kScreenWidth + x) * 3;
            q[0] = p[0], q[1] = p[1], q[2] = p[2];
        }
    return true;
}

} // namespace render::device
