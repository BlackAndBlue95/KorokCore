#include "core.hpp"

namespace kc {
namespace {
    // KorokCore's own registrations come before the game's heap can be reached, and fit in the first block
    constexpr size_t FirstBlock = 0x4000, Block = 0x4000;

    alignas(16) constinit char first[FirstBlock];
    constinit char* block = first;
    constinit size_t blockSize = FirstBlock, blockUsed, kept, blocks = 1;
}

// align is at most 16, which every block starts on
void* Keep(size_t size, size_t align) {
    const size_t at = (blockUsed + align - 1) & ~(align - 1);
    if (at <= blockSize && size <= blockSize - at) {
        blockUsed = at + size;
        kept += size;
        return block + at;
    }
    // a big one gets a block to itself, and the block in use keeps its room
    const bool alone = size > Block / 4;
    char* more = static_cast<char*>(GameAlloc(16, alone ? size : Block));
    if (!more) {
        kc_log("korokcore: no room for %zu more bytes of registrations (%zu kept)", size, kept);
        return nullptr;
    }
    blocks++;
    kept += size;
    if (alone) return more;
    block = more;
    blockSize = Block;
    blockUsed = size;
    return more;
}

void CountKept(size_t& bytes, size_t& n) {
    bytes = kept;
    n = blocks;
}
}
