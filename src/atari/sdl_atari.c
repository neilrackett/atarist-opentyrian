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
 * The SDL2 calls the game uses that STDL's SDL2 add-on leaves out, and
 * the float maths MiNTLib's libm lacks (atari.h).
 */
#include "opentyr.h"

#include "SDL.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

// atari.h's macros would rename the definitions below onto themselves
#undef sinf
#undef cosf
#undef atanf
#undef sqrtf
#undef floorf
#undef roundf
#undef fabsf
#undef powf

float atari_sinf(float x)
{
	return (float)sin((double)x);
}

float atari_cosf(float x)
{
	return (float)cos((double)x);
}

float atari_atanf(float x)
{
	return (float)atan((double)x);
}

float atari_sqrtf(float x)
{
	return (float)sqrt((double)x);
}

float atari_powf(float x, float y)
{
	return (float)pow((double)x, (double)y);
}

float atari_fabsf(float x)
{
	return x < 0 ? -x : x;
}

// Every value the game rounds or floors fits a long.

float atari_floorf(float x)
{
	long i = (long)x;

	return (float)(i > x ? i - 1 : i);
}

float atari_roundf(float x)
{
	// Halves away from zero, as C99's
	return x < 0 ? -(float)(long)(0.5f - x) : (float)(long)(x + 0.5f);
}

size_t atari_strlcpy(char *dst, const char *src, size_t size)
{
	size_t len = strlen(src);

	if (size > 0)
	{
		size_t n = len < size - 1 ? len : size - 1;

		memcpy(dst, src, n);
		dst[n] = '\0';
	}

	return len;
}

// SDL2's own names for the keys an Atari keyboard has, so that a
// configuration file's keys read the same on every machine.
static const struct
{
	Uint16 scancode;
	const char *name;
}
scancode_names[] =
{
	{ SDL_SCANCODE_A, "A" }, { SDL_SCANCODE_B, "B" }, { SDL_SCANCODE_C, "C" },
	{ SDL_SCANCODE_D, "D" }, { SDL_SCANCODE_E, "E" }, { SDL_SCANCODE_F, "F" },
	{ SDL_SCANCODE_G, "G" }, { SDL_SCANCODE_H, "H" }, { SDL_SCANCODE_I, "I" },
	{ SDL_SCANCODE_J, "J" }, { SDL_SCANCODE_K, "K" }, { SDL_SCANCODE_L, "L" },
	{ SDL_SCANCODE_M, "M" }, { SDL_SCANCODE_N, "N" }, { SDL_SCANCODE_O, "O" },
	{ SDL_SCANCODE_P, "P" }, { SDL_SCANCODE_Q, "Q" }, { SDL_SCANCODE_R, "R" },
	{ SDL_SCANCODE_S, "S" }, { SDL_SCANCODE_T, "T" }, { SDL_SCANCODE_U, "U" },
	{ SDL_SCANCODE_V, "V" }, { SDL_SCANCODE_W, "W" }, { SDL_SCANCODE_X, "X" },
	{ SDL_SCANCODE_Y, "Y" }, { SDL_SCANCODE_Z, "Z" },
	{ SDL_SCANCODE_1, "1" }, { SDL_SCANCODE_2, "2" }, { SDL_SCANCODE_3, "3" },
	{ SDL_SCANCODE_4, "4" }, { SDL_SCANCODE_5, "5" }, { SDL_SCANCODE_6, "6" },
	{ SDL_SCANCODE_7, "7" }, { SDL_SCANCODE_8, "8" }, { SDL_SCANCODE_9, "9" },
	{ SDL_SCANCODE_0, "0" },
	{ SDL_SCANCODE_RETURN, "Return" },
	{ SDL_SCANCODE_ESCAPE, "Escape" },
	{ SDL_SCANCODE_BACKSPACE, "Backspace" },
	{ SDL_SCANCODE_TAB, "Tab" },
	{ SDL_SCANCODE_SPACE, "Space" },
	{ SDL_SCANCODE_MINUS, "-" },
	{ SDL_SCANCODE_EQUALS, "=" },
	{ SDL_SCANCODE_LEFTBRACKET, "[" },
	{ SDL_SCANCODE_RIGHTBRACKET, "]" },
	{ SDL_SCANCODE_BACKSLASH, "\\" },
	{ SDL_SCANCODE_NONUSHASH, "#" },
	{ SDL_SCANCODE_SEMICOLON, ";" },
	{ SDL_SCANCODE_APOSTROPHE, "'" },
	{ SDL_SCANCODE_GRAVE, "`" },
	{ SDL_SCANCODE_COMMA, "," },
	{ SDL_SCANCODE_PERIOD, "." },
	{ SDL_SCANCODE_SLASH, "/" },
	{ SDL_SCANCODE_CAPSLOCK, "CapsLock" },
	{ SDL_SCANCODE_F1, "F1" }, { SDL_SCANCODE_F2, "F2" },
	{ SDL_SCANCODE_F3, "F3" }, { SDL_SCANCODE_F4, "F4" },
	{ SDL_SCANCODE_F5, "F5" }, { SDL_SCANCODE_F6, "F6" },
	{ SDL_SCANCODE_F7, "F7" }, { SDL_SCANCODE_F8, "F8" },
	{ SDL_SCANCODE_F9, "F9" }, { SDL_SCANCODE_F10, "F10" },
	{ SDL_SCANCODE_F11, "F11" }, { SDL_SCANCODE_F12, "F12" },
	{ SDL_SCANCODE_PRINTSCREEN, "PrintScreen" },
	{ SDL_SCANCODE_SCROLLLOCK, "ScrollLock" },
	{ SDL_SCANCODE_PAUSE, "Pause" },
	{ SDL_SCANCODE_INSERT, "Insert" },
	{ SDL_SCANCODE_HOME, "Home" },
	{ SDL_SCANCODE_PAGEUP, "PageUp" },
	{ SDL_SCANCODE_DELETE, "Delete" },
	{ SDL_SCANCODE_END, "End" },
	{ SDL_SCANCODE_PAGEDOWN, "PageDown" },
	{ SDL_SCANCODE_RIGHT, "Right" },
	{ SDL_SCANCODE_LEFT, "Left" },
	{ SDL_SCANCODE_DOWN, "Down" },
	{ SDL_SCANCODE_UP, "Up" },
	{ SDL_SCANCODE_NUMLOCKCLEAR, "Numlock" },
	{ SDL_SCANCODE_KP_DIVIDE, "Keypad /" },
	{ SDL_SCANCODE_KP_MULTIPLY, "Keypad *" },
	{ SDL_SCANCODE_KP_MINUS, "Keypad -" },
	{ SDL_SCANCODE_KP_PLUS, "Keypad +" },
	{ SDL_SCANCODE_KP_ENTER, "Keypad Enter" },
	{ SDL_SCANCODE_KP_1, "Keypad 1" }, { SDL_SCANCODE_KP_2, "Keypad 2" },
	{ SDL_SCANCODE_KP_3, "Keypad 3" }, { SDL_SCANCODE_KP_4, "Keypad 4" },
	{ SDL_SCANCODE_KP_5, "Keypad 5" }, { SDL_SCANCODE_KP_6, "Keypad 6" },
	{ SDL_SCANCODE_KP_7, "Keypad 7" }, { SDL_SCANCODE_KP_8, "Keypad 8" },
	{ SDL_SCANCODE_KP_9, "Keypad 9" }, { SDL_SCANCODE_KP_0, "Keypad 0" },
	{ SDL_SCANCODE_KP_PERIOD, "Keypad ." },
	{ SDL_SCANCODE_NONUSBACKSLASH, "<" },
	{ SDL_SCANCODE_KP_EQUALS, "Keypad =" },
	{ SDL_SCANCODE_HELP, "Help" },
	{ SDL_SCANCODE_UNDO, "Undo" },
	{ SDL_SCANCODE_CLEAR, "Clear" },
	{ SDL_SCANCODE_KP_LEFTPAREN, "Keypad (" },
	{ SDL_SCANCODE_KP_RIGHTPAREN, "Keypad )" },
	{ SDL_SCANCODE_LCTRL, "Left Ctrl" },
	{ SDL_SCANCODE_LSHIFT, "Left Shift" },
	{ SDL_SCANCODE_LALT, "Left Alt" },
	{ SDL_SCANCODE_LGUI, "Left GUI" },
	{ SDL_SCANCODE_RCTRL, "Right Ctrl" },
	{ SDL_SCANCODE_RSHIFT, "Right Shift" },
	{ SDL_SCANCODE_RALT, "Right Alt" },
	{ SDL_SCANCODE_RGUI, "Right GUI" },
};

const char *atari_scancode_name(int scancode)
{
	for (size_t i = 0; i < COUNTOF(scancode_names); ++i)
		if (scancode_names[i].scancode == scancode)
			return scancode_names[i].name;

	return "";
}

int atari_scancode_from_name(const char *name)
{
	if (name == NULL || name[0] == '\0')
		return SDL_SCANCODE_UNKNOWN;

	for (size_t i = 0; i < COUNTOF(scancode_names); ++i)
	{
		// As SDL2: whatever the case
		const char *a = name, *b = scancode_names[i].name;

		while (*a != '\0' && tolower((unsigned char)*a) == tolower((unsigned char)*b))
		{
			++a;
			++b;
		}

		if (*a == '\0' && *b == '\0')
			return scancode_names[i].scancode;
	}

	return SDL_SCANCODE_UNKNOWN;
}
