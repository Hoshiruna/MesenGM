/**
 * @file	boardmo.c
 * @brief	Implementation of SNE Multimedia Orchestra
 */

#include	<compiler.h>
#include	<pccore.h>
#include	"boardmo.h"
#include	<io/iocore.h>
#include	<cbus/cbuscore.h>
#include	<sound/fmboard.h>
#include	<sound/sound.h>
#include	<sound/soundrom.h>
#include	<sound/ymzadpcm.h>
#include	<sound/s98.h>

/**
 * SNE Multimedia Orchestra
 * YM2203C(OPN) + YMF262-M(OPL3) + YMZ263B(MMA)
 *
 * np2sより移植 修正BSDライセンス
 * YMZ263B(MMA)のI/Oポートは恐らく次の通り。
 * ・D0D0h YMZ263Bステータス
 * ・D4D0h YMZ263Bレジスタアドレス
 * ・D0D2h YMZ263Bレジスタデータ
 * とりあえず使われていそうなADPCMのみ暫定実装。OPAN ADPCMに宿借り状態のため、正式な実装時にはYMZ263B(MMA)を分離独立すべき。
 */

#define G_OPL3_INDEX	2	/* fmboard.c: 0=118, 1=SB16, 2=Sound Orchestra */
#define BOARDMO_OPL3_CLOCK	14400000




static void boardmo_setopnpan(void)
{
	psggen_setpan(&pc98->sound->opna[0].psg, 0, 2);
	psggen_setpan(&pc98->sound->opna[0].psg, 1, 2);
	psggen_setpan(&pc98->sound->opna[0].psg, 2, 2);

	pc98->sound->opna[0].s.reg[0xb4] = 1 << 6;
	pc98->sound->opna[0].s.reg[0xb5] = 1 << 6;
	pc98->sound->opna[0].s.reg[0xb6] = 1 << 6;
	opngen_setreg(&pc98->sound->opna[0].opngen, 0, 0xb4, 1 << 6);
	opngen_setreg(&pc98->sound->opna[0].opngen, 0, 0xb5, 1 << 6);
	opngen_setreg(&pc98->sound->opna[0].opngen, 0, 0xb6, 1 << 6);
}

/* ---- OPN */

static void IOOUTCALL opn_o188(UINT port, REG8 dat)
{
	pc98->sound->opna[0].s.addrl = dat;
	pc98->sound->opna[0].s.data = dat;
	(void)port;
}

static void IOOUTCALL opn_o18a(UINT port, REG8 dat)
{
	UINT nAddress;

	nAddress = pc98->sound->opna[0].s.addrl;

	if ((nAddress & 0xb4) == 0xb4)
	{
		return;
	}

	pc98->sound->opna[0].s.data = dat;
	opna_writeRegister(&pc98->sound->opna[0], nAddress, dat);

	(void)port;
}

static REG8 IOINPCALL opn_i188(UINT port)
{
	(void)port;
	return pc98->sound->opna[0].s.status;
}

static REG8 IOINPCALL opn_i18a(UINT port)
{
	UINT nAddress;

	nAddress = pc98->sound->opna[0].s.addrl;
	if (nAddress == 0x0e)
	{
		return fmboard_getjoy(&pc98->sound->opna[0]);
	}
	else if (nAddress < 0x10)
	{
		return opna_readRegister(&pc98->sound->opna[0], nAddress);
	}

	(void)port;
	return pc98->sound->opna[0].s.data;
}

/* ---- OPL3 */

static void IOOUTCALL opl_o288(UINT port, REG8 dat)
{
	pc98->sound->opl3[G_OPL3_INDEX].s.addrl = dat;
	(void)port;
}

static void IOOUTCALL opl_o28a(UINT port, REG8 dat)
{
	S98_put(NORMAL2608_2, pc98->sound->opl3[G_OPL3_INDEX].s.addrl, dat);
	opl3_writeRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrl, dat);
	(void)port;
}

static void IOOUTCALL opl_o28c(UINT port, REG8 dat)
{
	pc98->sound->opl3[G_OPL3_INDEX].s.addrh = dat;
	(void)port;
}

static void IOOUTCALL opl_o28e(UINT port, REG8 dat)
{
	S98_put(EXTEND2608_2, pc98->sound->opl3[G_OPL3_INDEX].s.addrh, dat);
	opl3_writeExtendedRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrh, dat);
	(void)port;
}

static REG8 IOINPCALL opl_i288(UINT port)
{
	(void)port;
	return opl3_readStatus(&pc98->sound->opl3[G_OPL3_INDEX]);
}

static REG8 IOINPCALL opl_i28a(UINT port)
{
	(void)port;
	return opl3_readRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrl);
}

static REG8 IOINPCALL opl_i28c(UINT port)
{
	(void)port;
	return opl3_readStatus(&pc98->sound->opl3[G_OPL3_INDEX]);
}

static REG8 IOINPCALL opl_i28e(UINT port)
{
	(void)port;
	return opl3_readExtendedRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrh);
}


/* ---- */

static const IOOUT opn_o[4] =
{
	opn_o188,	opn_o18a,	opl_o288,	opl_o28a
};

static const IOINP opn_i[4] =
{
	opn_i188,	opn_i18a,	opl_i288,	opl_i28a
};

static const IOOUT opl_o[4] =
{
	opl_o288,	opl_o28a,	opl_o28c,	opl_o28e
};

static const IOINP opl_i[4] =
{
	opl_i288,	opl_i28a,	opl_i28c,	opl_i28e
};

static UINT mmo_rate_table[4] = {
	22050,	/* FS=0 */
	11025,	/* FS=1 */
	7350,	/* FS=2 */
	5513	/* FS=3 */
};

void mmo_timer(NEVENTITEM item)
{
	UINT rate = mmo_rate_table[(pc98->sound->orchestra.reg[0x09] >> 3) & 3];
	UINT samples = (((pc98->sound->orchestra.reg[0x0c] >> 2) & 7) + 1) << 4;
	if (samples == 0) samples = 64;

	pic_setirq(3); // 暫定で割り込みは3固定とする
	if (pc98->sound->orchestra.playing) {
		nevent_set(NEVENT_FMTIMER2A, (SINT32)((UINT64)pc98->system->timing.realclock * samples / rate), mmo_timer, NEVENT_RELATIVE); // 未使用のNEVENT_FMTIMER2Aを借りる
	}
}

static void IOOUTCALL mmo_od0d0(UINT port, REG8 dat)
{
	(void)port;
}
static REG8 IOINPCALL mmo_id0d0(UINT port)
{
	pc98->sound->orchestra.irqflag = 0;
	pic_resetirq(3);
	return(1);
}
static void IOOUTCALL mmo_od4d0(UINT port, REG8 dat)
{
	pc98->sound->orchestra.current_reg = dat;
}
static void IOOUTCALL mmo_od0d2(UINT port, REG8 dat)
{
	// YMZ263B レジスタ操作
	pc98->sound->orchestra.reg[pc98->sound->orchestra.current_reg & 0xf] = dat;
	switch (pc98->sound->orchestra.current_reg) {
	case 0x09:
		if ((dat & 0x83) == 0x03) {
			// 暫定 YMZの値をOPNA delta_n換算
			UINT rate;
			UINT32 base;
			UINT32 delta_n;
			UINT samples = (((pc98->sound->orchestra.reg[0x0c] >> 2) & 7) + 1) << 4;
			if (samples == 0) samples = 64;
			rate = mmo_rate_table[(dat >> 3) & 3];
			base = (OPNA_CLOCK / 72);
			if (base == 0) {
				delta_n = 0x0100;
			}
			else {
				delta_n = (UINT32)(((UINT64)rate * 0x10000 + (base / 2)) / base);
				if (delta_n < 0x0100) {
					delta_n = 0x0100;
				}
				else if (delta_n > 0xffff) {
					delta_n = 0xffff;
				}
			}

			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0, 0x81);
			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0x0b, 0xff);
			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0x01, 0xc0);
			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0x09, (REG8)(delta_n & 0xff));
			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0x0a, (REG8)(delta_n >> 8));
			ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0, 0x80);
			pc98->sound->orchestra.playing = 1;
			pc98->sound->orchestra.stoppending = 0;
			pic_resetirq(3);
			pc98->sound->orchestra.irqflag = 0;
			nevent_set(NEVENT_FMTIMER2A, (SINT32)((UINT64)pc98->system->timing.realclock * samples / rate), mmo_timer, NEVENT_ABSOLUTE); // 未使用のNEVENT_FMTIMER2Aを借りる
		}
		break;

	case 0x0A:
		if (dat == 0x00) {
			pc98->sound->orchestra.playing = 0;
		}
		break;

	case 0x0B:
		// ADPCMデータ本体
		ymzadpcm_setreg(&(pc98->sound->opna[0].adpcm), 0x08, dat);
		break;

	case 0x0C:
		//ymzadpcm_setreg(&(g_opna[0].adpcm), 0, 0x81);
		break;
	}
}

/**
 * Reset
 * @param[in] pConfig A pointer to a configure structure
 */
void boardmo_reset(const NP2CFG *pConfig)
{
	opna_reset(&pc98->sound->opna[0], OPNA_MODE_2203 | OPNA_HAS_TIMER | OPNA_S98);
	opna_timer(&pc98->sound->opna[0], (pConfig->snd26opt & 0xc0) | 0x10, NEVENT_FMTIMERA, NEVENT_FMTIMERB);
	opngen_setcfg(&pc98->sound->opna[0].opngen, 3, OPN_STEREO | 0x007);
	soundrom_loadex(pConfig->snd26opt & 7, OEMTEXT("MO"));
	pc98->sound->opna[0].s.base = (pConfig->snd26opt & 0x10) ? 0x000 : 0x100;
	boardmo_setopnpan();

	opl3_reset(&pc98->sound->opl3[G_OPL3_INDEX], OPL3_MODE_262);
	ymzadpcm_reset(&pc98->sound->opna[0].adpcm);

	memset(&pc98->sound->orchestra, 0, sizeof(MMOSTAT));
}

/**
 * Bind
 */
void boardmo_bind(void)
{
	boardmo_setopnpan();
	opna_bind(&pc98->sound->opna[0]);
	boardmo_setopnpan();

	opl3_bind(&pc98->sound->opl3[G_OPL3_INDEX]);

	cbuscore_attachsndex(0x188 - pc98->sound->opna[0].s.base, opn_o, opn_i);
	cbuscore_attachsndex(0x288, opl_o, opl_i);

	iocore_attachinp(0xd0d0, mmo_id0d0);
	iocore_attachout(0xd0d0, mmo_od0d0);
	iocore_attachout(0xd4d0, mmo_od4d0);
	iocore_attachout(0xd0d2, mmo_od0d2);

	sound_streamregist(&pc98->sound->opna[0].adpcm, (SOUNDCB)ymzadpcm_getpcm);
}

/**
 * Unbind
 */
void boardmo_unbind(void)
{
	cbuscore_detachsndex(0x188 - pc98->sound->opna[0].s.base);
	cbuscore_detachsndex(0x288);
}

/**
 * Finalize
 */
void boardmo_finalize(void)
{
}
