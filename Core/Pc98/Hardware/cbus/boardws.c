/**
 * @file boardws.c
 * @brief Q-Vision WaveStar sound board
 */

#include "compiler.h"
#include "cpucore.h"
#include "pccore.h"
#include <io/iocore.h>

#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif

#include "cbuscore.h"
#include "cbuspnp.h"
#include "boardws.h"
#include "pcm86io.h"
#include "cs4231io.h"
#include "mpu98ii.h"
#include "sound/fmboard.h"
#include "sound/sound.h"
#include "sound/pcm86.h"
#include "sound/cs4231.h"

#define WAVESTAR_MPU_PORT      0xe0d0
#define WAVESTAR_MPU_IRQ       10



static const UINT8 s_unlock_sequence[] = {0xa6, 0xd3, 0x69, 0xb4, 0x5a};

static void boardws_detach_runtime_io(void);
static void boardws_attach_runtime_io(void);

/* ISA/C-Bus PnP serial identifier: WBT0211, serial 00000001h, checksum EEh. */
static const UINT8 s_pnp_serial[9] = {
	0x5c, 0x54, 0x02, 0x11, 0x01, 0x00, 0x00, 0x00, 0xee
};

/* Resource stream.  Configurable fields are rebuilt from the WaveStar options. */
static const UINT8 initialResources[36] = {
	0x0a, 0x10, 0x00,
	0x15, 0x5c, 0x54, 0x02, 0x11, 0x00,
	0x4b, 0x60, 0xa4, 0x0e,
	0x4b, 0xd0, 0xe0, 0x04,
	0x4b, 0x88, 0x01, 0x08,
	0x4b, 0xd2, 0x04, 0x01,
	0x22, 0x00, 0x10,
	0x22, 0x00, 0x04,
	0x2a, 0x08, 0x00,
	0x79, 0x00
};

static void boardws_build_pnp_resources(void)
{
	UINT16 irqmask;
	UINT i;
	UINT8 sum;

	memcpy(pc98->wave->resources, initialResources, sizeof(initialResources));

	/* FM/86-compatible I/O range. */
	pc98->wave->resources[18] = (UINT8)(pc98->wave->wavestar.fm_port & 0xff);
	pc98->wave->resources[19] = (UINT8)(pc98->wave->wavestar.fm_port >> 8);

	/* Sound IRQ. */
	irqmask = (UINT16)(1U << pc98->wave->wavestar.irq);
	pc98->wave->resources[26] = (UINT8)(irqmask & 0xff);
	pc98->wave->resources[27] = (UINT8)(irqmask >> 8);

	/* MPU IRQ remains the board default; its MIDI engine/mapping is MPU-PC98II. */
	irqmask = (UINT16)(1U << pc98->wave->wavestar.mpu_irq);
	pc98->wave->resources[29] = (UINT8)(irqmask & 0xff);
	pc98->wave->resources[30] = (UINT8)(irqmask >> 8);

	/* WSS DMA channel. */
	pc98->wave->resources[32] = (UINT8)(1U << pc98->wave->wavestar.dma);

	/* End-tag checksum makes the complete resource stream sum to zero. */
	pc98->wave->resources[35] = 0;
	sum = 0;
	for (i = 0; i < sizeof(pc98->wave->resources); i++) {
		sum = (UINT8)(sum + pc98->wave->resources[i]);
	}
	pc98->wave->resources[35] = (UINT8)(0 - sum);
}

static void boardws_setfmvolume(UINT8 volume)
{
	UINT i;

	if (volume > 15) {
		volume = 15;
	}
	pc98->wave->wavestar.fm_volume = volume;

	opngen_setvol(pc98->system->config.vol_fm * volume / 15 * pc98->system->config.vol_master / 100);
	psggen_setvol(pc98->system->config.vol_ssg * volume / 15 * pc98->system->config.vol_master / 100);
	rhythm_setvol(pc98->system->config.vol_rhythm * volume / 15 * pc98->system->config.vol_master / 100);
	for (i = 0; i < _countof(pc98->sound->opna); i++) {
		rhythm_update(&pc98->sound->opna[i].rhythm);
	}
}

UINT8 boardws_getfmvolume(void)
{
	return pc98->wave->wavestar.fm_volume;
}

UINT8 boardws_getirq(void)
{
	return pc98->wave->wavestar.irq;
}

BOOL boardws_setirq(UINT8 irq)
{
	if ((irq != 12) && (irq != 13)) {
		return FALSE;
	}
	if (pc98->wave->wavestar.irq == irq) {
		return TRUE;
	}

	if (pc98->wave->wavestar_bound) {
		boardws_detach_runtime_io();
	}
	pc98->wave->wavestar.irq = irq;
	if (pc98->wave->wavestar.pnp_enabled) {
		pc98->wave->wavestar.pnp_config[0x70] = irq;
		boardws_build_pnp_resources();
	}
	opna_timer(&pc98->sound->opna[0], (irq == 13) ? 0x50 : 0xd0,
		NEVENT_FMTIMERA, NEVENT_FMTIMERB);
	pc98->wave->wavestar.saved_opna_irq = irq;
	pc98->wave->wavestar.saved_pcm_irq = pc98->wave->wavestar.pcm86_enabled ? irq : 0xff;
	pc98->sound->cs4231.dmairq = irq;
	if (pc98->wave->wavestar_bound) {
		boardws_attach_runtime_io();
	}
	return TRUE;
}

UINT8 boardws_getmpuirq(void)
{
	return pc98->wave->wavestar.mpu_irq;
}

BOOL boardws_setmpuirq(UINT8 irq)
{
	if ((irq != 3) && (irq != 5) && (irq != 6) &&
		(irq != 10) && (irq != 12)) {
		return FALSE;
	}
	if (pc98->wave->wavestar.mpu_irq == irq) {
		return TRUE;
	}

	if (pc98->wave->wavestar_bound) {
		boardws_detach_runtime_io();
	}
	pc98->wave->wavestar.mpu_irq = irq;
	if (pc98->wave->wavestar.pnp_enabled) {
		pc98->wave->wavestar.pnp_config[0x72] = irq;
		boardws_build_pnp_resources();
	}
	if (pc98->wave->wavestar_bound) {
		boardws_attach_runtime_io();
	}
	return TRUE;
}

/* ---- YMF288/OPNA-compatible FM block ---- */

static void IOOUTCALL boardws_opna_o188(UINT port, REG8 dat)
{
	pc98->sound->opna[0].s.addrl = dat;
	pc98->sound->opna[0].s.data = dat;
	(void)port;
}

static void IOOUTCALL boardws_opna_o18a(UINT port, REG8 dat)
{
	pc98->sound->opna[0].s.data = dat;
	opna_writeRegister(&pc98->sound->opna[0], pc98->sound->opna[0].s.addrl, dat);
	(void)port;
}

static void IOOUTCALL boardws_opna_o18c(UINT port, REG8 dat)
{
	if (pc98->sound->opna[0].s.extend) {
		pc98->sound->opna[0].s.addrh = dat;
		pc98->sound->opna[0].s.data = dat;
	}
	(void)port;
}

static void IOOUTCALL boardws_opna_o18e(UINT port, REG8 dat)
{
	if (pc98->sound->opna[0].s.extend) {
		pc98->sound->opna[0].s.data = dat;
		opna_writeExtendedRegister(&pc98->sound->opna[0], pc98->sound->opna[0].s.addrh, dat);
	}
	(void)port;
}

static REG8 IOINPCALL boardws_opna_i188(UINT port)
{
	(void)port;
	CPU_REMCLOCK -= (SINT32)(pc98->system->timing.realclock / 800000); // WORKAROUND: WaveStar�h���C�o��I/O�A�N�Z�X����������ƃG���[�ɂȂ�
	return pc98->sound->opna[0].s.status;
}

static REG8 IOINPCALL boardws_opna_i18a(UINT port)
{
	UINT addr = pc98->sound->opna[0].s.addrl;
	(void)port;

	if (addr == 0x0e) {
		return fmboard_getjoy(&pc98->sound->opna[0]);
	}
	if (addr < 0x10) {
		return opna_readRegister(&pc98->sound->opna[0], addr);
	}
	if (addr == 0xff) {
		return 1;
	}
	return pc98->sound->opna[0].s.data;
}

static REG8 IOINPCALL boardws_opna_i18c(UINT port)
{
	(void)port;
	return pc98->sound->opna[0].s.extend ? opna_readExtendedStatus(&pc98->sound->opna[0]) : 0xff;
}

static REG8 IOINPCALL boardws_opna_i18e(UINT port)
{
	UINT addr;
	(void)port;

	if (!pc98->sound->opna[0].s.extend) {
		return 0xff;
	}
	addr = pc98->sound->opna[0].s.addrh;
	if ((addr == 0x08) || (addr == 0x0f)) {
		return opna_readExtendedRegister(&pc98->sound->opna[0], addr);
	}
	return pc98->sound->opna[0].s.data;
}

static void boardws_extendchannel(REG8 enable)
{
	pc98->sound->opna[0].s.extend = enable;
	if (enable) {
		opngen_setcfg(&pc98->sound->opna[0].opngen, 6, OPN_STEREO | 0x07);
	}
	else {
		opngen_setcfg(&pc98->sound->opna[0].opngen, 3, OPN_MONORAL | 0x07);
		rhythm_setreg(&pc98->sound->opna[0].rhythm, 0x10, 0xff);
	}
}

static const IOOUT s_opna_out[4] = {
	boardws_opna_o188, boardws_opna_o18a, boardws_opna_o18c, boardws_opna_o18e
};
static const IOINP s_opna_in[4] = {
	boardws_opna_i188, boardws_opna_i18a, boardws_opna_i18c, boardws_opna_i18e
};

/* ---- A460h compatibility / codec switching ---- */

static void IOOUTCALL boardws_o464(UINT port, REG8 val);
static void IOOUTCALL boardws_o466(UINT port, REG8 val);
static REG8 IOINPCALL boardws_i464(UINT port);

static void IOOUTCALL boardws_dummy_out(UINT port, REG8 value)
{
	(void)port;
	(void)value;
}

static REG8 IOINPCALL boardws_dummy_in(UINT port)
{
	(void)port;
	return 0;
}

static void IOOUTCALL boardws_o462(UINT port, REG8 val)
{
	if ((pc98->wave->wavestar.unlock_index < sizeof(s_unlock_sequence)) &&
		(val == s_unlock_sequence[pc98->wave->wavestar.unlock_index])) {
		pc98->wave->wavestar.unlock_index++;
		if (pc98->wave->wavestar.unlock_index == sizeof(s_unlock_sequence)) {
			pc98->wave->wavestar.compat_status = 0x0b;
		}
	}
	else if (val == s_unlock_sequence[0]) {
		pc98->wave->wavestar.unlock_index = 1;
	}
	else {
		pc98->wave->wavestar.unlock_index = 0;
	}
	(void)port;
}

static REG8 IOINPCALL boardws_i462(UINT port)
{
	(void)port;
	return 0xff;
}

static BOOL boardws_device_active(void)
{
	if (!pc98->wave->wavestar.pnp_enabled) {
		return TRUE;
	}
	return (pc98->wave->wavestar.pnp_config[0x30] & 1) ? TRUE : FALSE;
}

static UINT boardws_codec_port(UINT port)
{
	return ((port - pc98->wave->wavestar.compat_port) >> 1) + pc98->sound->cs4231.port[0] + 1;
}

static void IOOUTCALL boardws_codec_out(UINT port, REG8 value)
{
	UINT codec_port = boardws_codec_port(port);

	/* WaveStar routes CS4231 AUX1-L to its FM/SSG/rhythm level control. */
	if (((codec_port - pc98->sound->cs4231.port[0]) == 0x05) &&
		((pc98->sound->cs4231.index & 0x1f) == 0x02)) {
		REG8 codec_value = value;
		if (codec_value >= 0x10) {
			codec_value = 15;
		}
		boardws_setfmvolume((UINT8)((~codec_value) & 15));
		oplgen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
		value = codec_value;
	}
	cs4231io0_w8(codec_port, value);
}

static REG8 IOINPCALL boardws_codec_in(UINT port)
{
	return cs4231io0_r8(boardws_codec_port(port));
}

static void boardws_detach_compat_ports(UINT16 base)
{
	UINT off;

	for (off = 0; off <= 0x0e; off += 2) {
		iocore_detachout(base + off);
		iocore_detachinp(base + off);
	}
}

static void boardws_update_ports(void)
{
	UINT16 base = pc98->wave->wavestar.compat_port;

	boardws_detach_compat_ports(base);
	if (!boardws_device_active()) {
		pc98->sound->pcm86.irq = 0xff;
		pc98->sound->opna[0].s.irq = 0xff;
		return;
	}

	iocore_attachout(base + 2, boardws_o462);
	iocore_attachout(base + 4, boardws_o464);
	iocore_attachinp(base + 2, boardws_i462);

	if (pc98->wave->wavestar.wss_mode) {
		iocore_attachout(base + 6, boardws_codec_out);
		iocore_attachout(base + 8, boardws_codec_out);
		iocore_attachout(base + 0x0a, boardws_codec_out);
		iocore_attachout(base + 0x0c, boardws_codec_out);
		iocore_attachinp(base + 4, boardws_codec_in);
		iocore_attachinp(base + 6, boardws_codec_in);
		iocore_attachinp(base + 8, boardws_codec_in);
		iocore_attachinp(base + 0x0a, boardws_codec_in);
		iocore_attachinp(base + 0x0c, boardws_codec_in);

		pc98->sound->pcm86.irq = 0xff;
		pc98->sound->opna[0].s.irq = 0xff;
	}
	else {
		iocore_attachout(base, pcm86_oa460);
		iocore_attachout(base + 6, boardws_o466);
		if (pc98->wave->wavestar.pcm86_enabled) {
			iocore_attachout(base + 8, pcm86_oa468);
			iocore_attachout(base + 0x0a, pcm86_oa46a);
			iocore_attachout(base + 0x0c, pcm86_oa46c);
		}
		else {
			iocore_attachout(base + 8, boardws_dummy_out);
			iocore_attachout(base + 0x0a, boardws_dummy_out);
			iocore_attachout(base + 0x0c, boardws_dummy_out);
		}
		iocore_attachinp(base, pcm86_ia460);
		iocore_attachinp(base + 4, boardws_i464);
		iocore_attachinp(base + 6, pcm86_ia466);
		if (pc98->wave->wavestar.pcm86_enabled) {
			iocore_attachinp(base + 8, pcm86_ia468);
			iocore_attachinp(base + 0x0a, pcm86_ia46a);
		}
		else {
			iocore_attachinp(base + 8, boardws_dummy_in);
			iocore_attachinp(base + 0x0a, boardws_dummy_in);
		}
		iocore_attachinp(base + 0x0c, boardws_dummy_in);
		iocore_attachinp(base + 0x0e, boardws_dummy_in);

		pc98->sound->pcm86.irq = pc98->wave->wavestar.pcm86_enabled ? pc98->wave->wavestar.saved_pcm_irq : 0xff;
		pc98->sound->opna[0].s.irq = pc98->wave->wavestar.saved_opna_irq;
	}
}

static void IOOUTCALL boardws_o464(UINT port, REG8 val)
{
	if (pc98->wave->wavestar.unlock_index == sizeof(s_unlock_sequence)) {
		if (val == 0x04) {
			pc98->wave->wavestar.wss_mode = 1;
			pc98->wave->wavestar.compat_status = 0x0c;
		}
		else {
			pc98->wave->wavestar.wss_mode = 0;
			pc98->wave->wavestar.compat_status = 0x08;
		}
		boardws_update_ports();
	}
	if (val == 0x09) {
		pc98->wave->wavestar.compat_status = 0xff;
	}
	(void)port;
}

static REG8 IOINPCALL boardws_i464(UINT port)
{
	REG8 ret;
	(void)port;

	if (pc98->wave->wavestar.unlock_index != sizeof(s_unlock_sequence)) {
		pc98->wave->wavestar.compat_status = 0xff;
	}
	ret = pc98->wave->wavestar.compat_status;
	pc98->wave->wavestar.compat_status = (pc98->wave->wavestar.compat_status == 0x00) ? 0xff : 0x00;
	return ret;
}

static void IOOUTCALL boardws_o466(UINT port, REG8 val)
{
	pcm86_oa466(port, val);
	if ((val & 0xe0) == 0x00) {
		boardws_setfmvolume((UINT8)((~val) & 15));
	}
}

/* ---- 04D2h board-specific register ---- */

static void IOOUTCALL boardws_o4d2(UINT port, REG8 dat)
{
	pc98->wave->wavestar.trap_4d2 = dat;
	if ((dat >= 0x20) && (dat < 0x7f)) {
		TRACEOUT(("WaveStar VXD DIAG: port=%04x marker='%c' (0x%02x)",
			port, dat, dat));
	}
}

static REG8 IOINPCALL boardws_i4d2(UINT port)
{
	(void)port;
	return pc98->wave->wavestar.trap_4d2;
}

/* ---- C-Bus Plug and Play board description ---- */


static void boardws_pnp_reset_config(void *userdata)
{
	WAVESTAR *ws;

	ws = (WAVESTAR *)userdata;
	ZeroMemory(ws->pnp_config, sizeof(ws->pnp_config));
	ws->pnp_config[0x07] = 0;
	ws->pnp_config[0x30] = 1;
	ws->pnp_config[0x60] = (UINT8)(pc98->wave->wavestar.compat_port >> 8); ws->pnp_config[0x61] = (UINT8)pc98->wave->wavestar.compat_port;
	ws->pnp_config[0x62] = (UINT8)(pc98->wave->wavestar.mpu_port >> 8); ws->pnp_config[0x63] = (UINT8)pc98->wave->wavestar.mpu_port;
	ws->pnp_config[0x64] = (UINT8)(pc98->wave->wavestar.fm_port >> 8); ws->pnp_config[0x65] = (UINT8)pc98->wave->wavestar.fm_port;
	ws->pnp_config[0x66] = (UINT8)(pc98->wave->wavestar.diag_port >> 8); ws->pnp_config[0x67] = (UINT8)pc98->wave->wavestar.diag_port;
	ws->pnp_config[0x70] = pc98->wave->wavestar.irq;
	ws->pnp_config[0x71] = 0;
	ws->pnp_config[0x72] = pc98->wave->wavestar.mpu_irq;
	ws->pnp_config[0x73] = 0;
	ws->pnp_config[0x74] = pc98->wave->wavestar.dma;
}

static UINT16 boardws_pnp_get_io(const WAVESTAR *ws, UINT8 reg)
{
	return (UINT16)(((UINT16)ws->pnp_config[reg] << 8) |
		ws->pnp_config[(UINT8)(reg + 1)]);
}

static void boardws_detach_runtime_io(void)
{
	cbuscore_detachsndex(pc98->wave->wavestar.fm_port);
	boardws_detach_compat_ports(pc98->wave->wavestar.compat_port);
	iocore_detachout(pc98->wave->wavestar.diag_port);
	iocore_detachinp(pc98->wave->wavestar.diag_port);
	iocore_detachout(pc98->wave->wavestar.mpu_port);
	iocore_detachinp(pc98->wave->wavestar.mpu_port);
	iocore_detachout(pc98->wave->wavestar.mpu_port + 2);
	iocore_detachinp(pc98->wave->wavestar.mpu_port + 2);
	dmac_detach(DMADEV_CS4231);
}

static void boardws_attach_runtime_io(void)
{
	if (!boardws_device_active()) {
		pc98->sound->pcm86.irq = 0xff;
		pc98->sound->opna[0].s.irq = 0xff;
		mpu98ii_setaux(0, 0);
		return;
	}

	cbuscore_attachsndex(pc98->wave->wavestar.fm_port, s_opna_out, s_opna_in);
	boardws_update_ports();
	iocore_attachout(pc98->wave->wavestar.diag_port, boardws_o4d2);
	iocore_attachinp(pc98->wave->wavestar.diag_port, boardws_i4d2);

	if (pc98->system->config.mpuenable) {
		mpu98ii_setaux(pc98->wave->wavestar.mpu_port, pc98->wave->wavestar.mpu_irq);
		iocore_attachout(pc98->wave->wavestar.mpu_port, mpu98ii_o0);
		iocore_attachinp(pc98->wave->wavestar.mpu_port, mpu98ii_i0);
		iocore_attachout(pc98->wave->wavestar.mpu_port + 2, mpu98ii_o2);
		iocore_attachinp(pc98->wave->wavestar.mpu_port + 2, mpu98ii_i2);
	}
	else {
		mpu98ii_setaux(0, 0);
	}

	if (pc98->sound->cs4231.dmach != 0xff) {
		dmac_attach(DMADEV_CS4231, pc98->sound->cs4231.dmach);
	}
}

static void boardws_apply_pnp_config(void)
{
	UINT16 io;
	UINT8 irq;
	UINT8 dma;

	if (!pc98->wave->wavestar.pnp_enabled) {
		return;
	}

	if (pc98->wave->wavestar_bound) {
		boardws_detach_runtime_io();
	}

	io = boardws_pnp_get_io(&pc98->wave->wavestar, 0x60);
	if (io != 0) {
		pc98->wave->wavestar.compat_port = io;
	}
	io = boardws_pnp_get_io(&pc98->wave->wavestar, 0x62);
	if (io != 0) {
		pc98->wave->wavestar.mpu_port = io;
	}
	io = boardws_pnp_get_io(&pc98->wave->wavestar, 0x64);
	if (io != 0) {
		pc98->wave->wavestar.fm_port = io;
	}
	io = boardws_pnp_get_io(&pc98->wave->wavestar, 0x66);
	if (io != 0) {
		pc98->wave->wavestar.diag_port = io;
	}

	irq = pc98->wave->wavestar.pnp_config[0x70];
	if ((irq == 12) || (irq == 13)) {
		pc98->wave->wavestar.irq = irq;
	}
	irq = pc98->wave->wavestar.pnp_config[0x72];
	if ((irq > 0) && (irq < 16)) {
		pc98->wave->wavestar.mpu_irq = irq;
	}
	dma = pc98->wave->wavestar.pnp_config[0x74];
	if ((dma == 0) || (dma == 3)) {
		pc98->wave->wavestar.dma = dma;
	}

	opna_timer(&pc98->sound->opna[0], (pc98->wave->wavestar.irq == 13) ? 0x50 : 0xd0,
		NEVENT_FMTIMERA, NEVENT_FMTIMERB);
	pc98->sound->opna[0].s.base = (pc98->wave->wavestar.fm_port == 0x0288) ? 0x100 : 0;
	pc98->wave->wavestar.saved_opna_irq = pc98->wave->wavestar.irq;
	pc98->wave->wavestar.saved_pcm_irq = pc98->wave->wavestar.pcm86_enabled ? pc98->wave->wavestar.irq : 0xff;
	pc98->sound->cs4231.dmairq = pc98->wave->wavestar.irq;
	pc98->sound->cs4231.dmach = pc98->wave->wavestar.dma;
	pc98->sound->cs4231.port[1] = pc98->wave->wavestar.compat_port;
	pc98->sound->cs4231.port[4] = pc98->wave->wavestar.fm_port;
	pc98->sound->cs4231.port[10] = pc98->wave->wavestar.mpu_port;
	pc98->sound->cs4231.port[15] = pc98->wave->wavestar.compat_port;
	boardws_build_pnp_resources();

	if (pc98->wave->wavestar_bound) {
		boardws_attach_runtime_io();
	}
}

static REG8 boardws_pnp_read_config(void *userdata, UINT8 ldn, UINT8 reg)
{
	WAVESTAR *ws;

	ws = (WAVESTAR *)userdata;
	if (ldn != 0) {
		return 0xff;
	}
	return ws->pnp_config[reg];
}

static void boardws_pnp_write_config(void *userdata, UINT8 ldn, UINT8 reg, REG8 value)
{
	WAVESTAR *ws;

	ws = (WAVESTAR *)userdata;
	if (ldn != 0) {
		return;
	}
	ws->pnp_config[reg] = value;
	if ((reg == 0x30) || ((reg >= 0x60) && (reg <= 0x75))) {
		TRACEOUT(("WaveStar PnP: LDN0 reg[%02x]=%02x", reg, value));
		boardws_apply_pnp_config();
	}
}

static int boardws_register_card(void)
{
	const CBUSPNPCARD descriptor = {
		"WaveStar",
		s_pnp_serial,
		pc98->wave->resources,
		sizeof(pc98->wave->resources),
		1,
		boardws_pnp_reset_config,
		boardws_pnp_read_config,
		boardws_pnp_write_config,
		&pc98->wave->wavestar
	};
	pc98->wave->card = descriptor;
	return cbuspnp_register_card(&pc98->wave->card);
}

void boardws_reset(const NP2CFG *pConfig)
{
	ZeroMemory(&pc98->wave->wavestar, sizeof(pc98->wave->wavestar));
	pc98->wave->wavestar.fm_volume = 15;
	pc98->wave->wavestar.compat_status = 0xff;
	pc98->wave->wavestar.trap_4d2 = 0xff;

	pc98->wave->wavestar.compat_port = 0xa460;
	pc98->wave->wavestar.mpu_port = WAVESTAR_MPU_PORT;
	pc98->wave->wavestar.fm_port = (pConfig->sndwsio == 0x0288) ? 0x0288 : 0x0188;
	pc98->wave->wavestar.diag_port = 0x04d2;
	pc98->wave->wavestar.irq = (pConfig->sndwsirq == 13) ? 13 : 12;
	pc98->wave->wavestar.mpu_irq = WAVESTAR_MPU_IRQ;
	pc98->wave->wavestar.dma = (pConfig->sndwsdma == 0) ? 0 : 3;
	pc98->wave->wavestar.pnp_enabled = pConfig->sndwspnp ? 1 : 0;
	pc98->wave->wavestar.pcm86_enabled = pConfig->sndwspcm ? 1 : 0;

	opna_reset(&pc98->sound->opna[0], OPNA_MODE_2608 | OPNA_HAS_FM | OPNA_HAS_TIMER | OPNA_S98);
	opna_timer(&pc98->sound->opna[0], (pc98->wave->wavestar.irq == 13) ? 0x50 : 0xd0, NEVENT_FMTIMERA, NEVENT_FMTIMERB);
	opngen_setcfg(&pc98->sound->opna[0].opngen, 3, OPN_STEREO | 0x38);
	pc98->sound->opna[0].s.base = (pc98->wave->wavestar.fm_port == 0x0288) ? 0x100 : 0;
	fmboard_extreg(boardws_extendchannel);

	pc98->sound->pcm86.soundflags = 0x41;
	pc98->sound->pcm86.irq = pc98->wave->wavestar.pcm86_enabled ? pc98->wave->wavestar.irq : 0xff;
	fmboard_extenable(1);
	pc98->wave->wavestar.saved_pcm_irq = pc98->sound->pcm86.irq;
	pc98->wave->wavestar.saved_opna_irq = pc98->sound->opna[0].s.irq;

	cs4231io_reset_ex(pc98->wave->wavestar.irq, pc98->wave->wavestar.dma, pc98->wave->wavestar.compat_port, pc98->wave->wavestar.mpu_port, 0x80);
	pc98->sound->cs4231.dmairq = pc98->wave->wavestar.irq;
	pc98->sound->cs4231.port[4] = pc98->wave->wavestar.fm_port;
	if (pConfig->mpuenable) {
		mpu98ii_setaux(pc98->wave->wavestar.mpu_port, pc98->wave->wavestar.mpu_irq);
	}
	else {
		mpu98ii_setaux(0, 0);
	}

	pc98->wave->pnp_slot = -1;
	if (pc98->wave->wavestar.pnp_enabled) {
		boardws_pnp_reset_config(&pc98->wave->wavestar);
		boardws_build_pnp_resources();
		pc98->wave->pnp_slot = boardws_register_card();
	}
	boardws_setfmvolume(15);
	oplgen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
}

void boardws_bind(void)
{
	if (pc98->wave->wavestar.pnp_enabled) {
		boardws_apply_pnp_config();
	}
	else {
		if ((pc98->wave->wavestar.saved_opna_irq == 12) || (pc98->wave->wavestar.saved_opna_irq == 13)) {
			pc98->wave->wavestar.irq = pc98->wave->wavestar.saved_opna_irq;
		}
		if ((pc98->midi->mpu98.irqnum > 0) && (pc98->midi->mpu98.irqnum < 16)) {
			pc98->wave->wavestar.mpu_irq = pc98->midi->mpu98.irqnum;
		}
		if ((pc98->sound->cs4231.dmach == 0) || (pc98->sound->cs4231.dmach == 3)) {
			pc98->wave->wavestar.dma = pc98->sound->cs4231.dmach;
		}
	}

	opna_bind(&pc98->sound->opna[0]);
	sound_streamregist(&pc98->sound->pcm86, (SOUNDCB)pcm86gen_getpcm);
	sound_streamregist(&pc98->sound->cs4231, (SOUNDCB)cs4231_getpcm);

	pc98->wave->wavestar_bound = 1;
	boardws_attach_runtime_io();
	boardws_setfmvolume(pc98->wave->wavestar.fm_volume);
}

void boardws_unbind(void)
{
	if (pc98->wave->wavestar_bound) {
		boardws_detach_runtime_io();
		pc98->wave->wavestar_bound = 0;
	}
	mpu98ii_setaux(0, 0);
	if (pc98->wave->pnp_slot >= 0) {
		cbuspnp_unregister_card(pc98->wave->pnp_slot);
		pc98->wave->pnp_slot = -1;
	}
}
