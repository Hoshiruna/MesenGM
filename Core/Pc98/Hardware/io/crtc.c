#include	<compiler.h>
#include	"cpumem.h"
#include	<pccore.h>
#include	<io/iocore.h>
#include	<vram/vram.h>


// ---- I/O

static void IOOUTCALL crtc_o70(UINT port, REG8 dat) {

	port = (port & 0x0e) >> 1;
	dat &= 0x1f;
	if (pc98->io->crtc.b[port] != dat) {
		pc98->io->crtc.b[port] = (UINT8)dat;
		pc98->io->gdcs.textdisp |= GDCSCRN_ALLDRAW;
	}
}

static void IOOUTCALL crtc_o7c(UINT port, REG8 dat) {

	if (pc98->io->grcg.chip) {
		pc98->io->grcg.modereg = (UINT8)dat;
		pc98->io->grcg.counter = 0;
		pc98->video->vramop.operate &= ~(3 << VOPBIT_GRCG);
		pc98->video->vramop.operate |= ((dat & 0xc0) >> (6 - VOPBIT_GRCG));
		if (pc98->io->grcg.chip >= 2) {
			pc98->io->grcg.gdcwithgrcg = (dat >> 4) & 0x0c;
		}
		MEMM_VRAM(pc98->video->vramop.operate);
	}
	(void)port;
}

static void IOOUTCALL crtc_o7e(UINT port, REG8 dat) {

	int		cnt;

	cnt = pc98->io->grcg.counter;
	pc98->io->grcg.tile[cnt].b[0] = (UINT8)dat;
	pc98->io->grcg.tile[cnt].b[1] = (UINT8)dat;
	pc98->io->grcg.counter = (cnt + 1) & 3;
	(void)port;
}

static REG8 IOINPCALL crtc_i7c(UINT port) {

	(void)port;
	return(pc98->io->grcg.modereg);
}


// ---- I/F

static const IOOUT crtco70[8] = {
				crtc_o70,	crtc_o70,	crtc_o70,	crtc_o70,
				crtc_o70,	crtc_o70,	crtc_o7c,	crtc_o7e};

static const IOINP crtci70[8] = {
				NULL,		NULL,		NULL,		NULL,
				NULL,		NULL,		crtc_i7c,	NULL};


void crtc_biosreset(void) {

	if (!(pc98->system->timing.dipsw[0] & 0x01)) {
		pc98->io->crtc.reg.pl = 0;
		pc98->io->crtc.reg.bl = 0x0f;
		pc98->io->crtc.reg.cl = 0x10;
		pc98->io->crtc.reg.ssl = 0;
	}
	else {
		pc98->io->crtc.reg.pl = 0;
		pc98->io->crtc.reg.bl = 0x07;
		pc98->io->crtc.reg.cl = 0x08;
		pc98->io->crtc.reg.ssl = 0;
	}
	pc98->io->gdcs.textdisp |= GDCSCRN_ALLDRAW;

	pc98->io->grcg.modereg = 0;
	pc98->io->grcg.counter = 0;
	pc98->video->vramop.operate &= ~(3 << VOPBIT_GRCG);
	pc98->io->grcg.gdcwithgrcg = 0;
	ZeroMemory(pc98->io->grcg.tile, sizeof(pc98->io->grcg.tile));
	MEMM_VRAM(pc98->video->vramop.operate);
}

void crtc_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pc98->io->grcg, sizeof(pc98->io->grcg));
	ZeroMemory(&pc98->io->crtc, sizeof(pc98->io->crtc));
#if defined(SUPPORT_PC9821)
	pc98->io->grcg.chip = 3;							// PC-9821は EGC必須
#else
	pc98->io->grcg.chip = pConfig->grcg & 3;			// GRCG動作のコピー
#endif
	crtc_biosreset();
}

void crtc_bind(void) {

	iocore_attachsysoutex(0x0070, 0x0cf1, crtco70, 8);
	iocore_attachsysinpex(0x0070, 0x0cf1, crtci70, 8);
}

