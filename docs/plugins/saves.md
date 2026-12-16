# Save data

A plugin can keep its own bytes with each of the game's saves. KorokCore writes them to `korokcore.sav`, next to every
`progress.sav` the game writes, and commits the file together with the game's. The game's `TemporaryGame.sav` gets a `TemporaryKorokCore.sav` beside it.
When the player loads a save, you get back what you wrote into it, so loading an older save gives you the older data.

Register one section per plugin with [`kc_save_section`](../reference/saves#kc_save_section):

```cpp
struct State {
    uint32_t version;
    uint32_t shrinesSeen;
};
State state;

uint32_t Write(void* buf, uint32_t size, void*) {
    if (size < sizeof(state)) return 0;
    memcpy(buf, &state, sizeof(state));
    return sizeof(state);
}

void Read(const void* data, uint32_t size, void*) {
    state = {1, 0};
    if (data && size == sizeof(state)) memcpy(&state, data, sizeof(state));
}

// in kc_plugin_main
kc_save_section(self, Write, Read, nullptr);
```

`write` runs on the game's save thread while the game writes its file. Fill `buf` with at most `size` bytes and return
how many you wrote. Returning more than `size` drops your section from that save and logs
`<plugin> wrote more than it had room for; its section is left out`.

`read` runs on the game thread when a load or a new game finishes, before [`kc_on_loaded`](../reference/saves#kc_on_loaded)
and [`kc_on_new_game`](../reference/saves#kc_on_new_game). `data` is `NULL` after a new game and for a save made
without your section, such as one from before your plugin was installed, so always reset your state first. The bytes are gone once `read` returns: copy
what you need.

The whole `korokcore.sav` holds `KC_SAVE_MAX` bytes (128 KiB), shared by every plugin's section. Put a version number at
the front of yours, as above, so a later version of your plugin can still read old saves.

::: warning
`write` runs on a different thread from your game logic. If the game thread can change your state while a save is
being written, guard it, or copy it to a buffer from a frame callback and have `write` copy the buffer.
:::

## Saving and loading from a plugin

[`kc_save_to`](../reference/saves#kc_save_to) saves to a slot, [`kc_load_slot`](../reference/saves#kc_load_slot) loads
one through the same flow as Continue after a game over, and [`kc_autosave`](../reference/saves#kc_autosave) makes one
of the game's autosaves. Call them from the game thread. `kc_load_slot` returns `false` during an event or when the
game refuses; on success the world reloads and `kc_on_loaded` runs as for any load.

[`kc_on_save`](../reference/saves#kc_on_save) runs before the game packs its flags for a save, on the GameData thread.
Flags you set there miss that save, so set them earlier.
