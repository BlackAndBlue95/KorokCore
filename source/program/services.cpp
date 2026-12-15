#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>

#include "core.hpp"
#include "lib/nx/kernel/svc.h"

namespace kc {
namespace {
    constinit std::atomic_flag logBusy;
}
}

uintptr_t kc_main(void) { return exl::util::modules::GetTargetStart(); }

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
