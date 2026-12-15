#include "core.hpp"

extern "C" void exl_main(void*, void*) {
    exl::hook::Initialize();
    kc::StartModule();
    kc::StartSites();
    kc::StartInput();
    kc::StartEvents();
    kc::StartSaves();
    kc::ArmHooks();
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT("exception");
}
