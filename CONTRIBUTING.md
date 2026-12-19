# Contributing

## Building

KorokCore builds with devkitPro (devkitA64, libnx and switch-tools) and Python 3:

    make

On a stock aarch64-none-elf GCC, which has no `-mtp=soft`, build with `make EXL_TP=`; nothing in KorokCore uses compiler
TLS. The build goes to `deploy/`: put `subsdk2` and `main.npdm` in `atmosphere/contents/0100F2C0115B6000/exefs/`.

Plugins build with `plugin/plugin.mk`; see the top of that file and `include/kc.h`.

## Changes

- Test what you change in game, on both TotK 1.2.1 and 1.4.3.
- Game addresses are offsets into main, one for each build. Name them in `source/program/game.hpp` as a `Ver` with a
  comment on what they are.
- Keep to the style around you. Comments are a line, two at most.
- One change per commit, with a short subject in the imperative ("Add kc_foo", not "Added kc_foo").
- A new kc_ call goes in `include/kc.h` or `include/kc/`, with a comment saying what it does, which thread it runs on and
  what it returns when it can't.

By contributing you agree to license your work under the GPL-2.0, as the rest of KorokCore is.
