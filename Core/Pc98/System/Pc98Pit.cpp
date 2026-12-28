// PC-98 programmable interval timer, derived from NP2kai io/pit.c. See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <sound/sound.h>
#include <sound/beep.h>
#include <cbus/board14.h>
#include <commng.h>

namespace
{
	class Pc98Pit final
	{
		_PITCH& _channel;
		static UINT32 Period(UINT count, UINT threshold)
		{
			return (count > threshold ? count : 65536u) * pc98->system->timing.multiple;
		}

	public:
		explicit Pc98Pit(_PITCH& ch) : _channel(ch) {}
		static void SetTimer(UINT count, NEVENTPOSITION position)
		{
			nevent_set(NEVENT_ITIMER, Period(count, 8), systimer, position);
		}
		static void SetBeep(UINT count, NEVENTPOSITION position)
		{
			UINT32 clocks = Period(count, 2);
			// Group idle speaker pulses, keeping the current phase readable.
			if(position == NEVENT_RELATIVE) {
				while(clocks && clocks < 0x100000) {
					clocks *= 2;
				}
			}
			nevent_set(NEVENT_BEEP, clocks, beeponeshot, position);
		}
		static void SetSerial(UINT count, NEVENTPOSITION position)
		{
			nevent_set(NEVENT_RS232C, Period(count, 1) * pc98->io->rs232c.mul, rs232ctimer, position);
		}

		UINT Count() const
		{
			SINT32 remaining;
			switch(_channel.ch) {
				case 0: remaining = nevent_getremain(NEVENT_ITIMER); break;
				case 1:
					if((_channel.ctrl & 6) == 4) {
						return _channel.value;
					}
					if((_channel.ctrl & 6) == 6) {
						return _channel.value & ~1u;
					}
					remaining = nevent_getremain(NEVENT_BEEP);
					if(remaining < 0) {
						return 0;
					}
					remaining /= pc98->system->timing.multiple;
					return _channel.value > 2 ? remaining % _channel.value : LOW16(remaining);
				case 2: remaining = nevent_getremain(NEVENT_RS232C); break;
				case 3: return board14_pitcount();
				default: return 0;
			}
			return remaining > 0 ? remaining / pc98->system->timing.multiple : 0;
		}

		void Latch(REG8 control)
		{
			if(!(control & PIT_LATCH_S)) {
				_channel.flag |= PIT_FLAG_S;
				_channel.stat = _channel.ctrl;
			}
			if(!(control & PIT_LATCH_C)) {
				_channel.flag = (_channel.flag | PIT_FLAG_C) & ~PIT_FLAG_L;
				_channel.latch = Count();
			}
		}
	};
}

void systimer(NEVENTITEM item)
{
	if(!(item->flag & NEVENT_SETEVENT)) {
		return;
	}
	auto& timer = pc98->io->pit.ch[0];
	if(timer.flag & PIT_FLAG_I) {
		timer.flag &= ~PIT_FLAG_I;
		pic_setirq(0);
	}
	const bool periodic = (timer.ctrl & 0x0c) == 4;
	if(periodic) {
		timer.flag |= PIT_FLAG_I;
	}
	Pc98Pit::SetTimer(periodic ? timer.value : 0, NEVENT_RELATIVE);
}

void beeponeshot(NEVENTITEM item)
{
	if(!(item->flag & NEVENT_SETEVENT)) {
		return;
	}
	auto& timer = pc98->io->pit.ch[1];
	if(!(timer.ctrl & 0x0c)) {
		beep_lheventset(0);
	}
	if((timer.ctrl & 6) == 2) {
		Pc98Pit::SetBeep(timer.value, NEVENT_RELATIVE);
	}
}

void rs232ctimer(NEVENTITEM item)
{
	if(!(item->flag & NEVENT_SETEVENT)) {
		return;
	}
	auto& timer = pc98->io->pit.ch[2];
	if(timer.flag & PIT_FLAG_I) {
		rs232c_callback();
	}
	const UINT mode = pc98->io->rs232cfifo.vfast;
	if(mode & 0x80) {
		static constexpr UINT rates[16] = { 9600, 115200, 57600, 38400, 28800, 9600, 19200, 9600, 14400, 9600, 9600, 9600, 9600, 9600, 9600, 9600 };
		nevent_set(NEVENT_RS232C, pc98->system->timing.realclock * 8 / rates[mode & 15], rs232ctimer, NEVENT_RELATIVE);
	} else {
		Pc98Pit::SetSerial((timer.ctrl & 0x0c) == 4 ? timer.value : 0, NEVENT_RELATIVE);
	}
}

UINT pit_getcount(PITCH pitch)
{
	return Pc98Pit(*pitch).Count();
}
void pit_setflag(PITCH pitch, REG8 value)
{
	if(value & PIT_CTRL_RL) {
		pitch->ctrl = (value & 0x3f) | PIT_STAT_CMD;
		pitch->flag &= ~(PIT_FLAG_R | PIT_FLAG_W | PIT_FLAG_L | PIT_FLAG_S | PIT_FLAG_C);
	} else {
		Pc98Pit(*pitch).Latch(PIT_LATCH_S);
	}
}

void pit_setrs232cspeed(UINT16 value)
{
	if(pc98->serialPort) {
		if(!(pc98->io->rs232cfifo.vfast & 0x80)) // V FASTモードでは通信速度変更しない
		{
			if(value > 0) {
				if((pc98->system->timing.dipsw[0] & 0x30) == 0x30) { // とりあえず調歩同期だけ
					int newvalue;
					int mul[] = { 1, 1, 16, 64 };
					if(pc98->system->timing.cpumode & CPUMODE_8MHZ) {
						newvalue = 9600 * 208 / mul[pc98->io->rs232c.rawmode & 0x3] / value;
					} else {
						newvalue = 9600 * 256 / mul[pc98->io->rs232c.rawmode & 0x3] / value;
					}
					if(newvalue <= 38400) { // XXX: 大きすぎるのは無視
						pc98->serialPort->msg(pc98->serialPort, COMMSG_CHANGESPEED, (INTPTR)&newvalue);
					}
				}
			}
		}
		pc98->serialPort->msg(pc98->serialPort, COMMSG_CHANGEMODE, (INTPTR)&pc98->io->rs232c.rawmode);
	}
}

BOOL pit_setcount(PITCH pitch, REG8 value)
{
	UINT8 flag;

	switch(pitch->ctrl & PIT_CTRL_RL) {
		case PIT_RL_L: // access low
			pitch->value = value;
			break;

		case PIT_RL_H: // access high
			pitch->value = value << 8;
			break;

		case PIT_RL_ALL: // access word
			flag = pitch->flag;
			pitch->flag = flag ^ PIT_FLAG_W;
			if(!(flag & PIT_FLAG_W)) {
				pitch->value &= 0xff00;
				pitch->value += value;
				return (TRUE);
			}
			pitch->value &= 0x00ff;
			pitch->value += value << 8;
			break;
	}
	pitch->ctrl &= ~PIT_STAT_CMD;
	if(((pitch->ctrl & 0x06) == 0x02) && (pitch->flag & PIT_FLAG_I)) {
		return (TRUE);
	}
	return (FALSE);
}

REG8 pit_getstat(PITCH pitch)
{
	UINT8 flag;
	UINT8 rl;
	UINT16 w;
	REG8 ret;

	flag = pitch->flag;
	if(flag & PIT_FLAG_S) {
		flag &= ~PIT_FLAG_S;
		ret = pitch->stat;
	} else {
		rl = pitch->ctrl & PIT_CTRL_RL;
		if(flag & (PIT_FLAG_C | PIT_FLAG_L)) {
			flag &= ~PIT_FLAG_C;
			if(rl == PIT_RL_ALL) {
				flag ^= PIT_FLAG_L;
			}
			w = pitch->latch;
		} else {
			w = pit_getcount(pitch);
		}
		switch(rl) {
			case PIT_RL_L: // access low
				ret = (UINT8)w;
				break;

			case PIT_RL_H:
				ret = (UINT8)(w >> 8);
				break;

			case PIT_RL_ALL:
			default:
				if(!(flag & PIT_FLAG_R)) {
					ret = (UINT8)w;
				} else {
					ret = (UINT8)(w >> 8);
				}
				flag ^= PIT_FLAG_R;
				break;
		}
	}
	pitch->flag = flag;
	return (ret);
}

// system timer
static void IOOUTCALL pit_o71(UINT port, REG8 dat)
{
	PITCH pitch;

	pitch = pc98->io->pit.ch + 0;
	if(pit_setcount(pitch, dat)) {
		return;
	}
	pc98->io->pic.pi[0].irr &= (~1);
	pitch->flag |= PIT_FLAG_I;
	Pc98Pit::SetTimer(pitch->value, NEVENT_ABSOLUTE);
	(void)port;
}

// beep
static void IOOUTCALL pit_o73(UINT port, REG8 dat)
{
	PITCH pitch;

	if(pc98->beep->generator.mode == 0) {
		switch(pc98->io->beepMode) {
			case 0:
				pc98->beep->beep_data[pc98->beep->generator.beep_data_load_loc] = dat;
				break;
			case 1:
				pc98->beep->beep_data[pc98->beep->generator.beep_data_load_loc] = dat << 8;
				break;
			case 2:
				if(pc98->io->beepPhase == 0) {
					pc98->beep->beep_data[pc98->beep->generator.beep_data_load_loc] = dat;
				} else {
					pc98->beep->beep_data[pc98->beep->generator.beep_data_load_loc] += dat << 8;
				}
				break;
		}
		pc98->beep->beep_time[pc98->beep->generator.beep_data_load_loc] = CPU_CLOCK;
		if(!(pc98->io->beepMode == 2 && pc98->io->beepPhase == 0)) {
			pc98->beep->generator.beep_data_load_loc++;
			if(pc98->beep->generator.beep_data_load_loc >= BEEPDATACOUNT) {
				pc98->beep->generator.beep_data_load_loc = 0;
			}
			pc98->beep->generator.beep_laskclk = CPU_CLOCK;
		}
		pc98->io->beepPhase ^= 1;
	}

	pitch = pc98->io->pit.ch + 1;
	if(pit_setcount(pitch, dat)) {
		return;
	}
	Pc98Pit::SetBeep(pitch->value, NEVENT_ABSOLUTE);
	beep_lheventset(1); // ver0.79
	if(pitch->ctrl & 0x0c) {
		beep_hzset(pitch->value);
	}
}

// rs-232c
static void IOOUTCALL pit_o75(UINT port, REG8 dat)
{
	PITCH pitch;
	UINT16 oldvalue;

	pitch = pc98->io->pit.ch + 2;
	oldvalue = pitch->value;
	if(pit_setcount(pitch, dat)) {
		if(pitch->value != oldvalue) {
			pit_setrs232cspeed(pitch->value);
		}
		return;
	}
	if(pitch->value != oldvalue) {
		pit_setrs232cspeed(pitch->value);
	}
	pitch->flag |= PIT_FLAG_I;
	rs232c_open();
	Pc98Pit::SetSerial(pitch->value, NEVENT_ABSOLUTE);
	(void)port;
}

// ctrl
static void IOOUTCALL pit_o77(UINT port, REG8 dat)
{
	UINT chnum;
	PITCH pitch;

	if((dat & 0xC0) == 0x40) {
		if(CPU_CLOCK - pc98->beep->generator.beep_laskclk >= 20000000) {
			pc98->beep->generator.beep_data_load_loc = 0;
			pc98->beep->generator.beep_data_curr_loc = 0;
		}
		pc98->io->beepMode = ((dat >> 4) & 3) - 1;
		pc98->io->beepPhase = 0;
	}

	chnum = (dat >> 6) & 3;
	if(chnum != 3) {
		pitch = pc98->io->pit.ch + chnum;
		pit_setflag(pitch, dat);
		if(chnum == 0) { // 書込みで itimerのirrがリセットされる…
			pc98->io->pic.pi[0].irr &= (~1);
			if(dat & 0x30) { // 一応ラッチ時は割り込みをセットしない
				pitch->flag |= PIT_FLAG_I;
			}
		}
		if(chnum == 1) {
			beep_modeset();
		}
	} else {
		TRACEOUT(("multiple latch commands - %x", dat));
		for(chnum = 0; chnum < 3; chnum++) {
			if(dat & (2 << chnum)) {
				Pc98Pit(pc98->io->pit.ch[chnum]).Latch(dat);
			}
		}
	}
	(void)port;
}

static REG8 IOINPCALL pit_i71(UINT port)
{
	return (pit_getstat(pc98->io->pit.ch + ((port >> 1) & 3)));
}

static const IOOUT pito71[4] = {
	pit_o71,
	pit_o73,
	pit_o75,
	pit_o77
};

static const IOINP piti71[4] = {
	pit_i71,
	pit_i71,
	pit_i71,
	NULL
};

void itimer_reset(const NP2CFG* pConfig)
{
	UINT16 beepcnt;

	ZeroMemory(&pc98->io->pit, sizeof(pc98->io->pit));
	beepcnt = (pc98->system->timing.cpumode & CPUMODE_8MHZ) ? 998 : 1229;
	pc98->io->beepMode = pc98->io->beepPhase = 0;
	pc98->io->pit.ch[0].ch = 0;
	pc98->io->pit.ch[0].flag = PIT_FLAG_I;
	pc98->io->pit.ch[0].ctrl = 0x56 & 0x3f;
	pc98->io->pit.ch[1].ch = 1;
	pc98->io->pit.ch[1].value = beepcnt;
	pc98->io->pit.ch[2].ctrl = 0xb6 & 0x3f;
	pc98->io->pit.ch[2].ch = 2;
	pc98->io->pit.ch[3].ctrl = 0x36;
	pc98->io->pit.ch[3].ch = 3;
	pc98->io->pit.ch[4].ctrl = 0x36;
	pc98->io->pit.ch[4].ch = 4;
	Pc98Pit::SetTimer(0, NEVENT_ABSOLUTE);
	beep_lheventset(1); // ver0.79
	beep_hzset(beepcnt);

	(void)pConfig;
}

void itimer_bind(void)
{
	iocore_attachsysoutex(0x0071, 0x0cf1, pito71, 4);
	iocore_attachsysinpex(0x0071, 0x0cf1, piti71, 4);
	iocore_attachout(0x3fd9, pit_o71);
	iocore_attachout(0x3fdb, pit_o73);
	iocore_attachout(0x3fdd, pit_o75);
	iocore_attachout(0x3fdf, pit_o77);
	iocore_attachinp(0x3fd9, pit_i71);
	iocore_attachinp(0x3fdb, pit_i71);
	iocore_attachinp(0x3fdd, pit_i71);
}

