/**
 * @file	fmboard.h
 * @brief	Interface of The board manager
 */

#pragma once

#if !defined(DISABLE_SOUND)

#include <sound/cs4231.h>
#include <cbus/boardmo.h>
#include "opl3.h"
#include "opna.h"
#include "opntimer.h"
#include <sound/pcm86.h>
#include "ct1741.h"

#define OPNA_MAX	3
#define OPL3_MAX	8

#ifdef __cplusplus
extern "C"
{
#endif

struct Pc98SoundBoard {
	MMOSTAT orchestra;
	REG8 rapids;
	struct {
		int opna_idx;
	} spb;
	struct {
		int opna_idx;
		int a460_soundid;
		char srnf;
		REG8 ymf701;
		UINT64 gameport_tsc;
		REG8 gameport_joyflag_base;
		REG8 gameport_joyflag;
		UINT32 gameport_clkmax;
		UINT32 gameport_threshold_x;
		UINT32 gameport_threshold_y;
		REG8 opl_data;
		REG8 sound118;
		REG8 control118;
	} board118;
	struct {
		UINT64 datawriteirqwait;
		SINT32 bufunferflag;
		SINT32 vbufunferflag;
	} pcm;
	struct {
		int cs4231_bufdelaycounter;
		SINT32 cs4231_DACvolume_L;
		SINT32 cs4231_DACvolume_R;
		UINT16 cs4231_DACvolumereg_L;
		UINT16 cs4231_DACvolumereg_R;
	} codec;
	SOUNDID boardId;
	OPL3 opl3[OPL3_MAX];
	OPNA opna[OPNA_MAX];
	_PCM86 pcm86;
	_CS4231 cs4231;
};

REG8 fmboard_getjoy(POPNA opna);

void fmboard_updatevolume(void);

void fmboard_extreg(void (*ext)(REG8 enable));
void fmboard_extenable(REG8 enable);

void fmboard_construct(void);
void fmboard_destruct(void);
void fmboard_reset(const NP2CFG *pConfig, SOUNDID nSoundID);
void fmboard_bind(void);
void fmboard_unbind(void);

#ifdef __cplusplus
}
#endif

#else

#define	fmboard_reset(c, t)
#define	fmboard_bind()

#endif
