#!/bin/bash
# tools/atari/run.sh NAME "cmd;cmd;..."
#
# Runs dist/TYR_TT.TOS, or on an ST, an STE or a Mega STE dist/TYR_ST.TOS,
# under Hatari, headless, from a hard disk folder of its own with the
# game's data beside it, then plays a ;-separated script against Hatari's
# command fifo. Output goes to tmp/atari/NAME/: log (the console), shots/
# (screenshots) and hd/ (the drive, with any OPENTYR.CFG, TYRIAN.SAV,
# TYRIAN.LOG or BENCH.TXT the program wrote).
#
# Commands:
#   sleep N          wait N seconds (host time)
#   waitfor STR      wait for STR in the console log (up to 10 minutes)
#   waitfile STR F   wait for STR in the drive's file F (BENCH.TXT...)
#   shot             a screenshot
#   recsound         start recording the sound to NAME/sound.wav, or stop
#   key VAL          press and release a key: an ST scancode in hex
#                    (0x1c Return, 0x01 Esc, 0x39 space, 0x48 up, 0x50
#                    down, 0x4b left, 0x4d right) or a character
#   keydown VAL / keyup VAL
#   fifo CMD...      a raw command for the fifo
#   waitexit         wait for the emulator to end (up to 15 minutes): after
#                    prof, or a program that ends by itself
#   prof FROM TO [N] profile from the program's first arrival at symbol
#                    FROM until it reaches TO (for the Nth time, given N:
#                    "prof _atari_frame_pace _atari_frame_pace 500" is 500
#                    of a level's frames as played, the ones not shown
#                    among them), into NAME/profile.txt, and
#                    quit. Symbols are build-atari/TYR_TT.TOS's (give it
#                    as PROG), with their leading underscore; send it
#                    once the program is running (after a sleep).
#                    "prof _atari_bench_frame _exit" with ARGS=--bench=N
#                    profiles the benchmark's frames, and
#                    tools/atari/profagg.py sums the result by function.
#
# Environment:
#   MACHINE  tt (default; TOS 3.06, 2 MB ST-RAM + 4 MB TT-RAM, VGA),
#            tt16 (that TT with Hatari's CPU clock at 16 MHz, which is
#            about what a real TT's frames take), tt4 (a TT with 4 MB of
#            ST-RAM alone), falcon (EmuTOS 512K,
#            14 MB, VGA; MON=rgb for RGB), megaste (TOS 2.06, 4 MB: STDL
#            runs it at 16 MHz with the cache), ste (TOS 1.62, 4 MB), st
#            (TOS 1.04, 4 MB)
#   ARGS     the program's arguments (written to the drive as ARGS.TXT,
#            which the program reads when it has none: Hatari cannot
#            give an autostarted program any)
#   PROG     the program (default dist/TYR_TT.TOS, or dist/TYR_ST.TOS on
#            a machine with a 68000; build-atari/TYR_TT.TOS and
#            build-atari/TYR_ST.TOS have their symbols, for prof)
#   PRGNAME  the program's name on the drive (default its own). With prof,
#            give another (PRGNAME=TYRPROF.TOS): see below
#   FF       fast-forward on (default) or off (for real-time behaviour)
#   CFG      an OPENTYR.CFG to start from; TCFG a TYRIAN.CFG
#   TOSDIR   where the TOS images are (default ../ataritt-doom/tmp/tos)
#   ETOS     EmuTOS, used when TOS 3.06 is not there, and for a Falcon
#            (default ../atarist-stdl/tmp/tos/etos512uk.img)
#   HATARI   the emulator (default: hatari on the PATH, else the Mac app)
set -u
NAME=$1
SCRIPT=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
TOSDIR=${TOSDIR:-$REPO/../ataritt-doom/tmp/tos}
ETOS=${ETOS:-$REPO/../atarist-stdl/tmp/tos/etos512uk.img}
MACHINE=${MACHINE:-tt}
case $MACHINE in
  st|ste|megaste) PROG=${PROG:-$REPO/dist/TYR_ST.TOS} ;;
  *)              PROG=${PROG:-$REPO/dist/TYR_TT.TOS} ;;
esac
FF=${FF:-on}
if [ -z "${HATARI:-}" ]; then
  HATARI=$(command -v hatari || echo /Applications/Hatari.app/Contents/MacOS/hatari)
fi

R=$REPO/tmp/atari/$NAME
rm -rf "$R"; mkdir -p "$R/hd" "$R/shots"
# Under its own name, by which TYR_TT.TOS finds its file to move itself
# onto a long; PRGNAME=X.TOS keeps it where TOS put it, as Hatari's
# profiler needs (it cannot take a moved program's symbols)
PRGNAME=${PRGNAME:-$(basename "$PROG" | tr a-z A-Z)}
cp "$PROG" "$R/hd/$PRGNAME"
# The data by links: 11 MB a run otherwise
mkdir -p "$R/hd/DATA"
for f in "$REPO"/dist/DATA/*; do ln "$f" "$R/hd/DATA/" 2>/dev/null || cp "$f" "$R/hd/DATA/"; done
[ -n "${CFG:-}" ] && cp "$CFG" "$R/hd/OPENTYR.CFG"
[ -n "${TCFG:-}" ] && cp "$TCFG" "$R/hd/TYRIAN.CFG"
[ -n "${ARGS:-}" ] && printf '%s\r\n' "$ARGS" > "$R/hd/ARGS.TXT"

TT_TOS=$TOSDIR/tos306uk.img
[ -f "$TT_TOS" ] || TT_TOS=$ETOS
case $MACHINE in
  tt)     MACH="--tos $TT_TOS --machine tt --mmu off --monitor vga
            --memsize 2 --ttram 4 --addr24 off --cpu-exact on --data-cache on" ;;
  tt16)   MACH="--tos $TT_TOS --machine tt --mmu off --monitor vga
            --memsize 2 --ttram 4 --addr24 off --cpu-exact on --data-cache on
            --cpuclock 16" ;;
  tt4)    MACH="--tos $TT_TOS --machine tt --mmu off --monitor vga
            --memsize 4 --cpu-exact on --data-cache on" ;;
  falcon) MACH="--tos $ETOS --machine falcon --mmu off --fpu none
            --monitor ${MON:-vga} --memsize 14 --dsp none --cpu-exact on" ;;
  megaste) MACH="--tos $TOSDIR/tos206uk.img --machine megaste --memsize 4" ;;
  ste)    MACH="--tos $TOSDIR/tos162uk.img --machine ste --memsize 4" ;;
  st)     MACH="--tos $TOSDIR/tos104uk.img --machine st --memsize 4" ;;
  *)      echo "unknown MACHINE $MACHINE" >&2; exit 2 ;;
esac

# A configuration of its own: nothing of the user's, and the sound
# recording (recsound) in the run's folder
printf '[Sound]\nszYMCaptureFileName = %s/sound.wav\n' "$R" > "$R/hatari.cfg"
FIFO=$R/fifo
LOG=$R/log
SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} SDL_AUDIODRIVER=dummy "$HATARI" \
  --configfile "$R/hatari.cfg" $MACH --fast-forward "$FF" \
  --confirm-quit false --fast-boot on --sound 44100 --statusbar off \
  --alert-level fatal --conout 2 --cmd-fifo "$FIFO" \
  --screenshot-dir "$R/shots" --screenshot-format png \
  --harddrive "$R/hd" --auto "C:\\$PRGNAME" > "$LOG" 2>&1 &
HPID=$!
for i in $(seq 1 50); do [ -p "$FIFO" ] && break; sleep 0.2; done

IFS=';' read -ra CMDS <<< "$SCRIPT"
for cmd in "${CMDS[@]}"; do
  set -- $cmd
  [ $# -eq 0 ] && continue
  case $1 in
    sleep)   sleep "$2" ;;
    shot)    echo "hatari-shortcut screenshot" > "$FIFO" ;;
    recsound) echo "hatari-shortcut recsound" > "$FIFO" ;;
    key)     echo "hatari-event keypress $2" > "$FIFO" ;;
    keydown) echo "hatari-event keydown $2" > "$FIFO" ;;
    keyup)   echo "hatari-event keyup $2" > "$FIFO" ;;
    fifo)    shift; echo "$*" > "$FIFO" ;;
    prof)    printf 'profile save %s/profile.txt\nquit\n' "$R" > "$R/prof.ini"
             printf 'profile on\n' > "$R/profon.ini"
             echo "hatari-debug symbols prg" > "$FIFO"
             echo "hatari-debug b pc = $2 :once :quiet :file $R/profon.ini" > "$FIFO"
             echo "hatari-debug b pc = $3 ${4:+:$4} :quiet :file $R/prof.ini" > "$FIFO" ;;
    waitexit) for i in $(seq 1 1800); do
               kill -0 $HPID 2>/dev/null || break
               sleep 0.5
             done ;;
    waitfor) shift
             for i in $(seq 1 1200); do
               grep -aq "$*" "$LOG" && break
               kill -0 $HPID 2>/dev/null || break
               sleep 0.5
             done ;;
    waitfile) for i in $(seq 1 1200); do
               grep -aqs "$2" "$R/hd/$3" && break
               kill -0 $HPID 2>/dev/null || break
               sleep 0.5
             done ;;
    *)       echo "unknown command: $cmd" >&2 ;;
  esac
done

sleep 1
echo "hatari-debug quit" > "$FIFO" 2>/dev/null
for i in $(seq 1 20); do kill -0 $HPID 2>/dev/null || break; sleep 0.5; done
kill -9 $HPID 2>/dev/null
tr -d '\r' < "$LOG" | grep -av "^$" | tail -${TAIL:-40}
