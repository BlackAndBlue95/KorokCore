---
title: KorokCore
titleTemplate: false
aside: false
editLink: false
prev: false
next: false
---

<h1 class="kc-title">
  <img class="on-light" src="/logo-light.svg" alt="KorokCore" width="648" height="162">
  <img class="on-dark" src="/logo-dark.svg" alt="" width="648" height="162">
</h1>

KorokCore loads plugins into The Legend of Zelda: Tears of the Kingdom, versions 1.2.1 and 1.4.3. A plugin is a small
`.nro` file that ships inside an ordinary romfs mod. KorokCore starts it once the game has mounted its files and
gives it 576 functions for the game's actors, saves, controls, camera, Options screen and more.

## Playing

<div class="kc-index">

- [Installing KorokCore](./install)
  Where the two files go on a Switch running Atmosphère, in Ryujinx and in Eden.
- [When a plugin does not load](./troubleshooting)
  Reading `korokcore.log`, turning a plugin back on, and what each loader message means.

</div>

## Writing plugins

<div class="kc-index">

- [Your first plugin](./plugins/first-plugin)
  devkitPro, a two-line Makefile and a plugin that writes to the log when a save loads.
- [Hooks](./plugins/hooks)
  Replacing a game function, running code before one instruction, and sharing a site with other plugins.
- [Settings](./plugins/settings)
  A page of your own in the game's Options screen.
- [Save data](./plugins/saves)
  Bytes of your own that are saved and loaded with each of the game's save files.
- [Game time](./plugins/time)
  Frames, player steps and deltas, counted the way the game counts them.
- [How KorokCore starts](./plugins/startup)
  From the moment the system loads KorokCore up to your `kc_plugin_main`.
- [Limits](./plugins/limits)
  The few things with a fixed size, and what happens when one fills up.

</div>

## Reference

<div class="kc-index">

- [Conventions](./reference/)
  Return codes, threads, offsets, and when registration closes.
- [Core](./reference/kc)
  `kc_register`, hooks, frame callbacks and messages between plugins.
- [Actors](./reference/actors)
  Finding, spawning and changing the game's actors. The sidebar lists the other 28 headers.

</div>
