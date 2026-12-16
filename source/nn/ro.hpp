#pragma once

#include "nn_common.hpp"

namespace nn::ro {
    // as the SDK fills it; it has to stay in place while the module is loaded
    struct Module {
        void* object;
        u32 state;
        void* image;
        void* buffer;
        u8 unk_20[0x10];
        char name[0x100];
        u8 unk_130[8];
    };
    static_assert(sizeof(Module) == 0x138);

    // the SDK links it into its list of registered NRRs, so it stays in place too
    struct RegistrationInfo {
        u32 state;
        const void* nrr;
        u64 unk_10;
        u64 unk_18;
    };
    static_assert(sizeof(RegistrationInfo) == 0x20);

    enum BindFlag {
        BindFlag_Now = 1,
        BindFlag_Lazy = 2,
    };

    Result Initialize();
    Result LookupSymbol(uintptr_t* out, const char* name);
    Result LookupModuleSymbol(uintptr_t* out, const Module* module, const char* name);
    Result LoadModule(Module* out, const void* image, void* buffer, size_t size, int flags);
    Result GetBufferSize(size_t* out, const void* image);
    Result RegisterModuleInfo(RegistrationInfo* info, const void* nrr);
}
