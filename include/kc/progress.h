#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Progress, counted as the game counts it. Game thread. Each returns false when the data it reads is not loaded.

// Lightroots: opened is the number of CheckPoint entries whose GameData member reads Open, total is the CheckPoint
// list length
KC_API bool kc_lightroot_count(int32_t *opened, int32_t *total);
// Dragon Tears: the distinct DragonMemoryIndex values 1..12 of the IsDragonMemory adventure-log entries that are got
KC_API bool kc_tear_count(int32_t *count);
// the hidden and carried Korok counts
KC_API bool kc_korok_counts(uint32_t *hidden, uint32_t *carried);
// unlock the adventure memory at index in UI/AdventureMemorySetTable: sets its struct Bool member, then refreshes the
// open adventure list as the game's OneShotUpdateAdventureMemoryGameData does
KC_API bool kc_adventure_unlock(int32_t index);

// AutoBuilder saved drafts: fn runs once for each valid slot of the draft (IsValid set, Index not -1), in slot
// order. kind is the draft's kind: 0 Favorite, 1 ReadyMadeDraft, 2 Log, -1 when the draft has none. It is one
// value for the whole draft, so every call of one draft gets the same kind.
typedef void (*kc_autobuild_fn)(int32_t slot, int32_t index, bool favorite, int32_t kind, void *user);
KC_API bool kc_autobuild_drafts(kc_autobuild_fn fn, void *user);

#ifdef __cplusplus
}
#endif
