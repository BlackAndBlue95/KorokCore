# Installing KorokCore

KorokCore is two files, `subsdk2` and `main.npdm`. Both go in the game's `exefs` folder. Plugins are separate: each mod
that uses KorokCore brings its own `.nro` files in its romfs, under `korokcore/plugins/`.

You need Tears of the Kingdom with the 1.2.1 or the 1.4.3 update. On any other version KorokCore starts, writes one line to its log
and does nothing else, so the game runs as if it weren't there.

## Getting the files

Every push to the repository builds `korokcore-dev.zip` and puts it on the
[`dev` release](https://github.com/BlackAndBlue95/KorokCore/releases/tag/dev). Inside is the Atmosphère layout:

```
atmosphere/contents/0100F2C0115B6000/exefs/subsdk2
atmosphere/contents/0100F2C0115B6000/exefs/main.npdm
```

## Switch with Atmosphère

Copy the `atmosphere` folder from the zip to the root of your SD card. A mod's plugins end up in
`atmosphere/contents/0100F2C0115B6000/romfs/korokcore/plugins/` when you install the mod as usual.

## Ryujinx

Right-click the game, choose **Open Mods Directory**, and make a folder for KorokCore with an `exefs` folder inside it:

```
mods/contents/0100f2c0115b6000/KorokCore/exefs/subsdk2
mods/contents/0100f2c0115b6000/KorokCore/exefs/main.npdm
```

A mod with plugins sits next to it in its own folder, with them in `romfs/korokcore/plugins/`. Ryujinx's SD card is the
`sdcard` folder in its data folder (**File > Open Ryujinx Folder**); KorokCore writes its log there.

## Eden

Right-click the game and choose **Open Mod Data Location**. The layout is the same as Ryujinx's, one folder per mod:

```
load/0100F2C0115B6000/KorokCore/exefs/subsdk2
load/0100F2C0115B6000/KorokCore/exefs/main.npdm
```

Eden's SD card is the `sdmc` folder in its data folder.

## Checking that it runs

Open the Options screen from the title screen or the pause menu. There is a **KorokCore** button under the amiibo one,
and it opens a list of the plugins that were found. If the button is missing, look at the log described in
[When a plugin does not load](./troubleshooting).

::: warning
KorokCore takes the `subsdk2` slot. Another code mod that also ships a `subsdk2` replaces it, or is replaced by it,
depending on which one the loader picks up. Mods that need KorokCore come as plugins, so they don't need a slot of
their own.
:::

The TotK PC recompilation does not run KorokCore. Its mod builder turns down KorokCore's hooks, and it has no way to
load plugins while the game runs.
