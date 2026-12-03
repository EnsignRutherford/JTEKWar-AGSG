# JfTekWar for Atari GameStation Go

Build a native ARMv7 hard-float/NEON package with the established GCC 6.3 Stretch SDK from WSL:

```sh
SYSROOT=/mnt/d/Development/SDKs/gamestation-go-dice-stretch-armhf \
GCC6_BIN=/mnt/d/Development/mame277/.gcc6-toolchain/usr/bin \
TEKWAR_DATA_DIR=/path/to/legally-owned/TekWar \
platform/gamestation-go-build.sh
```

The package is written to `package/gamestation-go`. It contains the native `tekwar` ELF, target shared libraries, `run-jftekwar.sh`, controller mapping, Build license, and a SHA-256 manifest. No Java, JRE, or other external runtime is used.

`TEKWAR_DATA_DIR` is optional at build time. The launcher uses legally owned loose TekWar files from `/sdcard/Games/Build Engine/gamedata/tekwar` by default. Set `TEKWAR_DATA_DIR` or launch with `run-jftekwar.sh --data-dir /path/to/data` to override it.

`stuff.dat` is not required. When present, it is mounted as an optional fallback for original installations whose menu or cinematic assets remain in the archive; loose files continue to work without it.

The launcher sets `HOME` to `/sdcard/bin/jftekwar`, so settings, saves, and logs go in `/sdcard/bin/jftekwar/.jftekwar`. Set `TEKWAR_HOME` to choose a different profile parent directory.

The launcher defaults native software rendering to `640x480`. Set `TEKWAR_AGSG_RENDER_SIZE=320x240` for the fastest mode, or use a supported intermediate value such as `400x300`. The native GCC 6 build uses `-O3`, Cortex-A35 scheduling, and ARMv7 NEON auto-vectorization at every resolution.

The raw `agpio-keys` fallback maps D-pad to arrows for menus and movement, Start to Escape in gameplay and Enter in menus, A to fire or confirm, B to use or back, X to use, and Y to run. It works alongside SDL controller events. D-pad turning uses a target-only higher turn rate so it is responsive without changing keyboard or analog-stick behavior. The relative trackball source validates `/dev/input/event5` for `REL_Z` and `REL_RX` first, then discovers another matching readable event device, and feeds mouselook. Home is consumed everywhere; it exits only while JfTekWar's title mission-selection menu is visible.
