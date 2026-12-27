// The Wii loads each group of objects as a separate file when it is needed. On the 3DS all of them are already
// inside the executable, so linking only keeps the counters. Replaces src/d/d_dylink.cpp.
#include "common.h"
#include "d/d_dylink.h"

extern "C" void sw_perfiles();

namespace dDyl {
static u16 sVeces[0x2BF];

void initModule() { sw_perfiles(); }
void initRelsArc() {}
bool destroy() { return true; }
bool isLinked(u16 id) { return id >= 0x2BF || sVeces[id] != 0; }
int tryLink(u16 id) { if (id < 0x2BF && sVeces[id] < 0xFFFF) sVeces[id]++; return 1; }
static BOOL Unlink(u16 id) { if (id < 0x2BF && sVeces[id] != 0) sVeces[id]--; return true; }
} // namespace dDyl

dDynamicModuleControl::~dDynamicModuleControl() { if (mPtr != nullptr) do_unlink(); }
void dDynamicModuleControl::set(u16 *ptr, int count) { mPtr = ptr; mCount = count; }
BOOL dDynamicModuleControl::do_link() const {
    if (mPtr != nullptr) for (int i = 0; i < mCount; i++) if (!dDyl::isLinked(mPtr[i])) dDyl::tryLink(mPtr[i]);
    return true;
}
BOOL dDynamicModuleControl::do_unlink() {
    if (mPtr != nullptr) for (int i = 0; i < mCount; i++) if (dDyl::isLinked(mPtr[i])) dDyl::Unlink(mPtr[i]);
    mPtr = nullptr;
    return true;
}
