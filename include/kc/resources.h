#pragma once

#include "../kc.h"

#ifdef __cplusplus
extern "C" {
#endif

// The name the game asks for, relative to the content root ("Model/Link.bfres", "Pack/Actor/X.pack", "Banc/...").
// fn gets the name in a buffer of cap bytes and may rewrite it; the filters run in registration order on the
// requesting thread. Names longer than the buffer pass through unchanged.
typedef void (*kc_resource_fn)(char *name, uint32_t cap, void *user);

// The filters and redirects run before the game's lookups. The loading thread's archives (the actor's pack, pushed by
// ThreadLocalArchiveSetter) answer before the loose files and the content device.
KC_API int kc_filter_resource(kc_plugin *p, int order, kc_resource_fn fn, void *user);
// requests for the name from are answered with to (exact match, applied before the filters). Both names are
// read plain: a served or redirected name is not asked for with .zs or .mc.
KC_API int kc_redirect_resource(kc_plugin *p, const char *from, const char *to);
// bytes for a file the game opens by the name it builds ("AI/Link.root.ainb", "Component/...bgyml"). Read-only:
// the game only reads these. data must stay valid until the game exits. Names are at most 127 bytes.
// The bytes are also served under the alias KC/served/<n> plus the name's extensions ("KC/served/0.bntx"), which name
// redirects to, so a pack member can be served.
KC_API int kc_serve_bytes(kc_plugin *p, const char *name, const void *data, uint32_t size);

// The helpers below send one game request name to a file the mod ships (loose in romfs, or served with
// kc_serve_bytes). The request names are the ones the game builds. A name already redirected returns KC_ECONFLICT.
// Each takes effect when the game next loads the file, so call them before the file is read (kc_on_init or exl_main).

// the AI root of every actor of this name (Work/AI/Root/<actor>.root.ain is built as AI/<actor>.root.ainb)
KC_API int kc_ai_root_set(kc_plugin *p, const char *actor, const char *file);
// every actor whose Schedule key is schedule
// (Component/AIScheduleParam/<schedule>.game__component__AIScheduleParam.bgyml)
KC_API int kc_ai_schedule_set(kc_plugin *p, const char *schedule, const char *file);
// the ActorParam of every actor of this name (Actor/<actor>.engine__actor__ActorParam.bgyml), ReplaceModel keys
// included
KC_API int kc_actor_param_set(kc_plugin *p, const char *actor, const char *file);
// the ReplaceModelParam of a ReplaceModelRef name
// (Component/ReplaceModelParam/<ref>.game__component__ReplaceModelParam.bgyml,
// in the Pack/Actor packs). The ref is the value of the actor's ReplaceModelRef key; the file names the model.
KC_API int kc_actor_model_replace(kc_plugin *p, const char *ref, const char *file);

typedef enum {
    KC_PLAYER_CONDITION_PARAM,   // Component/ConditionParam/Player.game__component__ConditionParam.bgyml (speeds, rates)
    KC_PLAYER_GAME_PARAM,        // Player/PlayerGameParam/Player.game__player__PlayerGameParam.bgyml
} kc_player_param;

KC_API int kc_player_param_set(kc_plugin *p, kc_player_param which, const char *file);
// the environment palette of this name (WorldMgr/ResEnvPalette/<name>.game__wm__ResEnvPalette.bgyml)
KC_API int kc_palette_file(kc_plugin *p, const char *name, const char *file);
// the renderer parameters
// (System/GameGraphics/ModelSceneExtensionParam/Default.game__gfx__ModelSceneExtensionParam.bgyml,
// Bootup pack, read at renderer init). The HdrComposeParam saturation values are in this same file.
KC_API int kc_draw_param_set(kc_plugin *p, const char *file);

// the Phive layer name of an entity layer index (0..25), NULL past the end. Taken from the LayerEntityCollection of
// Phive/Config/PhiveConfig.byml (Bootup pack), which the table was checked against.
KC_API const char *kc_layer_name(uint32_t index);

// Picture requests, as redirect targets (kc_redirect_resource): album photos are UI/Album/Default_NN_Photo.jpg.zs,
// and the picture textures are UI/Tex/<group>/<name>.bntx.zs (groups ChallengeLog, CharaDirectory, Icon).
// Event settings are stored only as
// Event/EventSetting/EventSettingComponentList/<event>.engine__event__EventSettingComponentList.bgyml.

#ifdef __cplusplus
}
#endif
