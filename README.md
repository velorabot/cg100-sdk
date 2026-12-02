# CG100 SDK

Write your own add-ins for a jailbroken fx-CG100 / Graph Math+.

This is the base [CG100+](https://github.com/PointOfPressure/cg100-plus) is built on: keys, fonts with maths symbols,
menus, files and saves, and the code-page protection that stops add-ins crashing on the CG100. It sits on top of
[gint](https://git.planet-casio.com/Lephenixnoir/gint) and the [fxSDK](https://git.planet-casio.com/Lephenixnoir/fxsdk)
by Lephenixnoir, using the CG100 gint fork from [cgdoom-cg100](https://github.com/cheparukhin/cgdoom-cg100).

Add-ins need a calculator jailbroken with [Casio Unlocked](https://casio-unlocked.pages.dev) (MPM add-in menu).
Help and questions: the [Casio Unlocked Discord](https://discord.gg/RHapgDBtj7) or the
[Planète Casio thread](https://www.planet-casio.com/Fr/forums/topic19785-1-casio-unlocked-jailbreak-de-la-fx-cg100-graph-math-windows-et-linux.html).

    lib/            the base (lib/cg.h is the manual)
    hello/          the smallest add-in: a square you move with the arrows
    new-addin.sh    copy hello/ into a new add-in
    build.sh        build one add-in into a .g3a
    tools/mkfont.py turn a TTF into a gint font

## 1. Toolchain (once)

You need the SH cross compiler, the fxSDK and the CG100 gint fork. Stock gint won't do: it has no OS 02.20 table.

    git clone https://github.com/cheparukhin/cgdoom-cg100 ~/cgdoom-cg100
    cd ~/cgdoom-cg100
    tools/build-toolchain.sh

It needs cmake, libpng, libusb, ncurses and Python 3 with Pillow, and takes a while (it builds GCC). Its
docs/DEVELOPMENT.md lists the pinned commits. Linux and macOS. On Windows, use WSL.

If your toolchain is somewhere else: `export CG100_TOOLCHAIN=/path/to/cgdoom-cg100/toolchain`.

## 2. Make and build an add-in

    ./new-addin.sh chess Chess      # folder, name (1-8 letters/digits)
    ./build.sh chess                # -> chess/Chess.g3a

Your code goes in `chess/src/main.c`. Icons are `chess/assets/icon-uns.png` and `icon-sel.png` (92 x 64).

## 3. Put it on the calculator

Plug the calculator in, pick USB flash drive mode, copy the `.g3a` to the drive and eject it.
Then HOME, TOOLS, pick the add-in, EXE.

## What the base gives you (lib/cg.h)

- `cg_init()` / `cg_quit()`: calculator check, code-page protection, a millisecond clock.
- Keys: `keys_update()` once a frame, then `key_down`, `key_pressed`, `key_released`, `key_repeat`;
  `key_wait()` for menus.
- Text: `font_s`, `font_m`, `font_l`, `font_mono` with Greek and maths symbols;
  `text`, `text_center`, `text_right`, `text_wrap`.
- Screens: `ui_frame`, `ui_hint`, `ui_menu`, `ui_message`, `ui_confirm`.
- Files: `file_read`, `file_write`, `file_size`, `file_delete`; `save_read` / `save_write` with a checksum.
- Images: put a PNG in the add-in's `assets/`, list it under `ASSETS` in `CMakeLists.txt`,
  declare `extern bopti_image_t img_<name>;`, draw with `dimage` / `dsubimage` (gint). 1-bit transparency.
- Emergency exit from any add-in: hold SHIFT + 7 + 3 + AC for 2 s.
- Safe start: hold DEL while launching.

## Rules that differ from fx-CG50 guides

- Old fx-CG50 `.g3a` files don't run. Only add-ins built with the CG100 gint fork do.
- Quit by returning from `main()`. Never `gint_osmenu()`, `gint_poweroff()`, `gint_set_quit_handler()`,
  and never gint's `getkey()` / `keydown()`: use the base's keys.
- Screen 396 x 224, colours RGB565: `C_RGB(r, g, b)`, each 0-31.
- Keep big arrays out of globals: static data shares 512 KiB with gint. `malloc` them (about 6 MiB free).
- File calls hand control to the OS: never per frame. Redraw the whole screen afterwards.
- 16/32-bit reads from odd addresses crash (address error).
- Binary limit 2 MiB. File names 8.3.

## Licence

LGPL-3.0-or-later, except `lib/tlb/` (GPL-2.0, from CGDoom). Details in [NOTICE.md](NOTICE.md).
Not affiliated with or endorsed by CASIO.
