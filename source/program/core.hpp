#pragma once

#include <climits>
#include <cstddef>

#define KC_API __attribute__((visibility("protected")))
#include <kc.h>

#include "lib.hpp"

struct kc_plugin {
    const char* name;
};

namespace kc {
    template <typename T> T At(uintptr_t offset) { return reinterpret_cast<T>(exl::util::modules::GetTargetOffset(offset)); }
    template <typename T> T& Field(void* base, uintptr_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(base) + offset); }

    constexpr int CoreOrder = INT_MIN;
    extern const kc_plugin core;

    bool Closed();
    void Close();

    int AddFunc(const kc_plugin* p, uintptr_t offset, int order, void* fn, void** orig);
    int AddInline(const kc_plugin* p, uintptr_t offset, int order, kc_regs_fn fn, void* user);
    int AddBranch(const kc_plugin* p, uintptr_t offset, kc_branch_fn fn, void* user);
    void ArmHooks();
}
