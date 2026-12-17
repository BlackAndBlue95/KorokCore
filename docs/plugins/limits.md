# Limits

Most of what a plugin registers has no set number. Callbacks, filters, settings, pages, redirects, served files,
messages, flag watches and save sections are kept in blocks taken from the game's heap as they're needed, so the only
limit is that heap. When it has no room, the call returns `KC_EFULL` and the log says how many bytes were in use. The
end of every start logs the total, for example `korokcore: 23552 bytes of registrations in 2 blocks`.

What does have a fixed size is listed below. Each of these returns `KC_EFULL` (or `false`, or `NULL`, as its comment
says) once it's full, and none of them takes memory from anything else.

## While the game starts

| What | How many | Why |
|---|---|---|
| Plugins | 64 | nn::ro loads at most 64 modules into a process. |
| Function hook sites | 128 | One machine-code slot each, shared by every plugin. See [Hooks](./hooks#limits-and-errors). |
| Inline hook sites | 96 | As above. |
| Branch hook sites | 96 | As above, with one handler each. |
| Node classes | 64 | The game hands a node factory nothing but a heap, so each class has a factory of its own in KorokCore. |

## While the game runs

| What | How many at once | Call |
|---|---|---|
| Queued tasks | 256 | [`kc_task`](../reference/kc#kc_task); the queue empties every frame. |
| Injected presses | 8 | [`kc_input_press`](../reference/input#kc_input_press) |
| Map icons | 64 | [`kc_map_icon`](../reference/map#kc_map_icon); an icon that is off frees its slot once the game lets go of it. |
| Speech balloons | 16 | [`kc_balloon`](../reference/story#kc_balloon) |
| Element actors | 8 | [`kc_chem_at`](../reference/world#kc_chem_at); each is held for 600 frames at most. |
| Frozen actors watched | 64 | [`kc_on_frozen`](../reference/combat#kc_on_frozen) |
| Actors with animation gates | 64, with 16 slots each | [`kc_on_anim_event`](../reference/anim#kc_on_anim_event) |
| Actors stamped by node graphs | 64 | The oldest is dropped for a new one. |

## Sizes

| What | Size |
|---|---|
| Setting key | 31 bytes |
| Setting label | 47 bytes |
| Setting help | 159 bytes |
| Choice options | 1 to 100, each name 23 bytes |
| Slider steps | 100 |
| Page title | 31 bytes |
| Plugin file name | 31 characters, `.nro` included |
| Placement names | 127 characters each, 8 KB and 1024 different names in all; a name given twice is kept once |
| Save file | 128 KB (`KC_SAVE_MAX`) for every plugin's section together, one section a plugin |
| Settings on one page | 100 parts, each up to 30 toggles and 30 other settings |
| Resource names | 127 bytes |

A plugin's own `malloc` and `new` take memory from the game's heap through [`kc_alloc`](../reference/kc#kc_alloc),
so they have no limit of their own.
