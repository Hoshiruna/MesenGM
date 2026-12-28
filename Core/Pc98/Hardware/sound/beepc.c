#include	<compiler.h>
#include	<dosio.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<sound/sound.h>
#include	<sound/fmboard.h>
#include	<sound/beep.h>


	BEEPCFG		beepcfg;

// #define	BEEPLOG

#if defined(BEEPLOG)
static struct {
	FILEH	fh;
	UINT	events;
	UINT32	event[0x10000];
} bplog;

static void beeplogflash(void) {

	if ((bplog.fh != FILEH_INVALID) && (bplog.events)) {
		file_write(bplog.fh, bplog.event, bplog.events * sizeof(UINT32));
		bplog.events = 0;
	}
}
#endif


void beep_initialize(UINT rate) {

	beepcfg.rate = rate;
	beepcfg.vol = 2;
#if defined(BEEPLOG)
	bplog.fh = file_create("beeplog");
	bplog.events = 0;
#endif
}

void beep_deinitialize(void) {

#if defined(BEEPLOG)
	beeplogflash();
	if (bplog.fh != FILEH_INVALID) {
		file_close(bplog.fh);
		bplog.fh = FILEH_INVALID;
	}
#endif
}

void beep_setvol(UINT vol) {

	beepcfg.vol = vol & 3;
}

void beep_changeclock(void) {

	UINT32	hz;
	UINT	rate;

	hz = pc98->system->timing.realclock / 25;
	rate = beepcfg.rate / 25;
	beepcfg.samplebase = (1 << 16) * rate / hz;
}

void beep_reset(void) {

	beep_changeclock();
	ZeroMemory(&pc98->beep->generator, sizeof(pc98->beep->generator));
	pc98->beep->generator.mode = 1;
}

void beep_hzset(UINT16 cnt) {

	double	hz;

	sound_sync();
	pc98->beep->generator.hz = 0;
	if ((cnt & 0xff80) && (beepcfg.rate)) {
		hz = 65536.0 / 4.0 * pc98->system->timing.baseclock / beepcfg.rate / cnt;
		if (hz < 0x8000) {
			pc98->beep->generator.hz = (UINT16)hz;
			return;
		}
	}
}

void beep_modeset(void) {

	UINT8	newmode;

	newmode = (pc98->io->pit.ch[1].ctrl >> 2) & 3;
	if (pc98->beep->generator.mode != newmode) {
		sound_sync();
		pc98->beep->generator.mode = newmode;
		beep_eventinit();
	}
}

static void beep_eventset(void) {

	BPEVENT	*evt;
	int		enable;
	SINT32	clk;

	enable = pc98->beep->generator.low & pc98->beep->generator.buz;
	if (pc98->beep->generator.enable != enable) {
#if defined(BEEPLOG)
		UINT32	tmp;
		tmp = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
		if (enable) {
			tmp |= 0x80000000;
		}
		else {
			tmp &= ~0x80000000;
		}
		bplog.event[bplog.events++] = tmp;
		if (bplog.events >= NELEMENTS(bplog.event)) {
			beeplogflash();
		}
#endif
		if (pc98->beep->generator.events >= (BEEPEVENT_MAX / 2)) {
			sound_sync();
		}
		pc98->beep->generator.enable = enable;
		if (pc98->beep->generator.events < BEEPEVENT_MAX) {
			clk = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
			evt = pc98->beep->generator.event + pc98->beep->generator.events;
			pc98->beep->generator.events++;
			evt->clock = (clk - pc98->beep->generator.clock) * beepcfg.samplebase;
			evt->enable = enable;
			pc98->beep->generator.clock = clk;
		}
	}
}

void beep_eventinit(void) {

	pc98->beep->generator.low = 0;
	pc98->beep->generator.enable = 0;
	pc98->beep->generator.lastenable = 0;
	pc98->beep->generator.clock = pc98->mixer->soundcfg.lastclock;
	pc98->beep->generator.events = 0;
}

void beep_eventreset(void) {

	pc98->beep->generator.lastenable = pc98->beep->generator.enable;
	pc98->beep->generator.clock = pc98->mixer->soundcfg.lastclock;
	pc98->beep->generator.events = 0;
}

void beep_lheventset(int low) {

	if (pc98->beep->generator.low != low) {
		pc98->beep->generator.low = low;
		beep_eventset();
	}
}

void beep_oneventset(void) {

	int		buz;

	buz = (pc98->io->sysport.c & 8)?0:1;
	if (pc98->beep->generator.buz != buz) {
		pc98->beep->generator.buz = buz;
		beep_eventset();
	}
}

