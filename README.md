# DevilutionX for SGI IRIX

*Diablo* running natively on an SGI workstation: on the whole screen, scaled with OpenGL, and started from a launcher
made for the IRIX desktop.

> **This is a modified version of [DevilutionX](https://github.com/diasurgical/devilutionX) 1.5.6.** It is an unofficial
> fan port, not made or supported by the DevilutionX project or Blizzard Entertainment. Please
> [report problems here](https://github.com/mzryz/devilutionx-irix/issues) and not to them.

<p align="center"><img src="Packaging/irix/pictures/launcher.png" alt="The launcher on the desktop of an SGI Octane"></p>

**The launcher** is a native Motif program. Show it the folder with your game files, and it offers the games it finds
there: Diablo, Hellfire or the shareware version. It changes the same settings as the game's own menu, says so when
something goes wrong, and shows the log.

<p align="center"><img src="Packaging/irix/pictures/opengl.png" alt="Diablo on an Octane, 1024x768, scaled with OpenGL"></p>

**The OpenGL output** was written for this port. The game still draws its own pictures; the graphics hardware then colours
and scales them to the size of the screen, smooth or with sharp pixels. It needs only OpenGL 1.1.

**This is a beta.** Diablo and the shareware version start and play, but haven't been played far. Save often.
**Hellfire hasn't been tested at all**, and there is no multiplayer. The full games' files aren't included, so you need
your own copy, or the free shareware file.

The work is in the branch `irix`. DevilutionX's own readme is [README-DevilutionX.md](README-DevilutionX.md).

## Install the package

Get the `.tardist` file from the [releases page](https://github.com/mzryz/devilutionx-irix/releases).

It needs **IRIX 6.5**, and one of these:

- `diabdat.mpq` from the Diablo CD or from [GOG](https://www.gog.com/game/diablo)
- [`spawn.mpq`](https://github.com/diasurgical/devilutionx-assets/releases/download/v2/spawn.mpq), the free shareware version
- for Hellfire, `diabdat.mpq` and also `hellfire.mpq`, `hfmonk.mpq`, `hfmusic.mpq` and `hfvoice.mpq` in the same folder,
  with their names in small letters

Nothing else has to be installed: no SGUG-RSE, Freeware or other packages. It has been tested on one machine:

| Machine | Result |
|---|---|
| Octane, two 400 MHz R12000, V12, IRIX 6.5.30 | In town 60 pictures a second at 640x480, about 45 at 1024x768, both scaled to 1600x1200 |

1. **Back up your saved games** in `~/.local/share/diasurgical/devilution` if you have played with an older DevilutionX.
   The older one may not be able to read what this one saves. Remove SGUG-RSE's old package, if you have it, so that you
   don't start the wrong one.
2. Open the file with Software Manager, or install it as root with `inst -a -f` and the file's name.
3. Log out of the desktop and in again. Then choose **Find > Games** on the Toolchest and open **DevilutionX**, or type
   `/usr/local/bin/devilutionx-launcher` in a terminal.
4. Press **Browse...** and open the folder with the game files.

To remove the program, type `versions remove devilutionx` as root. That leaves your game files, saved games and settings.

## What was changed

- **The launcher**, in [Packaging/irix/launcher](Packaging/irix/launcher).
- **The OpenGL 1.1 output**, in [gl_output.cpp](Source/utils/gl_output.cpp): `Upscale=1` in `diablo.ini`. With `Upscale=0`
  the monitor switches its resolution instead, with a [changed SDL 1.2](https://github.com/mzryz/gemrb-irix/tree/irix-sdl12).
- **Big-endian fixes**: reading the game's files, and one value of items in saved games.
- **The frame rate limit** works around IRIX's long sleeps, which had held the game at 40 pictures a second.

A recorded game of the DevilutionX project's tests, played back on the Octane, ends with exactly the same saved game as on
a PC.

## Build it yourself

It's compiled on a Linux PC, with CMake, Ninja, and GCC 9.2 as a cross-compiler for IRIX, plus the libraries and headers of
an IRIX machine with [SGUG-RSE](https://github.com/sgidevnet/sgug-rse). The compiler isn't part of this. The start of
[Packaging/irix/build](Packaging/irix/build) says where it looks for them. The changed SDL has to be next to this:

    git clone -b irix https://github.com/mzryz/devilutionx-irix.git
    git clone -b irix-sdl12 --single-branch https://github.com/mzryz/gemrb-irix.git sdl12
    cd devilutionx-irix
    env IRIX_CROSS=/where/it/is Packaging/irix/build

The result is in `build-irix`. [Packaging/irix/package/make](Packaging/irix/package/make) then makes the package on an IRIX
machine. Building on IRIX itself with SGUG-RSE's GCC may work too, but hasn't been tried.

## Thanks

- the [DevilutionX](https://github.com/diasurgical/devilutionX) project, and Devilution before it
- [SGUG-RSE](https://github.com/sgidevnet/sgug-rse) and all its contributors, who brought DevilutionX to IRIX first, and
  gave IRIX a modern compiler
- Sam Lantinga and everyone who made SDL

## Licence

DevilutionX and this port are under the [Sustainable Use License](LICENSE.md): free of charge, and for non-commercial use
only. The libraries in it have their own licences, which are in the folder `licenses` of the package. Diablo and Hellfire
are trademarks of Blizzard Entertainment, Inc.
