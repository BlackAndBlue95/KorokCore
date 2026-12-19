# When a plugin does not load

KorokCore writes everything it decides to `sd:/korokcore/korokcore.log`, and plugins write their own lines to the same
file. The log is only ever appended to, so the latest start is at the bottom. A normal start looks like this:

```
korokcore: game build 9b4e43650501a4d4 (1.2.1)
korokcore: kc-test-after.nro loaded (24 KB)
korokcore: kc-test.nro loaded (1624 KB)
korokcore 5: 2 plugins
korokcore: kc-test, 6 function, 2 inline and 1 branch hooks
korokcore: kc-test-after, 0 function, 0 inline and 0 branch hooks
korokcore: hooked sites 69/128 function, 21/96 inline, 8/96 branch
korokcore: 712 KB of code and data, 33220 bytes of registrations in 3 blocks
korokcore: 11 node classes in a table of 13880
```

The first line is the game's build id and the version it belongs to: `9b4e43650501a4d4` is 1.2.1 and
`277178b7dba1b6d4` is 1.4.3. Any other id ends with `(not a supported TotK version; nothing is armed)`, and no plugin
loads.

## The loader's messages

Each plugin gets one line after the loader has tried it.

| Line | What happened |
|---|---|
| `x.nro loaded (24 KB)` | It started, and its code and data take that much of the game's heap. |
| `x.nro not loaded: turned off` | Its load toggle on the KorokCore list is set to Disabled. |
| `x.nro not loaded: its name is too long` | File names can be 31 characters at most, `.nro` included. |
| `x.nro not loaded: too many plugins` | KorokCore loads 64 plugins. The 65th and later are skipped. |
| `x.nro not loaded: a copy of another plugin` | Two mods ship the same file under different names. The first one by name wins. |
| `x.nro not loaded: an import nothing loaded defines (kc_...)` | The plugin calls a function this KorokCore doesn't have, named in the brackets. Update KorokCore. |
| `x.nro loaded, not started: it exports no kc_plugin_main` | The file is an NRO but not a KorokCore plugin. |
| `x.nro not loaded: not an NRO` | The file is damaged or something else renamed to `.nro`. |
| `x.nro stopped the game while it started last time; ...` | See below. |

Plugins load in file name order, and the folder is the merged one: with several mods installed, all their
`korokcore/plugins/` folders count as one.

## A plugin that crashed the game while starting

KorokCore writes the name of the plugin it's about to start to `sd:/korokcore/KorokCore/starting.txt` and clears the file
when every plugin has started. If the game goes down in between, the file still holds that name at the next start.
KorokCore then turns the plugin off and logs the line above. The other plugins load as normal.

To turn it back on, set its load toggle on the KorokCore list to Enabled, or change its line in
`sd:/korokcore/KorokCore/config.txt`:

```
broken.nro = 1
```

The setting applies from the next start.

## Two hooks on the same code

If two plugins patch instructions that overlap, KorokCore stops the game on purpose rather than let one patch corrupt
the other. The log names both:

```
korokcore: a's hook at main+0x1234 overlaps b's at main+0x1230
```

Turn one of the plugins off and tell both authors. Hooks at exactly the same address don't count: those are shared, see
[Hooks](./plugins/hooks).

## The log is empty

If `korokcore.log` doesn't exist at all, KorokCore never ran. Check that `subsdk2` and `main.npdm` are both in the
`exefs` folder for title `0100F2C0115B6000`, and that no other code mod brings its own `subsdk2`.
