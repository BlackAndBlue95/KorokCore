# Game time

Tears of the Kingdom runs at a variable frame rate and measures time in 30 fps frames: a delta of `1.0` means one
thirtieth of a second passed, and a slow frame gives a bigger delta. Pausing and slow motion, such as aiming a bow in
mid-air, scale the delta down. KorokCore hands you the game's own numbers, so anything you time with them
pauses and slows down with the game.

| Call | What it counts |
|---|---|
| [`kc_frame`](../reference/kc#kc_frame) | Full game frames run since start. |
| [`kc_step`](../reference/kc#kc_step) | Player steps run. |
| [`kc_step_delta`](../reference/kc#kc_step_delta) | The latest player step's delta, in 30 fps frames. |
| [`kc_time`](../reference/kc#kc_time) | Game seconds: each player step's delta added up, divided by 30. |
| [`kc_delta`](../reference/kc#kc_delta) | This thread's delta, in 30 fps frames. |

For something that moves or counts down, scale it by `kc_step_delta()` every frame, or compare against `kc_time()`:

```cpp
double until;

void Frame(void*) {
    if (until && kc_time() >= until) {
        until = 0;
        kc_log("glider: boost over");
    }
}

void StartBoost() { until = kc_time() + 5.0; }
```

The five seconds stop while the game is paused and stretch during bullet time.

`kc_delta` is the right one inside actor code, which the game runs on several cores at once, each with its own delta. On
a thread the game doesn't keep a delta for, such as a `kc_on_frame` callback's, it can read `0`; use `kc_step_delta`
there.

Don't count time with the system tick or by assuming a fixed frame rate. The game runs at 30 fps on a Switch and faster
with frame rate mods, and its own delta already accounts for either.

## Where callbacks run

[`kc_on_frame`](../reference/kc#kc_on_frame) runs once per full game frame, after input is read and before any actor
updates. Other parts of the game may be running on other cores at the same time. [`kc_on_player`](../reference/kc#kc_on_player) runs on the player's update thread, each
player step. [`kc_task`](../reference/kc#kc_task) queues a function to run once on the frame job, before that frame's
`kc_on_frame` callbacks, from any thread.
