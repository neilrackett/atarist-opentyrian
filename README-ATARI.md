# OpenTyrian for the Atari TT, Falcon and ST

OpenTyrian on Atari machines, through the SDL2 add-on of
[STDL](https://github.com/neilrackett/atarist-stdl), the submodule in
`extern/stdl`.

| Program | For | Code |
| --- | --- | --- |
| `TYR_TT.TOS` | a TT or a Falcon (any 68020 to 68060) | 68030 |
| `TYR_ST.TOS` | every Atari: an ST, an STE, a Mega STE, a TT, a Falcon | 68000 |

`TYR_TT.TOS` is the one to play: a TT with 2 MB of ST-RAM and 4 MB of
TT-RAM is the target, and a Falcon runs it at well under half a TT's
speed. On a machine without a 68020 it says so and stops.

`TYR_ST.TOS` is the same game as 68000 code on the add-on's experimental
build for every machine. On a TT or a Falcon it shows what `TYR_TT.TOS`
does, about a tenth slower. On an ST it has STDL's 16-colour screen and
is for trying the game out, not for playing it: a Mega STE shows under a
frame a second (see "Speed").

## Running it

Put the program in a folder with the Tyrian 2.1 data files in a folder
`DATA` beside it, and run it. `./get_data.sh` fetches the freeware data
into `./data`, and the build copies it to `dist/DATA`, so `dist/` is
ready to copy to the machine, and is a hard disk folder for Hatari:

    hatari --machine tt --tos tos306.img --harddrive dist --auto 'C:\TYR_TT.TOS'

The configuration (`OPENTYR.CFG`, `TYRIAN.CFG`) and the saved games
(`TYRIAN.SAV`) are written beside the program.

Command-line options are OpenTyrian's (`--no-sound`, `--no-joystick`,
`--no-xmas`, `--data=DIR`), and two of the Atari's own:

| Option | What it does |
| --- | --- |
| `--log` | what the game logs goes to `TYRIAN.LOG` beside the program, with the frames shown and the game's speed every ten seconds of a level. Without it the log goes nowhere: a TT's console is the screen |
| `--bench=N` | the title screen goes straight to its demo, every frame of which is drawn with no wait; after N of them the program ends and says what a frame took, on the console and in `BENCH.TXT` |

A `.TOS` started from the desktop has no command line: rename the program
to `.TTP`, or put the options in a file `ARGS.TXT` beside it, which is
read when there are none.

## What it does

- **The screen.** Tyrian's 320x200 in 256 colours, 1:1, centred on TT
  Low's 240 rows, its palette in the screen's own 256 registers, so the
  game's fades and flashes are the hardware's. The game draws into its
  8-bit surfaces as on a PC, and STDL converts what changed into the
  screen's planes: in a level the playfield, new in nearly every pixel of
  every frame, is converted as it is, and the status displays beside and
  below it only where they changed; everywhere else the whole screen is
  compared and what moved is converted.
- **Game speed.** Tyrian runs its logic once a frame, 35 frames a second
  at Normal speed, and draws as it goes. A TT cannot draw and convert 35
  frames a second, so a frame that starts late is not drawn or shown: its
  logic runs, the backgrounds and sprites return at once, and the next
  frame catches up. The game keeps its speed and shows as many frames as
  the machine has time for, at least one in five; a machine too slow even
  for that runs the game slow.
- **Detail.** Normal by default (High adds whole-screen filters to some
  levels). The in-game menu (Esc) changes it, with the game speed.
- **Music** is Tyrian's own Loudness music, its player unchanged. The
  player writes OPL2 (AdLib) registers, and STDL plays each as notes on
  the YM2149: a three-voice square-wave cover of the FM music. It runs
  from the vertical blank, so it keeps its tempo however slowly the
  frames come.
- **Sound effects** play on the DMA sound, on STDL's four voices, mixed
  from the vertical blank. Tyrian's samples are signed 8 bits at 11025 Hz
  and are played as they are loaded. Tyrian's eight channels share the
  four voices: a channel cuts off its own last sound, and otherwise takes
  a free voice or the one that started longest ago.
- **Controls**: the keyboard (arrows, Space to fire, Return to change the
  rear weapon's mode, Control and Alternate for the sidekicks, P to pause,
  Esc for the menu), the mouse, and the joystick port or an
  [Xpad](https://github.com/neilrackett/atarist-xpad) pad. A tap on a key
  shorter than a frame is still seen.
- **The game is exact.** A demo played here and on a PC build of the same
  source moves the player's ship through the same positions frame for
  frame (see "Testing").

Not available: network games, the scalers and display settings (the
Graphics menu is left out of Setup), and the log on the console.

## Building

    git submodule update --init --recursive
    ./get_data.sh                  # the freeware Tyrian 2.1 data, into ./data
    make -f Makefile.atari         # dist/TYR_TT.TOS, dist/TYR_ST.TOS and dist/DATA/
    make -f Makefile.atari tt      # one program alone (or st)

Run on the host, `Makefile.atari` runs itself in
[atarist-toolkit-docker](https://github.com/sidecartridge/atarist-toolkit-docker)
through `stcmd` (gcc 4.6.4, m68k-atari-mint). It builds STDL from the
submodule with the same compiler. Objects go in `build-atari/tt` and
`build-atari/st`, with `build-atari/TYR_TT.TOS` and `TYR_ST.TOS`, the
programs with their symbols for Hatari's debugger and profiler; the
programs themselves in `dist/`.

`TYR_TT.TOS` is compiled `-m68020-60 -msoft-float -DATARI_68020` and
linked with `libstdl-sdl2.a`; `TYR_ST.TOS` is compiled `-m68000` and
linked with `libstdl-sdl2-st.a`. The source is the same: `ATARI_68020`
says only that the code may store a long at an odd address (the
background blits), that the effects mix at 12517 Hz rather than 6258,
and that the entry refuses a machine without a 68020.

The desktop build (`make`) is as it was: everything of the Atari's is
under `TARGET_ATARI`, which only `Makefile.atari` defines, or in
`src/atari/`.

## How it is put together

| File | What it is |
| --- | --- |
| `src/atari/video_atari.c` | `video.c`'s interface on the add-on: a texture over each of the game's three surfaces, the palette, the level's screen push, the frame pacing and skipping, the benchmark |
| `src/atari/sound_atari.c` | `loudness.c`'s and `opl.c`'s interfaces: the Loudness player's register writes to `STDL_OplWrite`, its updates from the vertical blank, and the effects on STDL's voices |
| `src/atari/sdl_atari.c` | the SDL2 calls the game uses that the add-on leaves out (scancode names, `SDL_strlcpy`), and C99's float maths, which MiNTLib's libm lacks |
| `src/atari/start_atari.c` | the programs' entry, 68000 code in both: `TYR_TT.TOS`'s CPU check, and `ARGS.TXT` |
| `src/atari/atari.h` | what the game's own sources see of all that, through `opentyr.h` |

The game's own sources that differ under `TARGET_ATARI`:

- `backgrnd.c`: the three background layers are drawn a tile column at a
  time, each 24-pixel row of a tile as six longs. A tile with transparent
  pixels has a note for each of its rows, made when the level is loaded
  (`varz.h`): skipped, copied, or merged under the row's mask, so no
  pixel is tested as it is drawn. This took a frame from 104 ms to 60.
  A row of tiles starts at any x, and a 68000 faults on a long at an odd
  address: there `TYR_ST.TOS` stores the tiles' longs a byte along, each
  rotated to take its last byte from the next.
- `tyrian2.c`: the level loop's present and wait
  (`atari_render_level_screen`, `atari_frame_pace`).
- `sprite.c`, `backgrnd.c`: `SKIP_DRAW_IF_FRAME_SKIPPED` at the head of
  the sprite and background blits, which draw nothing in a skipped frame
  except onto the screen itself, where the status displays are drawn.
- `nortsong.c`: the samples kept as loaded (`SoundSample`), and the frame
  period for the pacing.
- `palette.c`: the colours handed to the screen, and a fade's steps after
  the first as colour changes alone.
- `keyboard.c`: no window events, and taps shorter than a frame.
- `file.c`, `config.c`: the data in `DATA` and the user's files beside
  the program, under names TOS can keep.
- `logging.c`, `params.c`, `opentyr.c`, `config.c`: the fatal message,
  the two options, the entry's name, the Setup menu, the default detail.

## Speed

Hatari 2.6.1, cycle-exact, the first level's demo with every frame drawn
(`--bench=300`; 60 on a Mega STE, 30 on an ST):

| | ms a frame | of it showing the screen |
| --- | --- | --- |
| `TYR_TT.TOS`, TT (TOS 3.06, 2 MB + 4 MB of TT-RAM) | 59.7 | 33.4 |
| `TYR_TT.TOS`, TT with 4 MB of ST-RAM alone | 72.8 | 39.6 |
| `TYR_TT.TOS`, Falcon (EmuTOS, VGA) | 157.2 | 84.9 |
| `TYR_ST.TOS`, that TT | 67.4 | 35.4 |
| `TYR_ST.TOS`, Mega STE (TOS 2.06, 16 MHz with its cache) | 740 | 449 |
| `TYR_ST.TOS`, Mega STE, `--no-sound` | 604 | 367 |
| `TYR_ST.TOS`, ST (TOS 1.04, 8 MHz) | 1,586 | 928 |

In play on that TT, with frames skipped as above, `TYR_TT.TOS` shows the
first level at 10 to 17 frames a second, fewer where more is on screen,
with the game at full speed throughout.

On the Mega STE `TYR_ST.TOS` shows 0.8 to 0.9 frames a second with the
game at 12 to 13% of its speed: a frame that is not drawn still takes
three times a frame's 29 ms there, so skipping cannot keep the game's
speed. Its picture is STDL's 16 colours, made from the colours on
screen.

These are the emulator's figures. STDL's measurements put a real TT at
2.3 times Hatari's time over the same code, and three to four times over
copies into ST-RAM, which is where the screen's conversion writes, so
expect a real TT to show a third of those frames or fewer; the game
keeps its speed down to 7 frames a second shown. No real machine has run
either program yet.

Where a frame's time goes (the same demo, profiled):

- `TYR_TT.TOS` on the TT: the conversion to planes 33%, the background
  layers 12%, copying the playfield to the screen surface and to the
  add-on's copy of the screen 12%, sprites 9%, the brightness filter 5%,
  the music about 2%.
- `TYR_ST.TOS` on the Mega STE (the level's first 40 frames, where the
  brightness filter runs on every one): the conversion 22%, the add-on's
  copy of the screen and its note of the colours 13%, the brightness
  filter 12%, the music 13%, the background layers 11%, memory copies of the
  playfield 7%.

## Testing

`tools/atari/run.sh NAME "cmd;cmd;..."` runs `dist/TYR_TT.TOS` (or
`TYR_ST.TOS` on a machine with a 68000) under Hatari with no window,
from a hard disk folder of its own (`tmp/atari/NAME/`), and plays a
script of key presses, waits, screenshots and sound recording against
it; its header has the commands and the machines (`MACHINE=tt`, `tt4`,
`falcon`, `megaste`, `ste`, `st`). Examples:

    # the benchmark
    ARGS="--bench=300" tools/atari/run.sh bench "waitfile bench: BENCH.TXT"

    # a profile of the benchmark's frames, by function
    PROG=build-atari/TYR_TT.TOS ARGS="--bench=150" \
        tools/atari/run.sh prof "sleep 6;prof _atari_bench_frame _exit;waitexit"
    tools/atari/profagg.py tmp/atari/prof/profile.txt

    # a new game, in real time, with the log
    ARGS="--log" FF=off tools/atari/run.sh play "sleep 22;key 0x1c;sleep 2;key 0x1c;..."

    # the 68000 program on a Mega STE
    MACHINE=megaste ARGS="--bench=60" tools/atari/run.sh mste "waitfile bench: BENCH.TXT"

On a Mega STE or an ST the emulator under fast-forward runs far ahead of
the script's waits, so `prof` there wants `FF=off`.

It expects TOS 3.06, 2.06, 1.62 and 1.04 in `../ataritt-doom/tmp/tos`
(`TOSDIR`: `tos306uk.img` and so on), and for a TT falls back to EmuTOS's
512K image in `../atarist-stdl/tmp/tos` (`ETOS`), which a Falcon always
uses.

The benchmark's line ends with a sum of the screen as the game drew it at
every 16th frame, which two builds that draw the same agree on.

What has been checked, all in Hatari:

- the title screen, the menus, a new game from the keyboard, the data
  cubes, a level in real time (fire, movement, pause, the in-game menu,
  quitting the level), quitting to the desktop with the configuration
  and saved games written;
- the first demo against a PC build of the same source (macOS, SDL
  2.32): the player's position and velocity every 20 frames, the same on
  both for the 360 frames compared, with every frame drawn and again
  with frames skipped;
- sound present throughout a recording of the title music and a level
  with effects (levels measured, not listened to);
- a Falcon and a TT without TT-RAM run `TYR_TT.TOS`; an STE gets its
  message;
- `TYR_ST.TOS` draws what `TYR_TT.TOS` does (the benchmark's sum, 300
  frames on a TT), and runs the title and the demos on a Mega STE and
  the benchmark on a plain ST. Nothing was played by hand there.
