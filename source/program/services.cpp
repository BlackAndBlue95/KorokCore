#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "core.hpp"
#include "lib/nx/kernel/svc.h"

namespace kc {
namespace {
    constinit std::atomic_flag logBusy;

    struct Locked {
        void* lock;
        void* actor;
        bool held;
    };

}
}

using kc::At;
using kc::Field;

uintptr_t kc_main(void) { return exl::util::modules::GetTargetStart(); }

// TotK's VFR counter step on a {0, 0, 1} counter returns this thread's deltaFrame
float kc_delta(void) {
    float c[3] = {0, 0, 1};
    return At<float (*)(float*)>(kc::game::VfrStep)(c);
}

bool kc_has_tag(void* actor, const char* tag) {
    return actor && tag && (At<uint32_t (*)(void*, const char**)>(kc::game::HasTag)(actor, &tag) & 1);
}

bool kc_with_link(void* link, kc_actor_fn fn, void* user) {
    if (!link || !fn || !(At<uint32_t (*)(void*)>(kc::game::LinkValid)(link) & 1)) return false;
    const kc::Locked l = At<kc::Locked (*)(void*, uintptr_t, uint32_t)>(kc::game::LinkLock)(link, 0, 1);
    if (l.actor) fn(l.actor, user);
    if (l.held && l.lock) At<void (*)(void*)>(kc::game::MutexUnlock)(static_cast<char*>(l.lock) + 0x20);
    return l.actor != nullptr;
}

// the rider component (+0x228 -> +0x410) links its mount at +0x20, as the game's own rider query reads it (main+0x20fa89c)
void kc_with_ridden(void* rider, kc_actor_fn fn, void* user) {
    void* comp = rider ? Field<void*>(rider, 0x228) : nullptr;
    void* r = comp ? Field<void*>(comp, 0x410) : nullptr;
    if (r) kc_with_link(static_cast<char*>(r) + 0x20, fn, user);
}

uint32_t kc_module_count(void) {
    uint32_t n;
    kc::Modules(&n);
    return n;
}

void* kc_module(uint32_t index) {
    uint32_t n;
    void** items = kc::Modules(&n);
    return index < n ? items[index] : nullptr;
}

void* kc_module_find(const char* name) {
    uint32_t n;
    void** items = kc::Modules(&n);
    for (uint32_t i = 0; name && i < n; i++) {
        const char* s = items[i] ? Field<const char*>(items[i], 8) : nullptr;
        if (s && !strcmp(s, name)) return items[i];
    }
    return nullptr;
}

// newlib's formatter keeps state of its own, so one thread at a time
void kc_log(const char* fmt, ...) {
    char buf[512];
    while (kc::logBusy.test_and_set(std::memory_order_acquire)) {}
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    kc::logBusy.clear(std::memory_order_release);
    if (n <= 0) return;
    const size_t size = std::min<size_t>(n, sizeof(buf) - 1);
    svcOutputDebugString(buf, size);
    kc::AppendLog(buf, size);
}
