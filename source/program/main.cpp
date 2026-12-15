#include "lib.hpp"

extern "C" void exl_main(void*, void*) {
    exl::hook::Initialize();
}

extern "C" NORETURN void exl_exception_entry() {
    EXL_ABORT("exception");
}
