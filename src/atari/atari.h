/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

/*
 * The Atari build (Makefile.atari, TARGET_ATARI): what the game's own
 * sources need that neither the toolchain's C library nor STDL's SDL2
 * add-on has, and the Atari layer's own calls. opentyr.h includes it,
 * so every source has it.
 */
#ifndef ATARI_H
#define ATARI_H

#include <stdbool.h>
#include <stddef.h>

/* C99's float maths, of which MiNTLib's libm has only the doubles
 * (math_atari.c). The game calls these a few times a frame at most. */
float atari_sinf(float x);
float atari_cosf(float x);
float atari_atanf(float x);
float atari_sqrtf(float x);
float atari_floorf(float x);
float atari_roundf(float x);
float atari_fabsf(float x);
float atari_powf(float x, float y);

#define sinf   atari_sinf
#define cosf   atari_cosf
#define atanf  atari_atanf
#define sqrtf  atari_sqrtf
#define floorf atari_floorf
#define roundf atari_roundf
#define fabsf  atari_fabsf
#define powf   atari_powf

/* SDL2 calls the add-on leaves out (sdl_atari.c). An undeclared SDL2
 * call is a compile error there by design; these are the ones the game
 * uses that have an answer on an Atari. */
size_t atari_strlcpy(char *dst, const char *src, size_t size);
const char *atari_scancode_name(int scancode);
int atari_scancode_from_name(const char *name);

#define SDL_strlcpy              atari_strlcpy
#define SDL_GetScancodeName      atari_scancode_name
#define SDL_GetScancodeFromName  atari_scancode_from_name
#define SDL_JoystickUpdate()     ((void)0)  /* the event pump reads them */
#define SDL_GetNumVideoDisplays() 1

/*
 * The screen (video_atari.c).
 *
 * The game runs its logic once a frame and draws as it goes, so on a
 * machine that cannot draw and convert 35 frames a second it would run
 * slow. Instead, a frame that starts late is not shown: atari_skip_frame
 * is true while such a frame is made, and the big drawing calls
 * (backgrounds, sprites, the copy to the screen) return at once, so
 * that the game keeps its speed and shows as many frames as the machine
 * has time for.
 */
extern bool atari_skip_frame;

/* At the head of a drawing function: nothing is drawn while a frame is
 * skipped, except onto the screen itself (VGAScreenSeg), where the
 * level's status displays are drawn only when they change. */
struct SDL_Surface;
extern struct SDL_Surface *VGAScreenSeg;
#define SKIP_DRAW_IF_FRAME_SKIPPED(surface) \
	do \
	{ \
		if (atari_skip_frame && (surface) != VGAScreenSeg) \
			return; \
	} while (0)

/* Whether the frame being made is one that will not be shown, which
 * stays so until atari_frame_pace even where atari_skip_frame has been
 * cleared for something that must be drawn. */
bool atari_frame_skipped(void);

/* Called once a game frame, where the frame's wait was. With paced,
 * waits out the rest of the frame's time when there is any, and decides
 * whether the next frame is drawn; without, the next frame is drawn and
 * no time is owed. */
void atari_frame_pace(bool paced);

/* The level's screen (VGAScreenSeg) copied to the renderer, in place of
 * scale_and_render_screen: its playfield as it is, its status displays
 * where they changed. */
void atari_render_level_screen(void);

/* The screen's colours alone, staged for the next blank: a fade's
 * steps, between which nothing is drawn. */
void atari_show_palette(void);

/* --log: what the game logs goes to TYRIAN.LOG beside the program, a
 * line a message, with each level's frame counts. Without it the log
 * goes nowhere: a TT's console is the screen. */
void atari_log_to_file(void);

/* --bench=N: the title screen goes straight to its demo, every frame
 * of which is drawn with no wait, and after N of them the program ends
 * and says what they took, on the console and in BENCH.TXT. */
extern int atari_bench_frames;

#endif /* ATARI_H */
