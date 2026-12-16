#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// The first 8 bytes of the game's build id, read as a little-endian u64; 0 if the game's build note was not found.
// The id is the one of TotK 1.2.1 when KorokCore is armed; on another build nothing is armed.
KC_API uint64_t kc_game_build(void);

#ifdef __cplusplus
}
#endif
