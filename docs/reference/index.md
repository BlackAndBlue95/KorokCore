# Conventions

Every call is declared in `include/kc.h` or one of the headers in `include/kc/`. Including `<kc.h>` brings in all of
them, and they work from C and C++. The pages in this section are made from the headers' own comments, so the header
and the page always say the same thing.

## Return codes

Calls that register something, or can fail for a reason worth knowing, return an `int`:

| Code | Value | Meaning |
|---|---|---|
| `KC_OK` | 0 | Done. |
| `KC_EARGS` | -1 | An argument is missing or out of range. |
| `KC_EFULL` | -2 | A fixed pool is full, such as hook sites, or the game's heap had no room. See [Limits](../plugins/limits). |
| `KC_ECLOSED` | -3 | Registration has closed. Register from `kc_plugin_main`. |
| `KC_ECONFLICT` | -4 | Something else already holds what you asked for. |

Lookups say in their comment what they return when there is nothing to find.

## Threads

The game runs on several cores at once. When a call or a callback is tied to a thread, its comment names it: the game
thread, the player's update thread, the GameData thread, the save thread. Read it before calling from a thread of your
own or from a callback that runs somewhere else.

## Offsets and pointers

Offsets are from the start of the game's main module, and each build of the game has its own;
[`kc_game_build`](./version#kc_game_build) says which build is running and [`kc_main`](./kc#kc_main) gives the module's
address. Pointers to game objects (`void *actor` and the like) are the game's own objects. KorokCore doesn't copy or
own them, and an actor pointer is only good while the actor exists. An actor you spawn is held through its
[`kc_handle`](./actors#kc_handle) instead.

## Versions

`KC_VERSION` is the version of the headers you built against. Pass it to [`kc_register`](./kc#kc_register), which
refuses a plugin built for a newer KorokCore than the one installed.
