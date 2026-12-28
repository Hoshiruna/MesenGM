#include <compiler.h>

#include <Pc98Communication.h>
#include "commng.h"
#include <generic/cmjasts.h>


// ---- non connect

static UINT
ncread(COMMNG self, UINT8 *data)
{

	(void)self;
	(void)data;

	return 0;
}

static UINT
ncwrite(COMMNG self, UINT8 data)
{

	(void)self;
	(void)data;

	return 0;
}

static UINT
ncwriteretry(COMMNG self)
{

	(void)self;

	return 1;
}

static void
ncbeginblocktranster(COMMNG self)
{

	(void)self;

	return;
}

static void
ncendblocktranster(COMMNG self)
{

	(void)self;

	return;
}

static UINT
nclastwritesuccess(COMMNG self)
{

	(void)self;

	return 1;
}

static UINT8
ncgetstat(COMMNG self)
{

	(void)self;

	return 0xf0;
}

static INTPTR
ncmsg(COMMNG self, UINT msg, INTPTR param)
{

	(void)self;
	(void)msg;
	(void)param;

	return 0;
}

static void
ncrelease(COMMNG self)
{

	/* Nothing to do */

	(void)self;
}

static _COMMNG com_nc = {
	COMCONNECT_OFF, ncread, ncwrite, ncwriteretry, ncbeginblocktranster, ncendblocktranster, nclastwritesuccess, ncgetstat, ncmsg, ncrelease
};


// ----

void
commng_initialize(void)
{

	cmmidi_initailize();
}

COMMNG
commng_create(UINT device, BOOL onReset)
{
	COMMNG ret;
	COMCFG *cfg;

	ret = NULL;

	switch (device) {
	case COMCREATE_SERIAL:
		cfg = &pc98->communication->com[0];
		break;

	case COMCREATE_PC9861K1:
		cfg = &pc98->communication->com[1];
		break;

	case COMCREATE_PC9861K2:
		cfg = &pc98->communication->com[2];
		break;

	case COMCREATE_MPU98II:
		cfg = &pc98->communication->mpu;
		break;

#if defined(SUPPORT_SMPU98)
	case COMCREATE_SMPU98_A:
		cfg = &pc98->communication->smpuA;
		break;

	case COMCREATE_SMPU98_B:
		cfg = &pc98->communication->smpuB;
		break;
#endif

	case COMCREATE_PRINTER:
		cfg = NULL;
		if (pc98->communication->jastsnd) {
			ret = cmjasts_create();
		}
		break;

	default:
		cfg = NULL;
		break;
	}
	if (cfg) {
		if ((cfg->port >= COMPORT_COM1)
		 && (cfg->port <= COMPORT_COM4)) {
			if(onReset) return NULL;
		} else if (cfg->port == COMPORT_MIDI) {
			if(onReset) return NULL;
#if !defined(EMSCRIPTEN)
			ret = cmmidi_create(device, cfg->mout, cfg->min, cfg->mdl);
#endif
			if (ret) {
				(*ret->msg)(ret, COMMSG_MIMPIDEFFILE, (INTPTR)cfg->def);
				(*ret->msg)(ret, COMMSG_MIMPIDEFEN, (INTPTR)cfg->def_en);
			}
		}
	}
	if (ret)
		return ret;
	return (COMMNG)&com_nc;
}

void
commng_destroy(COMMNG hdl)
{

	if (hdl) {
		if(hdl->release) {
			hdl->release(hdl);
		}
	}
}
