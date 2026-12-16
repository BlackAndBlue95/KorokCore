#include "core.hpp"

extern "C" void exl_main(void*, void*) {
    exl::hook::Initialize();
    kc::StartFiles();
    kc::StartVersion();
    kc::StartModule();
    kc::StartSites();
    kc::StartInput();
    kc::StartCamera();
    kc::StartEvents();
    kc::StartPlayer();
    kc::StartSaves();
    kc::StartPlugins();
    if (kc::BuildOk()) kc::ArmHooks();
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT("exception");
}
