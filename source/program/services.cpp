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
}
}

using kc::Field;

uintptr_t kc_main(void) { return exl::util::modules::GetTargetStart(); }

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
// TotK's VFR counter step on a {0, 0, 1} counter returns this thread's deltaFrame
float kc_delta(void) {
    float c[3] = {0, 0, 1};
    return kc::At<float (*)(float*)>(kc::game::VfrStep)(c);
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
    if (n > 0) svcOutputDebugString(buf, std::min<size_t>(n, sizeof(buf) - 1));
}
