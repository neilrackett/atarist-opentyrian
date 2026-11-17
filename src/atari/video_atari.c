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
 * The Atari TT's (and Falcon's) screen, on STDL's SDL2 add-on: video.c's
 * interface, with video_scale.c's names for the configuration file.
 *
 * Tyrian draws into three 320x200 8-bit surfaces, and VGAScreen points
 * at whichever is to be shown. The add-on converts 8-bit textures into
 * the screen's planes, so each surface has a texture laid over its own
 * pixels, with no copy. The game does not say what it changed, so a copy
 * of the screen as last pushed is kept here (shown), a surface to be
 * shown is compared with it a 16-pixel group at a time, and the bands of
 * rows with groups that differ are copied to the renderer: a menu costs
 * what moves on it. In a level the playfield is new in nearly every
 * pixel of every frame, so it is pushed as it is, neither compared nor
 * noted, and only the status displays round it are compared. (The
 * add-on can compare for itself, STDL_SDL2_HINT_COMPARE, but then keeps
 * a copy of every pixel pushed, compared or not: the playfield's cost a
 * tenth of a frame.)
 *
 * The picture is Tyrian's 320x200, 1:1, centred on TT Low's 240 rows.
 * The colours go to the screen's 256 registers, so the game's fades and
 * palette effects are the hardware's.
 */
#include "video.h"

#include "atari.h"
#include "keyboard.h"
#include "logging.h"
#include "nortsong.h"
#include "palette.h"
#include "video_scale.h"

#include "SDL_stdl.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// video.c's and video_scale.c's settings, kept so that a configuration
// file written on another machine reads and writes back as it was.
// There is one screen and nothing scales.

const char *const scaling_mode_names[ScalingMode_MAX] = {
	"Center",
	"Integer",
	"Fit 8:5",
	"Fit 4:3",
};

int fullscreen_display;
ScalingMode scaling_mode = SCALE_CENTER;

uint scaler;
const struct Scalers scalers[] = {
	{ vga_width, vga_height, NULL, NULL, "None" },
};
const uint scalers_count = COUNTOF(scalers);

SDL_Surface *VGAScreen, *VGAScreenSeg;
SDL_Surface *VGAScreen2;
SDL_Surface *game_screen;

SDL_Window *main_window = NULL;
SDL_PixelFormat *main_window_tex_format = NULL;

static SDL_Renderer *renderer = NULL;
static SDL_Palette *screen_palette = NULL;

// A texture over each surface's pixels
enum { SCREEN_COUNT = 3 };
static SDL_Surface *screen_surfaces[SCREEN_COUNT];
static SDL_Texture *screen_textures[SCREEN_COUNT];

// The screen as last pushed to the renderer, to compare what is shown
// next with. The level's playfield is pushed without being noted here:
// while shown_playfield_stale, that part is not known.
static Uint8 *shown;
static bool shown_playfield_stale;

// The screen in groups of 16 pixels across and bands of 8 rows down: the
// groups of each band that the screen to be shown has new
enum
{
	GROUP_COUNT = vga_width / 16,
	BAND_ROWS = 8,
	BAND_COUNT = vga_height / BAND_ROWS,

	// The level's playfield, 264x184, in whole groups and bands
	PLAYFIELD_GROUPS = 17,
	PLAYFIELD_ROWS = 184,
};

static Uint32 band_groups[BAND_COUNT];

typedef Uint32 __attribute__((__may_alias__)) PixelLong;

// When the copy of the frame being shown began (the benchmark's)
static Uint64 show_start;

// Frame skipping (atari.h)
bool atari_skip_frame = false;
int atari_bench_frames = 0;

// At most this many frames in a row are not shown: with the game's 35
// frames a second, at least 5.8 a second are. (4 kept a TT at Hatari's
// 16 MHz, which is how a real one plays, to 71-85% of the game's speed
// in the first level; 5 gives 92-98%.)
enum { MAX_SKIPPED_FRAMES = 5 };

// Whether the frame being made is skipped: atari_skip_frame as the
// frame's wait set it
static bool frame_skipped;

// When the game frame being made should end; fixed point UQ22.10 in
// milliseconds, as nortsong.c's.
static Uint32 pace_end;
static bool pace_started;
static int skipped_frames;

// The benchmark's counts, and its times on the 38400Hz counter
static unsigned long bench_frames;
static Uint64 bench_start, bench_show_time;

// A sum of the screen as drawn at every 16th of its frames, which two
// builds that draw the same must agree on, and the time it took, which
// is not the game's
static Uint32 bench_sum;
static Uint64 bench_sum_time;

static void stage_palette(void)
{
	if (palette_changed)
	{
		// One call for all 256: the add-on stages them for the blank
		// that shows the next page.
		SDL_SetPaletteColors(screen_palette, current_palette(), 0, 256);
		palette_changed = false;
	}
}

void init_video(void)
{
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
	{
		logFatal("Failed to initialize SDL video: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	// The software surfaces that the game renders to.
	VGAScreen = VGAScreenSeg = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	VGAScreen2 = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);
	game_screen = SDL_CreateRGBSurface(0, vga_width, vga_height, 8, 0, 0, 0, 0);

	if (VGAScreen == NULL || VGAScreen2 == NULL || game_screen == NULL)
	{
		logFatal("Failed to create the screen surfaces: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	JE_clr256(VGAScreen);
	JE_clr256(VGAScreen2);
	JE_clr256(game_screen);

	main_window = SDL_CreateWindow("OpenTyrian",
		SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		vga_width, vga_height, 0);

	if (main_window == NULL)
	{
		logFatal("Failed to create window: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	renderer = SDL_CreateRenderer(main_window, -1, 0);

	if (renderer == NULL)
	{
		logFatal("Failed to create renderer: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	screen_palette = SDL_AllocPalette(256);

	if (screen_palette == NULL)
	{
		logFatal("Failed to create palette: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	STDL_SDL2_SetRenderPalette(renderer, screen_palette);

	// The screen starts black, as the renderer's is cleared below
	shown = calloc(vga_width, vga_height);

	if (shown == NULL)
	{
		logFatal("Failed to create the screen's copy: out of memory");
		exit(EXIT_FAILURE);
	}

	screen_surfaces[0] = VGAScreenSeg;
	screen_surfaces[1] = VGAScreen2;
	screen_surfaces[2] = game_screen;

	for (int i = 0; i < SCREEN_COUNT; ++i)
	{
		SDL_Surface *const surface = screen_surfaces[i];

		screen_textures[i] = STDL_SDL2_CreateTextureFrom(renderer, surface->pixels, surface->w, surface->h, surface->pitch);

		if (screen_textures[i] == NULL)
		{
			logFatal("Failed to create screen texture: %s", SDL_GetError());
			exit(EXIT_FAILURE);
		}
	}

	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderPresent(renderer);
}

void deinit_video(void)
{
	for (int i = 0; i < SCREEN_COUNT; ++i)
	{
		if (screen_textures[i] != NULL)
		{
			SDL_DestroyTexture(screen_textures[i]);
			screen_textures[i] = NULL;
		}
	}

	if (renderer != NULL)
	{
		SDL_DestroyRenderer(renderer);
		renderer = NULL;
	}

	SDL_DestroyWindow(main_window);

	if (screen_palette != NULL)
	{
		SDL_FreePalette(screen_palette);
		screen_palette = NULL;
	}

	SDL_FreeSurface(VGAScreenSeg);
	SDL_FreeSurface(VGAScreen2);
	SDL_FreeSurface(game_screen);

	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// There is one display, always full screen, and no scalers.

void reinit_fullscreen(int new_display)
{
	fullscreen_display = new_display;
}

void video_on_win_resize(void)
{
}

void toggle_fullscreen(void)
{
}

bool init_scaler(unsigned int new_scaler)
{
	(void)new_scaler;

	scaler = 0;

	return true;
}

void set_scaler_by_name(const char *name)
{
	(void)name;

	scaler = 0;
}

bool set_scaling_mode_by_name(const char *name)
{
	for (int i = 0; i < ScalingMode_MAX; ++i)
	{
		 if (strcmp(name, scaling_mode_names[i]) == 0)
		 {
			 scaling_mode = i;
			 return true;
		 }
	}
	return false;
}

void JE_clr256(SDL_Surface *screen)
{
	SDL_FillRect(screen, NULL, 0);
}

void JE_showVGA(void)
{
	// Whatever asks for the screen wants it shown: only the level's own
	// loop skips frames, and it does not come this way. What does (the
	// pause, the in-game menu) takes its own time, which the level's
	// frames do not owe.
	atari_skip_frame = false;
	pace_started = false;

	scale_and_render_screen(VGAScreen);
	present_screen();
}

// Rows [y0, y1) of a surface's pixels, groups [g0, g1), against the
// screen as shown: the groups that differ are taken into shown and
// noted in their bands.
static void compare_rows(const Uint8 *pixels, int pitch, int g0, int g1, int y0, int y1)
{
	const Uint8 *src_row = pixels + y0 * pitch + g0 * 16;
	Uint8 *shown_row = shown + y0 * vga_width + g0 * 16;

	for (int y = y0; y < y1; ++y, src_row += pitch, shown_row += vga_width)
	{
		const PixelLong *s = (const PixelLong *)src_row;
		PixelLong *d = (PixelLong *)shown_row;
		Uint32 groups = 0, bit = 1UL << g0;

		for (int g = g1 - g0; g > 0; --g, s += 4, d += 4, bit += bit)
		{
			if (s[0] != d[0] || s[1] != d[1] || s[2] != d[2] || s[3] != d[3])
			{
				d[0] = s[0];
				d[1] = s[1];
				d[2] = s[2];
				d[3] = s[3];

				groups |= bit;
			}
		}

		if (groups != 0)
			band_groups[y / BAND_ROWS] |= groups;
	}
}

// The noted groups to the renderer, from the texture over the surface
// they were compared in: bands one under the other with the same groups
// as one box for each run of groups, as the add-on takes fewer, taller
// boxes faster.
static void push_bands(SDL_Texture *texture)
{
	for (int b = 0; b < BAND_COUNT; )
	{
		const Uint32 groups = band_groups[b];

		if (groups == 0)
		{
			++b;
			continue;
		}

		const int b0 = b;

		do
		{
			band_groups[b] = 0;
			++b;
		} while (b < BAND_COUNT && band_groups[b] == groups);

		SDL_Rect rect;
		rect.y = b0 * BAND_ROWS;
		rect.h = (b - b0) * BAND_ROWS;

		for (int g = 0; g < GROUP_COUNT; )
		{
			if ((groups >> g & 1) == 0)
			{
				++g;
				continue;
			}

			const int g0 = g;

			do
				++g;
			while (g < GROUP_COUNT && (groups >> g & 1) != 0);

			rect.x = g0 * 16;
			rect.w = (g - g0) * 16;

			SDL_RenderCopy(renderer, texture, &rect, &rect);
		}
	}
}

/** Copies what a surface has new to the renderer without presenting it. */
void scale_and_render_screen(SDL_Surface *src_surface)
{
	if (atari_bench_frames != 0)
		show_start = SDL_GetPerformanceCounter();

	for (int i = 0; i < SCREEN_COUNT; ++i)
	{
		if (screen_surfaces[i] != src_surface)
			continue;

		const Uint8 *const pixels = src_surface->pixels;
		const int pitch = src_surface->pitch;

		if (shown_playfield_stale)
		{
			// What the level last pushed there is not known: all of it
			// is taken as new.
			for (int y = 0; y < PLAYFIELD_ROWS; ++y)
				memcpy(shown + y * vga_width, pixels + y * pitch, PLAYFIELD_GROUPS * 16);

			for (int b = 0; b < PLAYFIELD_ROWS / BAND_ROWS; ++b)
				band_groups[b] |= (1UL << PLAYFIELD_GROUPS) - 1;

			compare_rows(pixels, pitch, PLAYFIELD_GROUPS, GROUP_COUNT, 0, PLAYFIELD_ROWS);
			compare_rows(pixels, pitch, 0, GROUP_COUNT, PLAYFIELD_ROWS, vga_height);

			shown_playfield_stale = false;
		}
		else
		{
			compare_rows(pixels, pitch, 0, GROUP_COUNT, 0, vga_height);
		}

		push_bands(screen_textures[i]);
		return;
	}

	assert(false);
}

/*
 * The level's screen, VGAScreenSeg, to the renderer. Its playfield, the
 * 264x184 in the top left, is new in nearly every pixel of every frame:
 * it goes as it is, in the 17 groups it reaches into, with no compare
 * and no copy kept. The status displays beside and below it change now
 * and then, and are compared.
 */
void atari_render_level_screen(void)
{
	static const SDL_Rect playfield = { 0, 0, PLAYFIELD_GROUPS * 16, PLAYFIELD_ROWS };

	const Uint8 *const pixels = VGAScreenSeg->pixels;
	const int pitch = VGAScreenSeg->pitch;

	if (atari_bench_frames != 0)
		show_start = SDL_GetPerformanceCounter();

	SDL_RenderCopy(renderer, screen_textures[0], &playfield, &playfield);
	shown_playfield_stale = true;

	compare_rows(pixels, pitch, PLAYFIELD_GROUPS, GROUP_COUNT, 0, PLAYFIELD_ROWS);
	compare_rows(pixels, pitch, 0, GROUP_COUNT, PLAYFIELD_ROWS, vga_height);

	push_bands(screen_textures[0]);
}

/** Presents what scale_and_render_screen() copied to the renderer. */
void present_screen(void)
{
	stage_palette();

	// With nothing copied, or nothing changed by the copy, the add-on
	// stages the colours and does not flip.
	SDL_RenderPresent(renderer);

	if (atari_bench_frames != 0 && bench_frames != 0)
		bench_show_time += SDL_GetPerformanceCounter() - show_start;
}

void atari_show_palette(void)
{
	if (palette_changed)
	{
		stage_palette();
		STDL_SDL2_StagePalette(renderer);
	}
}

// The game's screen is the window: the mouse is already in its
// coordinates.

void mapScreenPointToWindow(Sint32 *const inout_x, Sint32 *const inout_y)
{
	(void)inout_x;
	(void)inout_y;
}

void mapWindowPointToScreen(Sint32 *const inout_x, Sint32 *const inout_y)
{
	(void)inout_x;
	(void)inout_y;
}

void scaleWindowDistanceToScreen(Sint32 *const inout_x, Sint32 *const inout_y)
{
	(void)inout_x;
	(void)inout_y;
}

/*
 * The level's frame pacing. On a PC the loop waits for the end of each
 * frame's time and starts the next. Here a frame can take longer than
 * its time, so the time owed is kept, and while a frame or more is owed
 * the next frame is not drawn (atari.h), up to MAX_SKIPPED_FRAMES in a
 * row; beyond that the game runs slow rather than show nothing.
 */

void atari_bench_frame(void);

// A level's frames, for the log: game frames run, those shown, and when
// the first began
static unsigned long level_frames, level_frames_shown;
static Uint32 level_start;

void atari_log_to_file(void)
{
	SDL_SetHint(STDL_SDL2_HINT_LOGFILE, "TYRIAN.LOG");
}

static void log_level_frames(void)
{
	if (level_frames == 0)
		return;

	const unsigned long ms = MAX(SDL_GetTicks() - level_start, 1);
	const unsigned long game_ms = level_frames * (getFramePeriod() * (unsigned long)frameCountMax) >> 10;

	logInfo("Frames: %lu in %lu ms, %lu shown: %lu.%lu a second, the game at %lu%% speed",
	        level_frames, ms, level_frames_shown,
	        level_frames_shown * 1000 / ms, level_frames_shown * 10000 / ms % 10,
	        game_ms * 100 / ms);

	level_frames = 0;
}

void atari_frame_pace(bool paced)
{
	if (atari_bench_frames != 0 && paced)
	{
		// A benchmark draws every frame and waits for none; with a
		// negative count it draws none, to time the game without its
		// drawing
		atari_bench_frame();

		if (atari_bench_frames < 0)
		{
			atari_skip_frame = frame_skipped = true;
			return;
		}

		paced = false;
	}

	if (!paced)
	{
		log_level_frames();

		atari_skip_frame = frame_skipped = false;
		skipped_frames = 0;
		pace_started = false;
		return;
	}

	// The log's count, every ten seconds of the game's time or so
	if (level_frames == 350)
		log_level_frames();

	if (level_frames++ == 0)
	{
		level_frames_shown = 0;
		level_start = SDL_GetTicks();
	}

	if (!frame_skipped)
		++level_frames_shown;

	const Uint32 period = getFramePeriod() * (Uint32)frameCountMax;
	const Uint32 max_owed = period * MAX_SKIPPED_FRAMES;
	Uint32 now = SDL_GetTicks() << 10;

	if (period == 0)
	{
		// A level that asks for no wait: every frame, as fast as they come
		atari_skip_frame = frame_skipped = false;
		skipped_frames = 0;
		pace_started = false;
		return;
	}

	if (!pace_started)
	{
		// The first frame ends now: nothing to wait for and nothing owed
		pace_started = true;
		pace_end = now - period;
	}

	pace_end += period;

	Sint32 late = now - pace_end;

	if (late < 0)
	{
		// Early: wait out the frame, which also serves the event pump
		SDL_Delay((Uint32)(-late + (1 << 9)) >> 10);

		atari_skip_frame = frame_skipped = false;
		skipped_frames = 0;
		return;
	}

	if ((Uint32)late > max_owed)
	{
		// More than skipping can make up: the game runs slow
		late = max_owed;
		pace_end = now - max_owed;
	}

	if ((Uint32)late >= period && skipped_frames < MAX_SKIPPED_FRAMES)
	{
		atari_skip_frame = frame_skipped = true;
		++skipped_frames;
	}
	else
	{
		atari_skip_frame = frame_skipped = false;
		skipped_frames = 0;
	}
}

bool atari_frame_skipped(void)
{
	return frame_skipped;
}

// A frame of the benchmark has been shown: the first starts the clock,
// and the last ends the program. (Not static: tools/atari/run.sh's
// profile starts at its symbol.)
__attribute__((noinline)) void atari_bench_frame(void)
{
	const Uint64 now = SDL_GetPerformanceCounter();

	if (bench_frames == 0)
	{
		bench_start = now;
		bench_show_time = 0;
		bench_sum = 0;
		bench_sum_time = 0;
	}

	if ((bench_frames & 15) == 0)
	{
		const Uint32 *p = VGAScreenSeg->pixels;
		Uint32 sum = bench_sum;

		for (int i = vga_width * vga_height / 4; i > 0; --i)
			sum = (sum << 5) + sum + *p++;

		bench_sum = sum;
		bench_sum_time += SDL_GetPerformanceCounter() - now;
	}

	if (bench_frames++ < (unsigned long)abs(atari_bench_frames))
		return;

	const unsigned long freq = (unsigned long)SDL_GetPerformanceFrequency();
	const unsigned long frames = bench_frames - 1;
	const unsigned long total = (unsigned long)((now - bench_start - bench_sum_time) * 1000 / freq);
	const unsigned long show = (unsigned long)(bench_show_time * 1000 / freq);

	char text[200];
	snprintf(text, sizeof(text),
	         "bench: %lu frames in %lu ms: %lu.%02lu ms a frame, %lu.%02lu of it showing the screen (screens' sum %08lx)\n",
	         frames, total,
	         total / frames, total % frames * 100 / frames,
	         show / frames, show % frames * 100 / frames,
	         (unsigned long)bench_sum);

	// The screen goes back to the desktop's before the console is
	// written to.
	SDL_Quit();

	fputs(text, stderr);

	FILE *f = fopen("BENCH.TXT", "w");
	if (f != NULL)
	{
		fputs(text, f);
		fclose(f);
	}

	exit(EXIT_SUCCESS);
}
