# Settings

KorokCore adds a **KorokCore** button to the game's Options screen, under the amiibo button. It opens a list of the
plugins, each with its title on the left and two boxes on the right. The top one opens the plugin's page, and is orange
when there is one to open. Otherwise it says **Not running**, **Did not start** or **No settings**, since a plugin's
settings come from its own code. The bottom one is an Enabled/Disabled toggle for whether a plugin from the plugins
folder loads the next time the game starts. Your settings fill the page in the order you registered them. The rows are
the game's own:

- [`kc_settings_toggle`](../reference/settings#kc_settings_toggle) is an Enabled/Disabled row.
- [`kc_settings_choice`](../reference/settings#kc_settings_choice) is a row with arrows over up to 100 named options.
- [`kc_settings_slider`](../reference/settings#kc_settings_slider) is a row with arrows from `min` to `max`, at most 100 steps.
- [`kc_settings_int`](../reference/settings#kc_settings_int) is the same row over whole numbers.
- [`kc_settings_action`](../reference/settings#kc_settings_action) is a row that runs your function when A is pressed.

B goes back one step: from a page to the list, from the list to the game's options. Y on a page puts that page's
settings back to their defaults. The box at the bottom shows the help for the row in
focus. Add help with [`kc_settings_help`](../reference/settings#kc_settings_help); without it the box repeats the label.

```cpp
static kc_plugin* self;
static const char* const speeds[] = {"Slow", "Normal", "Fast"};

static void Metres(float value, char* text, uint32_t size, void*) { snprintf(text, size, "%.0f m", value); }

static bool TweaksOn(void*) { return kc_settings_get_bool(self, "on"); }

extern "C" void kc_plugin_main() {
    self = kc_register("glider", KC_VERSION);
    if (!self) return;
    kc_settings_title(self, "Glider");
    kc_settings_toggle(self, "on", "Glider tweaks", true);
    kc_settings_choice(self, "speed", "Glide speed", speeds, 3, 1);
    kc_settings_help(self, "speed", "How fast the paraglider moves forward. Normal is the game's own speed.");
    kc_settings_int(self, "lift", "Updraft height", 10, 60, 5, 30);
    kc_settings_format(self, "lift", Metres, nullptr);
    kc_settings_shown(self, "speed", TweaksOn, nullptr);
    kc_settings_shown(self, "lift", TweaksOn, nullptr);
}
```

Register settings in `kc_plugin_main`, like everything else. Text is UTF-8, so labels can be in any language the
game's font draws.

The page is named after the NRO's file, `glider` for `glider.nro`, until
[`kc_settings_title`](../reference/settings#kc_settings_title) names it.

## Rows that come and go

[`kc_settings_shown`](../reference/settings#kc_settings_shown) takes a function that says whether a row is on the page.
KorokCore asks it each time the page opens and after every change made on the page, so in the example above the speed
and height rows only appear while Glider tweaks is on. A hidden setting keeps its value, and the getters still read it.

## Formatting values

A slider shows its value with `%g` and an int with `%d`. To show something else, such as units or names for numbers,
give the row a function with [`kc_settings_format`](../reference/settings#kc_settings_format). It gets the value and
writes the text into a buffer. KorokCore calls it on the game thread whenever it makes the row's text, so keep it quick.

## Reading values

[`kc_settings_get_bool`](../reference/settings#kc_settings_get_bool),
[`kc_settings_get_int`](../reference/settings#kc_settings_get_int) (a choice's index, or an int's value) and
[`kc_settings_get_float`](../reference/settings#kc_settings_get_float) work from any thread. They read a copy kept in
memory, so calling them every frame is fine.

Each value is read from the config file the moment you register it, so the getters already give the stored value inside
`kc_plugin_main`. A plugin can decide there whether to set a hook at all. With the frame step hook from
[Hooks](./hooks):

```cpp
kc_settings_toggle(self, "count", "Count frame steps", false);
if (kc_settings_get_bool(self, "count"))
    kc_hook_func(self, FrameStep, 0, reinterpret_cast<void*>(FrameStepHook), reinterpret_cast<void**>(&frameStepNext));
```

A hook set this way only follows the setting from one game start to the next. To react while the game runs, watch for
changes instead.

## Changes

[`kc_settings_on_change`](../reference/settings#kc_settings_on_change) registers one function per plugin. It is called
on the game thread with the key, right after the player changes one of your settings on the page. Y calls it once for
each setting it changes.

[`kc_settings_set`](../reference/settings#kc_settings_set) changes a value from your own code, from any thread: a
hotkey that flips a toggle, say. The value is clamped the way the page would clamp it, saved with everything else and
shown the next time the page draws. It does not call your change function, since your own code made the change.

## Saving

Values are stored in the plugin's own config file, `sd:/korokcore/<plugin>/config.txt`, as `key = value` lines. A toggle
is stored as `0` or `1`, a choice as its index, an int as a whole number and a slider as a number. A key the file
doesn't have yet keeps its default, and is written out in the first few frames so the file lists every setting.

Changes stay in memory while the player is on the page. They're written when the player leaves the page or closes the
menu, in one write per plugin, so scrolling a slider from one end to the other doesn't write the SD card a hundred
times.

## Limits

There is no set number of settings or pages. They are kept with KorokCore's other registrations, and `KC_EFULL`
means the game's heap had no room left for one. A page longer than the screen scrolls. Past 30 toggles or 30 other
settings, a page splits into parts, and a Settings row at its top switches between them; past 16 plugins, the list
does the same with a Plugins row. Keep a page to the settings a player will change, and leave the rest to the config
file, which [`kc_config_int`](../reference/files#kc_config_int) and its siblings read.
