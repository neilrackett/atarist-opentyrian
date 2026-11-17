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
 * The Atari programs' entry. Compiled for the 68000 in both
 * (Makefile.atari), so that TYR_TT.TOS, the rest of which is 68020 code
 * (ATARI_68020), can say so on a machine without a 68020 before any of
 * that code runs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <mint/cookie.h>
#include <mint/osbind.h>

#include "asmsym.h"

// opentyr.c's main, renamed under TARGET_ATARI
int opentyrian_main(int argc, char *argv[]);

// MiNTLib: the program's stack, and the size of the blocks malloc
// takes from GEMDOS
long _stksize = 128 * 1024L;
void _mallocChunkSize(size_t size);

// A program started from the desktop as a .TOS has no arguments, and
// Hatari cannot give an autostarted one any: with none, they are read
// from ARGS.TXT beside it, if there is one (words split at white space).
#define MAX_FILE_ARGS 32

static char args_text[512];
static char *file_argv[MAX_FILE_ARGS + 1];

static int read_args_file(char *argv0, char ***argv)
{
	FILE *f = fopen("ARGS.TXT", "r");
	if (f == NULL)
		return 0;

	size_t n = fread(args_text, 1, sizeof(args_text) - 1, f);
	fclose(f);
	args_text[n] = '\0';

	int argc = 1;
	char *p = args_text;

	file_argv[0] = argv0;

	while (argc < MAX_FILE_ARGS)
	{
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
			++p;

		if (*p == '\0')
			break;

		file_argv[argc++] = p;

		while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
			++p;

		if (*p != '\0')
			*p++ = '\0';
	}

	file_argv[argc] = NULL;
	*argv = file_argv;

	return argc;
}

int main(int argc, char **argv)
{
#ifdef ATARI_68020
	long cpu = 0;

	if (Getcookie(C__CPU, &cpu) != C_FOUND || cpu < 20)
	{
		(void)Cconws("\r\nTYR_TT.TOS is for a TT or a Falcon: it needs"
		             "\r\na 68020 or better. TYR_ST.TOS runs on every"
		             " Atari.\r\n"
		             "\r\nPress any key.\r\n");
		(void)Cconin();
		return 1;
	}
#endif

	// Fewer, larger blocks from GEMDOS, which can hold only so many
	_mallocChunkSize(64 * 1024L);

	int n;
	if (argc <= 1 && (n = read_args_file(argc > 0 ? argv[0] : "", &argv)) > 1)
		argc = n;

	// MiNTLib puts the stack a multiple of 4 above the basepage, which
	// GEMDOS places only on an even address: a stack 2 bytes off a long
	// makes a 68030 read and write every long on it in two bus cycles.
	// On a long, then, with the game below it (as the Doom ports' entry).
	{
		register int ret __asm__("d0");
		register int a_argc __asm__("d1") = argc;
		register char **a_argv __asm__("a0") = argv;

		__asm__ __volatile__ (
			"move.l	%%sp,%%a1		\n\t"
			"move.l	%%sp,%%d2		\n\t"
			"and.w	#-4,%%d2		\n\t"
			"move.l	%%d2,%%sp		\n\t"
			"move.l	%%a1,-(%%sp)		\n\t"   // the old stack
			"move.l	%%a0,-(%%sp)		\n\t"
			"move.l	%%d1,-(%%sp)		\n\t"
			"jsr	" ASM_SYM(opentyrian_main) "	\n\t"
			"addq.l	#8,%%sp			\n\t"
			"move.l	(%%sp),%%sp		\n\t"
			: "=r" (ret), "+r" (a_argc), "+r" (a_argv)
			:
			: "d2", "a1", "cc", "memory");

		return ret;
	}
}
