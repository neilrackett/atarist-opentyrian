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
 * The Atari's sound: loudness.c's interface and opl.c's, with neither
 * an FM emulator nor a mixing callback, which a 68030 has no time for.
 *
 * Music. The Loudness player (lds_play.c) is unchanged: it writes OPL2
 * registers, and here each write goes to STDL_OplWrite. With
 * MD/SideBlaster on the cartridge port that is a real OPL, and the music
 * is the FM music, mixed into the effects' voices; without it STDL keeps
 * the OPL2's nine channels and plays them as notes on the YM2149, a
 * three-voice square-wave cover. The player's 69.5 updates a second are
 * run from the vertical blank on STDL's clock, so the music keeps its
 * tempo however slowly the frames come, and each is an STDL_OplDelay
 * apart, so a real OPL plays them evenly spaced. The main line keeps the
 * blank's tick out while it changes the song, by a count the tick
 * checks; a tick it skips is made up at the next.
 *
 * Effects. Tyrian's samples are signed 8 bits at 11025Hz, which is what
 * STDL's voices play: four of them, mixed into the DMA sound from the
 * blank. They are played as loaded, with no conversion. Tyrian has
 * eight channels, each cutting off its own last sound: a channel keeps
 * its voice while it plays, and otherwise takes a free one or the one
 * that started longest ago.
 */
#include "loudness.h"

#include "file.h"
#include "lds_play.h"
#include "logging.h"
#include "nortsong.h"
#include "opentyr.h"
#include "opl.h"

#include "SDL.h"

#include <stdl/stdl_opl.h>
#include <stdl/stdl_time.h>
#include <stdl/stdl_vbl.h>
#include <stdl/stdl_voice.h>

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

int audioSampleRate = 0;

bool music_stopped = true;
unsigned int song_playing = 0;

bool audio_disabled = false, music_disabled = false, samples_disabled = false;

static bool audio_open = false;

// The volumes as last set, which the configuration does before the
// audio is opened
static Uint8 musicVolume = 255;
static Uint8 sampleVolume = 255;

/*
 * Music
 */

// Twice the Loudness update rate, as loudness.c has it: 69.5 Hz.
enum { LDS_UPDATE_2_RATE = 139 };

// At most this many updates a blank: more are owed only after the
// machine stood still (a disk access with interrupts off), and are
// dropped.
enum { MAX_UPDATES_PER_TICK = 4 };

// Main-line work under way on the player or the chip: the blank leaves
// both alone while it is non-zero.
static volatile int music_lock;

static bool tick_installed;
static Uint32 tick_last;       // STDL's clock at the last tick, ms
static Uint32 tick_owed;       // ms * LDS_UPDATE_2_RATE; an update is 2000

// us * LDS_UPDATE_2_RATE owed to STDL_OplDelay: an update is
// 2,000,000 / 139 us, 14388 and the remainder carried
static Uint32 update_us_owed;

// The writes reach a real OPL (MD/SideBlaster), not the YM's cover
static bool opl_fm;

// The OPL2's registers as the player wrote them: the operators' levels,
// which the music volume is added to on the way to the chip, and the
// channels' key bits, which stopping the song takes away.
static Uint8 opl_level[0x16];
static Uint8 opl_key[STDL_OPL_CHANNELS];
static bool opl_silenced;

// The channels whose instrument is noise. Tyrian's songs make their
// hi-hats on FM with the carrier at 15 times the note's frequency, 15kHz
// and up, under full feedback: a hiss on an OPL2, and a beep at the
// note's own pitch, a kilohertz or two, on a chip that has only that
// pitch to go by. Every such note in the game's 41 songs has that
// multiplier and no other note has one above 12, so on the YM those
// notes are not played. A real OPL plays them.
static bool opl_noise[STDL_OPL_CHANNELS];

// The channel whose carrier an operator's registers belong to, or -1
static int carrier_channel(unsigned int op)
{
	static const Sint8 channels[0x16] =
	{
		-1, -1, -1, 0, 1, 2, -1, -1,
		-1, -1, -1, 3, 4, 5, -1, -1,
		-1, -1, -1, 6, 7, 8,
	};

	return op < COUNTOF(channels) ? channels[op] : -1;
}

// The music volume on the YM, as an attenuation of the operators' total
// level, in its steps of 0.75 dB; 63 is silence. A real OPL's volume is
// its mix's (STDL_OplVolume): attenuating the modulators too would
// change the sound, not just its level.
static Uint8 music_attenuation;

static const float volumeRange = 30.0f;  // dB, as loudness.c's

// A real OPL's carriers made 6 dB louder, as the PC build doubles its
// emulator's output ("too quiet", loudness.c): MD/SideBlaster's mix of
// Tyrian's songs is as quiet, and STDL_OplVolume goes no louder than a
// voice. A carrier's level is its output's alone, so the sound is the
// same; one already within 6 dB of full is played at full, and a silent
// one stays silent.
enum { MUSIC_FM_BOOST = 8 };  // steps of 0.75 dB

static void write_level(unsigned int op)
{
	const Uint8 val = opl_level[op];
	int level = (val & 0x3F) + music_attenuation;

	if (opl_fm && carrier_channel(op) >= 0 && level < 0x3F)
		level = level > MUSIC_FM_BOOST ? level - MUSIC_FM_BOOST : 0;
	if (level > 0x3F)
		level = 0x3F;

	STDL_OplWrite(0x40 + op, (val & 0xC0) | level);
}

// opl.h's interface, for lds_play.c

void adlib_init(Bit32u samplerate)
{
	(void)samplerate;

	++music_lock;

	STDL_OplReset();
	opl_fm = STDL_OplIsFM() != 0;

	memset(opl_level, 0, sizeof(opl_level));
	memset(opl_key, 0, sizeof(opl_key));
	memset(opl_noise, 0, sizeof(opl_noise));
	opl_silenced = false;

	--music_lock;
}

void adlib_write(Bitu idx, Bit8u val)
{
	if (idx >= 0x40 && idx < 0x40 + COUNTOF(opl_level))
	{
		opl_level[idx - 0x40] = val;
		write_level(idx - 0x40);
		return;
	}

	if (idx >= 0x20 && idx < 0x20 + 0x16)
	{
		// The frequency multiplier
		const int channel = carrier_channel(idx - 0x20);

		if (channel >= 0)
			opl_noise[channel] = (val & 0x0F) >= 14;
	}
	else if (idx >= 0xB0 && idx < 0xB0 + COUNTOF(opl_key))
	{
		// The key bit
		if (opl_noise[idx - 0xB0] && !opl_fm)
			val &= ~0x20;

		opl_key[idx - 0xB0] = val;
	}

	STDL_OplWrite(idx, val);
}

// Every note off, as the emulator's output stopped when the song did;
// the registers stay as the player left them.
static void silence_music(void)
{
	for (unsigned int i = 0; i < COUNTOF(opl_key); ++i)
		STDL_OplWrite(0xB0 + i, opl_key[i] & ~0x20);

	opl_silenced = true;
}

// The blank: the player's updates due by now
static void music_tick(void)
{
	const Uint32 now = STDL_GetTicks();
	const Uint32 elapsed = now - tick_last;

	if (music_lock != 0)
		return;

	tick_last = now;

	if (music_stopped || music_disabled)
	{
		if (!opl_silenced)
			silence_music();

		tick_owed = 0;
		return;
	}

	opl_silenced = false;

	tick_owed += elapsed * LDS_UPDATE_2_RATE;

	for (int i = 0; i < MAX_UPDATES_PER_TICK && tick_owed >= 2000; ++i)
	{
		tick_owed -= 2000;

		update_us_owed += 2000000;
		STDL_OplDelay(update_us_owed / LDS_UPDATE_2_RATE);
		update_us_owed %= LDS_UPDATE_2_RATE;

		lds_update();
	}

	if (tick_owed >= 2000)
		tick_owed = 0;
}

// The blank's own stack: the player's call chain is more than TOS's
// supervisor stack is sure to have room for.
enum { TICK_STACK_SIZE = 4096 };
static long tick_stack[TICK_STACK_SIZE / sizeof(long)];

static void music_vbl(void)
{
	__asm__ __volatile__ (
		"move.l	%%sp,%%d0		\n\t"
		"move.l	%0,%%sp			\n\t"
		"move.l	%%d0,-(%%sp)		\n\t"
		"jsr	(%1)			\n\t"
		"move.l	(%%sp)+,%%sp		\n\t"
		:
		: "a" (tick_stack + TICK_STACK_SIZE / sizeof(long)),
		  "a" (music_tick)
		: "d0", "d1", "a0", "a1", "cc", "memory");
}

/*
 * Effects
 */

// The device's rate. The voices take a sample at any rate to this one,
// and what mixing costs goes with it: 12517 for a 68030, and for the
// program that runs on a 68000 6258, half that again (a Falcon, which
// has no 6258, gets 12517 from STDL either way).
#ifdef ATARI_68020
enum { VOICE_RATE = 12517 };
#else
enum { VOICE_RATE = 6258 };
#endif

// Tyrian's samples' rate
enum { SAMPLE_RATE = 11025 };

enum { CHANNEL_COUNT = 8, CHANNEL_VOLUME_LEVELS = 8 };

static bool voices_open = false;

static struct
{
	int channel;     // Tyrian's channel, -1 for none yet
	Uint32 started;  // when, to take the oldest
}
voices[STDL_VOICES];

static Uint32 voice_starts;

// A voice's volume (0 to 64) for each of Tyrian's channel volumes
static Uint8 voice_volumes[CHANNEL_VOLUME_LEVELS];

/*
 * The balance. Square waves on the YM2149 are far louder than 8-bit
 * samples mixed with room for four: recorded in Hatari with both volumes
 * as the game sets them, the music measured 5,400 RMS and the effects'
 * loudest seconds 3,400, and on a TT the effects were hard to hear. So
 * the music is played 6 dB down (two of the chip's volume steps) and the
 * effects half as loud again.
 */
enum { MUSIC_BASE_ATTENUATION = 8 };  // steps of 0.75 dB
enum { VOICE_LEVEL_VOLUME = 24 };     // a voice's volume for each of Tyrian's levels

/*
 * With a real OPL the effects are Tyrian's own levels again, (level + 1)
 * eighths of a voice's full volume, as loudness.c mixes them: in EmuMD
 * the demo's music then measures 830 RMS and the effects' loudest
 * seconds 1,400 to 1,800, the music 6 dB under them, much as the YM's
 * sits 4 dB under its own (and the whole a third as loud).
 */
enum { VOICE_LEVEL_VOLUME_FM = 8 };

// loudness.c's volume curve, 30 dB over 1 to 255
static float volume_factor(Uint8 volume)
{
	return volume == 0 ? 0 : powf(10, (255 - volume) * (-volumeRange / (20.0f * 255)));
}

static void set_voice_volumes(void)
{
	const float factor = volume_factor(sampleVolume);

	for (int i = 0; i < CHANNEL_VOLUME_LEVELS; ++i)
	{
		// A voice at 64 is its sample halved, so that two at full
		// volume cannot clip. Tyrian plays its effects at 2 to 5 of
		// these 8 levels, and its own mixer clipped too.
		int volume = (int)(factor * (i + 1) * (opl_fm ? VOICE_LEVEL_VOLUME_FM : VOICE_LEVEL_VOLUME) + 0.5f);

		voice_volumes[i] = MIN(volume, 64);
	}
}

// A real OPL's mix as loud as a voice at this (of 64) at full music
// volume
enum { MUSIC_FM_VOLUME = 64 };

static void set_music_attenuation(void)
{
	if (opl_fm)
	{
		STDL_OplVolume((int)(volume_factor(musicVolume) * MUSIC_FM_VOLUME + 0.5f));
		return;
	}

	// 30 dB over 1 to 255 in steps of 0.75 dB
	music_attenuation = musicVolume == 0 ? 63 : MUSIC_BASE_ATTENUATION + ((255 - musicVolume) * 40 + 127) / 255;
}

bool init_audio(void)
{
	if (audio_disabled)
		return false;

	// The player's tables are made for a rate; nothing here reads it,
	// but zero says there is no audio.
	audioSampleRate = VOICE_RATE;

	// From the main line, before the blank may write to the chip
	// (stdl_opl.h). It finds whether the chip is a real OPL, which both
	// volumes go by.
	adlib_init(audioSampleRate);
	set_music_attenuation();
	set_voice_volumes();

	music_lock = 0;
	tick_owed = 0;
	tick_last = STDL_GetTicks();

	if (STDL_AddVBL(music_vbl) < 0)
	{
		logWarn("No music: no vertical blank slot is free.");

		music_disabled = true;
	}
	else
	{
		tick_installed = true;
	}

	for (int i = 0; i < STDL_VOICES; ++i)
		voices[i].channel = -1;

	if (STDL_OpenVoices(VOICE_RATE) < 0)
	{
		// A machine with no DMA sound: music alone
		logWarn("No sound effects: %s", SDL_GetError());

		samples_disabled = true;
	}
	else
	{
		voices_open = true;
	}

	audio_open = true;

	return true;
}

void deinit_audio(void)
{
	if (audio_disabled || !audio_open)
		return;

	++music_lock;

	music_stopped = true;

	if (tick_installed)
	{
		STDL_RemoveVBL(music_vbl);
		tick_installed = false;
	}

	STDL_OplReset();

	if (voices_open)
	{
		STDL_CloseVoices();
		voices_open = false;
	}

	audio_open = false;

	lds_free();

	--music_lock;
}

static long *songPositions = NULL;
static Uint16 songsCount = 0;

static void load_song(unsigned int song_num)  // FKA NortSong.loadSong
{
	const char *filename = "music.mus";

	File file = dataFileOpen(filename, "rb");
	if (file.error)
	{
		logFatal("Failed to open file '%s': %s", filename, fileGetError(&file));
		exit(EXIT_FAILURE);
	}

	static bool first = true;
	if (first)
	{
		first = false;

		songsCount = fileReadU16(&file);

		size_t songPositionsCount = songsCount + 1;
		songPositions = malloc(sizeof *songPositions * songPositionsCount);

		for (size_t i = 0; i < songsCount; ++i)
			songPositions[i] = fileReadU32(&file);

		songPositions[songsCount] = fileGetLength(&file);

		if (file.error)
			logError("Failed to read from file '%s': %s", filename, fileGetError(&file));
	}

	if (song_num >= songsCount)
	{
		logError("Attempted to load song %u, which does not exist.", song_num);
		fileClose(&file);
		return;
	}

	long position = songPositions[song_num];
	long endPosition = songPositions[song_num + 1];
	size_t size = endPosition > position ? endPosition - position : 0;

	fileSetPosition(&file, position);

	void *data = malloc(size);
	fileReadExactly(&file, data, size);

	if (file.error)
		logError("Failed to read from file '%s': %s", filename, fileGetError(&file));

	fileClose(&file);

	// The blank must not run the player while its song is replaced
	++music_lock;

	if (!lds_load(data, size))
		logError("Failed to load song %u.", song_num);

	--music_lock;

	free(data);
}

void play_song(unsigned int song_num)  // FKA NortSong.playSong
{
	if (audio_disabled)
		return;

	if (song_num != song_playing)
	{
		music_stopped = true;

		load_song(song_num);

		song_playing = song_num;
	}

	music_stopped = false;
}

void restart_song(void)  // FKA Player.selectSong(1)
{
	if (audio_disabled)
		return;

	++music_lock;

	lds_rewind();

	music_stopped = false;

	--music_lock;
}

void stop_song(void)  // FKA Player.selectSong(0)
{
	if (audio_disabled)
		return;

	music_stopped = true;
}

void fade_song(void)  // FKA Player.selectSong($C001)
{
	if (audio_disabled)
		return;

	++music_lock;

	lds_fade(1);

	--music_lock;
}

void set_volume(Uint8 musicVolume_, Uint8 sampleVolume_)  // FKA NortSong.setVol and Player.setVol
{
	if (audio_disabled)
		return;

	if (musicVolume_ != musicVolume)
	{
		musicVolume = musicVolume_;

		++music_lock;

		set_music_attenuation();

		// The notes sounding take the new volume now
		if (audio_open)
		{
			for (unsigned int op = 0; op < COUNTOF(opl_level); ++op)
				write_level(op);
		}

		--music_lock;
	}

	if (sampleVolume_ != sampleVolume)
	{
		sampleVolume = sampleVolume_;

		set_voice_volumes();
	}
}

void multiSamplePlay(const SoundSample *samples, size_t sampleCount, Uint8 chan, Uint8 vol)  // FKA Player.multiSamplePlay
{
	assert(chan < CHANNEL_COUNT);
	assert(vol < CHANNEL_VOLUME_LEVELS);

	if (audio_disabled || samples_disabled || !voices_open)
		return;

	if (samples == NULL || sampleCount == 0)
		return;

	// The channel's own voice while it still plays there, else a free
	// one, else the one that started longest ago.
	int voice = -1;

	for (int i = 0; i < STDL_VOICES; ++i)
	{
		if (voices[i].channel == chan && STDL_VoiceActive(i))
		{
			voice = i;
			break;
		}
	}

	if (voice < 0)
	{
		for (int i = 0; i < STDL_VOICES; ++i)
		{
			if (!STDL_VoiceActive(i))
			{
				voice = i;
				break;
			}
		}
	}

	if (voice < 0)
	{
		voice = 0;

		for (int i = 1; i < STDL_VOICES; ++i)
			if ((Sint32)(voices[i].started - voices[voice].started) < 0)
				voice = i;
	}

	voices[voice].channel = chan;
	voices[voice].started = ++voice_starts;

	// A voice plays at most 65535 frames; Tyrian's longest is under that.
	STDL_SetVoice(voice, samples, MIN(sampleCount, 65535), 0, 0, SAMPLE_RATE, voice_volumes[vol]);
}
