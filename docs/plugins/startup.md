# How KorokCore starts

KorokCore is built on [exlaunch](https://github.com/shadowninja108/exlaunch). The system loads it as `subsdk2`, next to the
game's own code, and runs its `exl_main` before the game's `nnMain`. From there, a start goes like this.

## Before the game runs

`exl_main` sets KorokCore up in a fixed order:

1. The hook system, and a hook on the game's `nnMain` for the log. The SDK can't open files yet at this point, so log
   lines are held in memory and written out when `nnMain` starts.
2. The version check. KorokCore reads the game's build id and logs it. Unless it is 1.2.1's or 1.4.3's, nothing below
   is armed and the game runs untouched.
3. Its own hooks, among them the module list, input, the player, saves, and the plugin loader's hook on the game's
   file mount.
4. If the version matched, all of those hooks are written into the game's code.

## Loading plugins

When the game has mounted its files, the loader reads `korokcore/plugins/` from the merged romfs:

1. Files are sorted by name. Up to 16 are taken.
2. If `starting.txt` names a plugin, that plugin crashed the last start, so it's turned off
   ([details](../troubleshooting#a-plugin-that-crashed-the-game-while-starting)).
3. Each plugin gets a row on the settings list, with its load toggle. Plugins turned off there are skipped.
4. The rest are checked: that each is an NRO, that everything it imports exists, and that it isn't a copy of another.
   The loader also reads each one's [`kc_plugin_needs`](../reference/kc#kc_plugin_needs) here, from the file. Their
   hashes go to `nn::ro`, which loads only registered code.
5. One at a time, each is loaded and its `kc_plugin_main` called. The plugin's name is in `starting.txt` while that
   runs. A plugin with needs waits until all of them have started; if one of them is missing, turned off or failed,
   it doesn't start at all, and its row says which one.

A hook a plugin sets in `kc_plugin_main` is written into the game's code before the call returns.

## Plugins that need other plugins

A plugin built on top of another one, say a weapon pack that uses a shared framework plugin, names that plugin's file
in `kc_plugin_needs`:

```c
const char kc_plugin_needs[] = "gz_core";
```

Several names go in one string, separated by spaces. With that, the plugin's `kc_plugin_main` runs after
`gz_core.nro`'s, so [`kc_find`](../reference/kc#kc_find) already sees whatever `gz_core` published. If `gz_core.nro`
is turned off or missing, the plugin stays off too instead of running half-connected, and its caption on the settings
list reads "needs gz_core.nro, which is not running" (or "not installed").

Plugins built with `plugin.mk` export `kc_plugin_needs` already. A plugin built some other way has to export it as a
global symbol, as it does `kc_plugin_main`.

## Registration closes

Next the game builds its list of modules. KorokCore adds itself as the 78th, after the game's 77, and from then on
[`kc_register`](../reference/kc#kc_register) returns `NULL` and every hook, callback and setting call returns
`KC_ECLOSED`. This is when the log gets the plugin count and each plugin's hooks.

Being in the module list is how KorokCore gets its callbacks. As the game initialises each module,
[`kc_on_module`](../reference/kc#kc_on_module) runs with its index; once all of them are done,
[`kc_on_init`](../reference/kc#kc_on_init) runs once. Apart from needs, plugins can register in any order, so
[`kc_find`](../reference/kc#kc_find) is reliable from `kc_on_init` on.

## Every frame

The game runs two job graphs per frame. Graph B reads input first; then graph A runs, and KorokCore's job goes before
the Actor module's. In it, KorokCore counts the frame, runs the tasks queued with [`kc_task`](../reference/kc#kc_task),
and then calls every [`kc_on_frame`](../reference/kc#kc_on_frame) callback in `order`. Once no Options screen is open, it
also writes out any settings that changed.
