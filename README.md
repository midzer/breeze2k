# breeze2k

A clone of Tempest 2000 in C99, SDL2 and OpenGL 2.1. It plays the Jaguar
game's 99 levels, enemies, power-ups and all three kinds of bonus zone, drawn
sharply at your screen's own resolution, and it is made to run on old
computers.

The rules and data come from the [original source](https://github.com/mwenge/tempest2k).
Some improvements come from [tempest2032](https://github.com/tempest2032/tempest2032),
a port to Rust.

**Before you share it:** the program contains original Atari music, sounds and
pictures, and nobody has given permission to redistribute those. See
[NOTICE](NOTICE).

## Build and run

You need a C compiler, CMake 3.13 or later, and the SDL2 development files
(`libsdl2-dev` on Debian and Ubuntu).

    cmake -S . -B build
    cmake --build build -j4
    build/breeze2k

The program is a single file; all data is inside it.

| CMake option | Effect |
| --- | --- |
| `-DBREEZE_GLES2=ON` | OpenGL ES 2.0 instead of OpenGL 2.1 |
| `-DBREEZE_SANITIZE=ON` | address and undefined behaviour checks, for development |

### In the browser

With [Emscripten](https://emscripten.org) set up in your shell:

    emcmake cmake -S . -B build-web
    cmake --build build-web -j4
    emrun build-web/web/index.html

`build-web/web` then holds the whole game: `index.html`, `index.js` and
`index.wasm`. Opening the page straight from the disk does not work; it needs a
web server, such as the one `emrun` starts. Any browser with WebGL 1 will do.

Settings, scores and Keys stay in the browser's local storage. Command line
options go into the address: `?arg=--level&arg=20`.

Phones and tablets show arrow keys and buttons for fire, jump, superzapper and
pause, in portrait and in landscape. Hold or tap the arrows, or slide from one to
another; between two arrows both count. A keyboard hides them, a touch brings
them back.

## Controls

| | Keyboard | Game controller |
| --- | --- | --- |
| Move | arrows, or A and D | stick or D-pad |
| Fire | Space or Z | A |
| Jump, once you have collected it | X or left Shift | B, left shoulder or left trigger |
| Superzapper | C or Return | X, right shoulder or right trigger |
| Steer in bonus zones | arrows, or W A S D | stick or D-pad |
| Pause | Escape or P | Start or Back |
| Fullscreen | F | |

Reach level 18 and you earn a Key, saved under your initials. Choose yourself
as the player on the welcome screen to start close to where you got to. Without a Key
you can start on any odd web up to 15. Each difficulty has its own scores.

If the bonus zones are slow, set Detail to Low on the welcome screen.

## Command line

    build/breeze2k --help

`--level N` practises from a level, and `--warp` starts in the bonus zone
before it. Scores do not count then. `--stats` logs the frame rate and the
time each frame takes.

Settings, scores and Keys are in `breeze2k.txt` in SDL's preferences folder:
on Linux, `~/.local/share/breeze2k/`.

## Differences from the original

Deliberate changes:

- **Picture:** any resolution and shape; wide windows show more space.
- **Sound:** 16 effects can play at once.
- **Difficulty:** Easy and Hard change the speed of enemies and bonus zones.
  Normal is the original.
- **Gates:** the bonus zone draws three solid gates and three that fade in.
- **Scores:** one table per difficulty, and six Keys instead of four.
- **Enemy limit:** the original loses track of how many enemies there may be,
  so long levels thin out. Here the count stays right.
- **No full-screen flashes:** in the feedback effects, black stays black.
- **Bonus tunnel:** it speeds up gradually, not in jumps. The original announces
  20,000 points at the end but never awards them; here it only says "Excellent".

Worth knowing:

- There are 99 levels, not 100: the original's counter stops there.
- Where the original source and the released cartridge differ, the cartridge
  wins.

Not included: Traditional, Plus, Duel and Beastly modes, the attract demo and
rotary controllers.

## Development

| Folder | Contents |
| --- | --- |
| `src/game` | The rules. Integers only, no SDL, OpenGL or allocation. All state is in one `Game` struct, so equal input always gives an equal game. |
| `src/front` | Menus, initials, saved settings and scores. No SDL either. |
| `src/render` | Drawing. One shader and one texture; most frames are one draw call. |
| `src/audio` | Effects mixer and music. |
| `src/platform` | Window, input, timing, options and replays. |
| `src/data` | Tables generated from the original source. Do not edit. |
| `tests` | Tests, and a bot that plays. |
| `tools` | Scripts that generate and check the data. |

Names in backquotes in comments, such as `rotate_web`, are labels in the
original assembly.

Run the tests, about ten seconds on a 2010 laptop:

    cd build && ctest -j4

The bot has to clear every level and win every bonus course. The `replay_*`
tests play recorded games and compare the result with a hash, so they fail
after any change to the rules. If you meant the change, copy the new hash from
the test's output into `CMakeLists.txt`.

The game runs at a fixed 60 ticks per second at any frame rate. The renderer
uses only what OpenGL 2.1, OpenGL ES 2.0 and WebGL 1 have in common. What only
the browser version needs is in `src/platform/web.c` and `web`.

To make `src/data` and `assets` again (needs Python 3):

    tools/extract.py ../tempest2k
    tools/crosscheck.py ../tempest2032    # compare the levels with the Rust port

## Licence

GPL-3.0-only, except for the original material and the libraries named in
[NOTICE](NOTICE). The full text is in [LICENSE](LICENSE).
