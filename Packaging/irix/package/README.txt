DevilutionX for SGI IRIX
Diablo and Hellfire
BETA
=================================================================

THIS IS A MODIFIED VERSION of DevilutionX 1.5.6, not one made by the DevilutionX project.
It was changed to run on IRIX, to draw through OpenGL 1.1, and got a launcher.

It's the program only.  You need your own copy of Diablo for its files, or the free
shareware version.

What you need
-------------
- IRIX 6.5
- the file diabdat.mpq from the Diablo CD or from gog.com, or spawn.mpq of the shareware
  version:
  https://github.com/diasurgical/devilutionx-assets/releases/download/v2/spawn.mpq
- for Hellfire also hellfire.mpq, hfmonk.mpq, hfmusic.mpq and hfvoice.mpq, in the same
  folder.  Their names have to be in small letters.  HELLFIRE HAS NOT BEEN TESTED.

Diablo and the shareware version have been started and tried for a short time only.  Save
often.

Nothing else has to be installed.  It has been tested on one machine, an Octane with two
processors, V12 graphics and IRIX 6.5.30.  There it draws 60 pictures a second in town at
640x480, and about 45 at 1024x768, both filling a screen of 1600x1200.

BACK UP YOUR SAVED GAMES FIRST if you have played with an older DevilutionX.  This one uses
the same folder, and the older one may not be able to read what this one saves:

    .local/share/diasurgical/devilution   in your home folder

Playing
-------
Choose Find > Games on the Toolchest and open DevilutionX.  If its icon looks like any
other program, log out and in again.  Or in a terminal:

    /usr/local/bin/devilutionx-launcher

The first time, press Browse... and open the folder that has the game files.  The games
that are in it can then be chosen.

- Drawing: OpenGL scales the picture to your screen and is the fastest with good graphics.
  Plain changes the resolution of the monitor instead.
- Resolution: 640x480 is what Diablo was made for.  Larger shows more of the world, makes
  everything smaller, and is slower.

There is no multiplayer in this version.

The launcher and the menu of the game change the same settings.  View log shows what the
last run said.  The launcher keeps its own files in .devilutionx-launcher in your home
folder.

Removing it
-----------
    versions remove devilutionx

This leaves your game files, saved games and settings.

Source code and licences
------------------------
DevilutionX is under the Sustainable Use License: free of charge, for non-commercial use
only.  See the folder "licenses" for this and for the parts by others.  There is no
warranty.

The source code, and where to report problems with this version:

    https://github.com/mzryz/devilutionx-irix

The changed SDL is in the branch irix-sdl12 of https://github.com/mzryz/gemrb-irix.

Please don't report problems with this version to the DevilutionX project, which has
nothing to do with it.

Diablo and Hellfire are trademarks of Blizzard Entertainment, Inc., which has nothing to do
with this either.

Thanks
------
- the DevilutionX project, https://github.com/diasurgical/devilutionX, and Devilution
- SGUG-RSE and all its contributors, for the compiler it's built with, and for bringing
  DevilutionX to IRIX first: https://github.com/sgidevnet/sgug-rse
- Sam Lantinga and everyone who made SDL
