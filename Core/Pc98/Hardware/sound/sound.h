/**
 * @file	sound.h
 * @brief	Interface of the sound
 */

#pragma once

#ifndef SOUNDCALL
#define	SOUNDCALL
#endif

#if !defined(DISABLE_SOUND)

typedef void (SOUNDCALL * SOUNDCB)(void *hdl, SINT32 *pcm, UINT count);

typedef struct {
	UINT	rate;
	UINT32	hzbase;
	UINT32	clockbase;
	UINT32	minclock;
	UINT32	lastclock;
} SOUNDCFG;

#ifdef __cplusplus
extern "C" {
#endif

#define	STREAM_CBMAX	16

typedef struct {
	void	*hdl;
	SOUNDCB	cbfn;
} CBTBL;

struct Pc98Mixer {
	SOUNDCFG soundcfg;
	UINT count;
	UINT sources;
	CBTBL callbacks[STREAM_CBMAX];
	SINT32 samples[Pc98AudioFrames * 2];
};

BRESULT sound_create(UINT rate, UINT ms);
void sound_destroy(void);

void sound_reset(void);
void sound_changeclock(void);
void sound_streamregist(void *hdl, SOUNDCB cbfn);

void sound_sync(void);

#ifdef __cplusplus
}
#endif
#endif
