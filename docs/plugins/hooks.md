# Hooks

A hook changes the game's own code. KorokCore has three kinds, and all of them take an offset from the start of the
game's main module, so `0xec98cc` means `main+0xec98cc`. An offset belongs to one build of the game: the frame step
below is at `0xec98cc` on 1.2.1 and at `0x1b0834` on 1.4.3. [`kc_game_build`](../reference/version#kc_game_build) says
which build is running, so a plugin carries an offset for each and picks one. KorokCore arms nothing on any other build,
and no plugin runs there.

The examples below are the hooks KorokCore's own test plugin sets, and they build as one plugin.

## Replacing a function

[`kc_hook_func`](../reference/kc#kc_hook_func) points a function's entry at yours. `orig` receives whatever should run
next: call it to let the game's function run, or don't, and the game's code is skipped.

```cpp
#include <atomic>
#include <kc.h>

kc_plugin* self;

// kc_game_build() on 1.4.3; plugins only run on 1.2.1 and 1.4.3, so anything else is 1.2.1
constexpr uint64_t Build143 = 0xd4b6a1dbb7787127;

// an offset on each build
struct Ver {
    uintptr_t v121, v143;
    operator uintptr_t() const { return kc_game_build() == Build143 ? v143 : v121; }
};

// float (float*): the game's frame step, called on every thread each frame
constexpr Ver FrameStep = {0xec98cc, 0x1b0834};
float (*frameStepNext)(float*);
std::atomic<uint32_t> steps;

float FrameStepHook(float* counter) {
    steps.fetch_add(1, std::memory_order_relaxed);
    return frameStepNext(counter);
}

extern "C" void kc_plugin_main() {
    self = kc_register("hooks", KC_VERSION);
    if (!self) return;
    if (kc_hook_func(self, FrameStep, 0, reinterpret_cast<void*>(FrameStepHook), reinterpret_cast<void**>(&frameStepNext)) != KC_OK)
        kc_log("hooks: no frame step hook");
}
```

Several plugins can hook the same function. The game calls the handler with the lowest `order` first; its `orig` is the
next handler, and the last handler's `orig` is the game's own code. Equal orders run in the order the plugins
registered, which is their file name order. A handler that doesn't call `orig` stops everything after it, other
plugins' handlers included, so only skip it when that is the point.

## Running code before an instruction

[`kc_hook_inline`](../reference/kc#kc_hook_inline) calls your function before the instruction at the offset runs, with
every register in a [`kc_regs`](../reference/kc#kc_regs). Change a register and the game sees the new value. `sp` is
there to read; writes to it are ignored.

```cpp
// inside the GameData float getter; x0 still holds its first argument there
constexpr Ver FloatGet = {0x19d8d04, 0x2aa0e0c};

void FloatGetHook(kc_regs* r, void*) {
    const uint64_t first = r->x[0];
    // ...
}

// in kc_plugin_main
kc_hook_inline(self, FloatGet, 0, FloatGetHook, nullptr);
```

Inline hooks at one address share it the same way function hooks do, lowest `order` first.

## Replacing one instruction

[`kc_hook_branch`](../reference/kc#kc_hook_branch) swaps one instruction for a jump into KorokCore. Your function gets
the registers and the instruction's address, and returns the address the game carries on from. It's the hook for a
`bl` you want to redirect or a branch you want to decide yourself. When you replace a `bl`, set the link register as the
`bl` would have. A plain `b` leaves it alone, and the same call can be either one depending on the build:

```cpp
// in the GameData uint getter: a bl on 1.2.1, a b on 1.4.3, where the getter ends in a tail call
constexpr Ver UIntGetCall = {0x19da8bc, 0x2ab1fd4}, UIntGetTarget = {0x1068318, 0x2ab1f18};

uintptr_t UIntGetBranch(kc_regs* r, uintptr_t site, void*) {
    if (kc_game_build() != Build143) r->x[30] = site + 4;
    return kc_main() + UIntGetTarget;
}

// in kc_plugin_main
kc_hook_branch(self, UIntGetCall, UIntGetBranch, nullptr);
```

Only one plugin can own a branch site. The jump uses `x17`, so don't branch-hook an instruction after which the game
still needs the value in it. Around a `bl` that never happens: any call is allowed to trash `x17`.

## Limits and errors

Every hook site comes out of a fixed pool, shared by all plugins and by KorokCore itself:

| Kind | Sites | Handlers per site |
|---|---|---|
| Function | 128 | any number |
| Inline | 96 | any number |
| Branch | 96 | 1 |

The end of every start logs how much is used, for example `hooked sites 70/128 function, 21/96 inline, 1/96 branch`.
Handlers are kept with KorokCore's other registrations, which the same log reports in bytes.

The hook calls return [`KC_OK`](../reference/kc#KC_OK) or one of these:

- `KC_EFULL`: the pool for that kind is used up, or the game's heap had no room for the handler. A full pool also
  writes a log line naming your plugin and the offset.
- `KC_ECONFLICT`: the address already has a hook of another kind, or it's a branch site someone already owns.
- `KC_ECLOSED`: registration has closed. Set hooks from `kc_plugin_main`.
- `KC_EARGS`: a missing plugin, offset or function, or no `orig` for a function hook.

A hook is live as soon as the call returns `KC_OK`.

::: danger
Patches that overlap without sharing an address are refused at the moment they would be written, and that stops the
game, with a log line naming both plugins and both offsets. A function hook can write up to 20 bytes at its entry, so
keep other hooks clear of the first five instructions of a function someone else hooks.
:::
