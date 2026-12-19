#pragma once

#include "../kc.h"
#include "actors.h"

#ifdef __cplusplus
extern "C" {
#endif

// Events: the game's EventFlow requests. Names are EventSetting names.
// queue an event for the next event step; actor (may be NULL) is the event's requester. Any thread. false if the
// game refuses the request (its event system is closed).
KC_API bool kc_event_start(const char *name, void *actor);
// the same request made by actor's own event member, as the AI's OneShotEventMemberRequestEventByEventName makes it:
// the actor's event state takes the request too. Talk events (an NPC's EventSetting row) start this way. false when
// actor has no event member or the game refuses.
KC_API bool kc_event_start_member(const char *name, void *actor);
// true while an event is playing (on the game thread)
KC_API bool kc_event_playing(void);
// ends the playing event's skippable part, as the game's skip button does; false when no event is playing
KC_API bool kc_event_skip(void);
// the event fade (EventFade_00) to value with type, as the game's fade node sets it; game thread
KC_API bool kc_event_fade(int32_t value, uint32_t type);
// the event camera: on makes the chase camera follow the player during an event (game thread)
KC_API bool kc_event_camera(bool on);
// the actor behind a camera id 0..31 (the game's camera-actor links), NULL when none; game thread
KC_API void *kc_camera_by_id(int32_t id);

// an event started, once its first step runs (game thread, in the frame callbacks)
typedef void (*kc_event_fn)(const char *name, void *user);
KC_API int kc_on_event_start(kc_plugin *p, kc_event_fn fn, void *user);
// an event finished: its name, the game's event record and the event's state bits (game thread, inside the game's
// event step)
typedef void (*kc_event_end_fn)(const char *name, void *event, uint64_t flags, void *user);
KC_API int kc_on_event_end(kc_plugin *p, kc_event_end_fn fn, void *user);

// Text, from the game's message files (.msbt, UTF-16 with the game's labels). Game thread or any thread that
// may read messages; out receives UTF-16 units and a NUL.
// the text of file/label in out (cap units, NUL included), returning its length in units; -1 if the label is missing
KC_API int32_t kc_text(const char *file, const char *label, uint16_t *out, uint32_t cap);
// the game's language id (0 JPja, 1 USen, 2 USes, 3 USfr, 4 USpt, 5 EUen, 6 EUes, 7 EUfr, 8 EUde, 9 EUit, 10 EUpt,
// 11 EUnl, 12 EUru, 13 KRko, 14 CNzh, 15 TWzh)
KC_API int32_t kc_language(void);

// choices for kc_dialog_open; count at most 6. labelId are the choice texts' label ids; defaultNo and cancelNo
// are choice indices (-1 for none)
typedef struct {
    int32_t count;
    uint16_t labelId[6];
    uint8_t slotIndex[6];
    int32_t defaultNo;
    int32_t cancelNo;
} kc_dialog_choices;

// open a message dialog from file/label (game thread); choices and speaker may be NULL
KC_API bool kc_dialog_open(const char *file, const char *label, void *actor, const kc_dialog_choices *choices, const char *speaker);
// the number of the choice the player picked, -1 when none
KC_API int32_t kc_dialog_choice(void);
// the pick of the dialog before, as an event flow's QueryPreviousMessageDialogChoiceNo reads it; -1 when none.
// Clear it before an event whose choice you want, then wait for it to turn >= 0.
KC_API int32_t kc_dialog_previous_choice(void);
KC_API void kc_dialog_previous_choice_clear(void);
// true once the dialog has closed
KC_API bool kc_dialog_closed(void);
// close the dialog
KC_API void kc_dialog_close(void);
// an InstantTips popup of the game's tips type; false if the game skips it
KC_API bool kc_tips(uint32_t type);
// a simple info popup of the game's type
KC_API bool kc_simple_info(uint32_t type);
// a balloon message above actor (game thread). file and label name the message. displayFrame is passed as the
// game's balloon node passes its DisplayFrame. challenge and ignoreKeepDepth are the node's IsChallenge and
// IsIgnoreDisplayKeepDepth. false when the text is missing or all 16 balloon records are still queued.
KC_API bool kc_balloon(void *actor, const char *file, const char *label, float displayFrame, bool challenge, bool ignoreKeepDepth);

// the item get window opens: owner is the game's window list, index the window (game thread)
typedef void (*kc_window_fn)(void *owner, int32_t index, void *user);
KC_API int kc_on_get_window(kc_plugin *p, kc_window_fn fn, void *user);

// Quests. The quest and step names are the game's Challenge names.
// the quest's current step hash in step; false if the quest is unknown
KC_API bool kc_quest_step(const char *quest, uint32_t *step);
// move the quest to step (the game's own set-step path); false if the quest or step is unknown
KC_API bool kc_quest_set_step(const char *quest, const char *step);
// a quest step changes (game thread): quest hash, step before, step after
typedef void (*kc_quest_fn)(uint32_t quest, uint32_t from, uint32_t to, void *user);
KC_API int kc_on_quest_step(kc_plugin *p, kc_quest_fn fn, void *user);

// Loading, pauses and the way back to the title.
// hold (on) or release a named pause (the game's pause table, keyed by the name's hash); false for a NULL name
KC_API bool kc_pause(const char *name, bool on);
// true while the game's loading screen (LoadingFade_00) is up
KC_API bool kc_is_loading(void);
// the loading screen comes up or goes away, seen as the game steps it
typedef void (*kc_loading_fn)(void *user);
KC_API int kc_on_loading_start(kc_plugin *p, kc_loading_fn fn, void *user);
KC_API int kc_on_loading_end(kc_plugin *p, kc_loading_fn fn, void *user);
// the title logo opens (on) or closes (off)
KC_API bool kc_title_open(bool on);
// the game over event (DmF_SY_GameOver) for the player
KC_API bool kc_game_over(void);
// the game's title path, as after a game over: queues DefaultParentEvent (one 30-frame wait, no action) and sets
// Sequence_EventResult to "Title", so the game's AfterEvent opens EventToTitle when the event ends. The player sees
// the title transition after the wait. Game thread. false while an event is playing or queued, when the game refuses
// the event, or when the result cannot be set (the event then ends normally).
KC_API bool kc_quit_to_title(void);
// before the game decides whether the player dies into game over (game thread); actor is the player
KC_API int kc_on_death_gate(kc_plugin *p, kc_actor_fn fn, void *user);

// Scenes. The current map and shrine names are the game's own.
// the scene's name into out (cap bytes, NUL included); false if none
KC_API bool kc_scene_name(char *out, uint32_t cap);
// the small dungeon name into out (cap bytes, NUL-terminated); false when there is none
KC_API bool kc_shrine_name(char *out, int32_t cap);
// load map banc and place the player at pos, facing rot (game thread). Queues the game's fast travel event
// DmF_SY_WarpIn with StartPos = pos, StartRot = rot, StartPosName = the game's empty name and NextBanc = banc.
// The flow changes banc; its BootEventName is DmF_SY_WarpOut, so the warp-out event follows.
// false if banc, pos or rot is NULL, or the event system refuses the request.
KC_API bool kc_load_map(const char *banc, const float pos[3], const float rot[3]);
// the banc is switching (game thread): the new banc name
typedef void (*kc_banc_fn)(const char *banc, void *user);
KC_API int kc_on_banc_load(kc_plugin *p, kc_banc_fn fn, void *user);

#ifdef __cplusplus
}
#endif
