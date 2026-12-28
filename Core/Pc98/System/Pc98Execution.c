// Frame timing derived from NP2kai pccore.c (yui). See ../Licenses.
#include "compiler.h"
#include "Pc98Hardware.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <cbus/mpu98ii.h>
#include <cbus/smpu98.h>
#include <timemng.h>
#include <calendar.h>
#include <fdd/diskdrv.h>
#include <keystat.h>
#include <sound/sound.h>
#include <vram/palettes.h>
#include <vram/vram.h>

void Pc98BeginFrame(void)
{
	pc98->system->status.drawframe = 1;
	mouseif_sync();
	pal_eventclear();
	pc98->io->gdc.vsync = 0;
	pc98->system->status.screendispflag = 1;
	MEMWAIT_TRAM = pc98->system->config.wait[0];
	MEMWAIT_VRAM = pc98->system->config.wait[2];
	MEMWAIT_GRCG = pc98->system->config.wait[4];
	nevent_set(NEVENT_FLAMES, pc98->io->gdc.dispclock, screenvsync, NEVENT_RELATIVE);
	if(pc98->system->config.keyrepeat_enable) {
		keyrepeat_proc();
	}
}

int Pc98EndFrame(struct Pc98Frame* frame)
{
	artic_callback();
	mpu98ii_callback();
	smpu98_callback();
	diskdrv_callback();
	calendar_inc();
	sound_sync();
	fdc_intdelay();

	frame->clocks = pc98->io->gdc.dispclock + pc98->io->gdc.vsyncclock;
	frame->clockRate = pc98->system->timing.realclock;
	frame->lines = pc98->io->gdc.rasterclock ? frame->clocks / pc98->io->gdc.rasterclock : 0;
	return pc98->system->status.hardwarereset;
}
