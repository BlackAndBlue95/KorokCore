# Your first plugin

This page builds `hello.nro`, a plugin with one setting that writes a line to the log each time a save loads.

## What you need

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `switch-dev` group, which brings devkitA64 and
  `elf2nro`. Plugins don't use libnx.
- A copy of the KorokCore repository. Plugins build against its `include` folder and `plugin/plugin.mk`.
- KorokCore installed where you test, as in [Installing KorokCore](../install).

`plugin.mk` stops with an error if `DEVKITPRO` isn't set. The devkitPro installer normally sets it; if you installed
by hand, set it to the devkitPro folder yourself.

## The project

Two files. The Makefile names the plugin and includes KorokCore's build rules:

```make
NAME := hello
include ../KorokCore/plugin/plugin.mk
```

`NAME` becomes the file name, `hello.nro`. Sources are found in `source/` unless you set `SOURCES` to other folders.
`DEFINES` adds compiler flags. `malloc` and `new` take memory from the game's heap as they need it, through
[`kc_alloc`](../reference/kc#kc_alloc).

`source/main.cpp`:

```cpp
#include <kc.h>

namespace {
    kc_plugin* self;

    void Loaded(void*) {
        if (kc_settings_get_bool(self, "greet"))
            kc_log("hello: slot %d loaded, %llu frames in", int(kc_save_slot()), static_cast<unsigned long long>(kc_frame()));
    }
}

extern "C" void kc_plugin_main() {
    self = kc_register("hello", KC_VERSION);
    if (!self) return;
    kc_settings_toggle(self, "greet", "Log each load", true);
    kc_on_loaded(self, Loaded, nullptr);
}
```

KorokCore calls `kc_plugin_main` once, early in the game's start. That is the only place a plugin can register, set
hooks and add settings: registration closes while the game is still starting. [`kc_register`](../reference/kc#kc_register)
returns `NULL` when the installed KorokCore is older than the `KC_VERSION` you built against, so the check matters.

The toggle shows up on the plugin's own page: Options, then KorokCore, then **hello**. It's labelled "Log each load",
and its value is saved for you in `sd:/korokcore/hello/config.txt`.

## Build and install

```sh
make
```

The build compiles with `-Wall -Werror`, so a warning stops it. Put `hello.nro` in a mod's romfs:

```
romfs/korokcore/plugins/hello.nro
```

Start the game and load a save. `sd:/korokcore/korokcore.log` should have:

```
korokcore: hello.nro loaded (24 KB)
korokcore: hello, 0 function, 0 inline and 0 branch hooks
hello: slot 0 loaded, 2210 frames in
```

The slot and the frame count will differ. If the plugin isn't listed as loaded, the line about it says why; see
[When a plugin does not load](../troubleshooting).

## Where to go from here

[Hooks](./hooks) covers changing the game's own code. Before writing one, look through the [reference](../reference/)
for a call that already does the job. Calls like `kc_on_frame` run off hooks KorokCore sets once for every plugin, so
using them adds no hook sites of your own.
