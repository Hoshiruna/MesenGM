#include	<compiler.h>
#include	<scrnmng.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<vram/scrndraw.h>
#include	<vram/dispsync.h>
#include	"maketext.h"




void dispsync_initialize(void) {

	ZeroMemory(&pc98->sync->dsync, sizeof(pc98->sync->dsync));
	pc98->sync->dsync.textymax = 400;
	pc98->sync->dsync.grphymax = 400;

	pc98->sync->dsync.scrnxmax = 640;
	pc98->sync->dsync.scrnxextend = 0;
	pc98->sync->dsync.scrnymax = 400;

	pc98->sync->dsync.gdcwovrg = pc98->system->config.gdcwovrg; // 98標準グラフィックで画面幅80桁超えを認める

//	scrnmng_setwidth(0, 640);
//	scrnmng_setextend(0);
//	scrnmng_setheight(0, 400);
}

BOOL dispsync_renewalmode(void) {

	UINT	disp;

	if (!scrnmng_haveextend()) {
		return(FALSE);
	}
	disp = 0;
	if ((!(pc98->system->config.LCD_MODE & 1)) && ((pc98->io->gdc.display & 7) < 3)) {
		disp = 1;
	}
	if (pc98->sync->dsync.scrnxextend != disp) {
		pc98->sync->dsync.scrnxextend = disp;
		scrnmng_setextend(disp);
		return(TRUE);
	}
	return(FALSE);
}

BOOL dispsync_renewalhorizontal(void) {

	UINT	hbp;
	UINT	cr;
	UINT	scrnxpos;
	UINT	scrnxmax;

	hbp = pc98->io->gdc.m.para[GDC_SYNC + 4] & 0x1f;
	cr = pc98->io->gdc.m.para[GDC_SYNC + 1];

	scrnxpos = 0;
	if (hbp >= 7) {
		scrnxpos = hbp - 7;
	}
	scrnxmax = cr + 2;
	if (pc98->sync->dsync.gdcwovrg) {
		// 80桁以上を許可
		if ((scrnxpos + scrnxmax) > TEXTXMAX) {
			scrnxmax = MIN(scrnxmax, TEXTXMAX);
			scrnxpos = TEXTXMAX - scrnxmax;
		}
	}
	else {
		// 標準では80桁までしか認めない
		if ((scrnxpos + scrnxmax) > 80) {
			scrnxmax = MIN(scrnxmax, 80);
			scrnxpos = 80 - scrnxmax;
		}
	}
	scrnxpos <<= 3;
	scrnxmax <<= 3;
	if ((pc98->sync->dsync.scrnxpos != scrnxpos) || (pc98->sync->dsync.scrnxmax != scrnxmax)) {
		pc98->sync->dsync.scrnxpos = scrnxpos;
		pc98->sync->dsync.scrnxmax = scrnxmax;
		scrnmng_setwidth(scrnxpos, scrnxmax);
		return(TRUE);
	}
	else {
		return(FALSE);
	}
}

BOOL dispsync_renewalvertical(void) {

	UINT	text_vbp;
	UINT	grph_vbp;
	UINT	textymax;
	UINT	grphymax;
	UINT	scrnymax;

	text_vbp = pc98->io->gdc.m.para[GDC_SYNC + 7] >> 2;
	grph_vbp = pc98->io->gdc.s.para[GDC_SYNC + 7] >> 2;
	if (text_vbp >= grph_vbp) {
		text_vbp -= grph_vbp;
		grph_vbp = 0;
	}
	else {
		grph_vbp -= text_vbp;
		text_vbp = 0;
	}

	textymax = LOADINTELWORD(pc98->io->gdc.m.para + GDC_SYNC + 6);
	textymax = ((textymax - 1) & 0x3ff) + 1;
	textymax += text_vbp;

	grphymax = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SYNC + 6);
	grphymax = ((grphymax - 1) & 0x3ff) + 1;
	grphymax += grph_vbp;

#if defined(SUPPORT_CRT15KHZ)
	if (pc98->io->gdc.crt15khz & 2) {
		textymax *= 2;
		grphymax *= 2;
	}
#endif
	if (textymax > SURFACE_HEIGHT) {
		textymax = SURFACE_HEIGHT;
	}
	if (grphymax > SURFACE_HEIGHT) {
		grphymax = SURFACE_HEIGHT;
	}
	if ((pc98->sync->dsync.text_vbp == text_vbp) && (pc98->sync->dsync.grph_vbp == grph_vbp) &&
		(pc98->sync->dsync.textymax == textymax) && (pc98->sync->dsync.grphymax == grphymax)) {
		return(FALSE);
	}
	pc98->sync->dsync.text_vbp = text_vbp;
	pc98->sync->dsync.grph_vbp = grph_vbp;
	pc98->sync->dsync.textymax = textymax;
	pc98->sync->dsync.grphymax = grphymax;

	scrnymax = MAX(grphymax, textymax);
	scrnymax = (scrnymax + 7) & (~7);
	if (pc98->sync->dsync.scrnymax != scrnymax) {
		pc98->sync->dsync.scrnymax = scrnymax;
		scrnmng_setheight(0, scrnymax);
	}

	pc98->sync->dsync.textvad = text_vbp * SURFACE_WIDTH;
	pc98->sync->dsync.grphvad = grph_vbp * SURFACE_WIDTH;
	if (text_vbp) {
		ZeroMemory(pc98->display->text, text_vbp * SURFACE_WIDTH);
	}
	if (scrnymax - textymax) {
		ZeroMemory(pc98->display->text + textymax * SURFACE_WIDTH, (scrnymax - textymax) * SURFACE_WIDTH);
	}
	if (grph_vbp) {
		ZeroMemory(pc98->display->graphics[0], grph_vbp * SURFACE_WIDTH);
		ZeroMemory(pc98->display->graphics[1], grph_vbp * SURFACE_WIDTH);
	}
	if (scrnymax - grphymax) {
		ZeroMemory(pc98->display->graphics[0] + grphymax * SURFACE_WIDTH, (scrnymax - grphymax) * SURFACE_WIDTH);
		ZeroMemory(pc98->display->graphics[1] + grphymax * SURFACE_WIDTH, (scrnymax - grphymax) * SURFACE_WIDTH);
	}
	return(TRUE);
}

void dispsync_updateoverrange(void) {

	pc98->sync->dsync.gdcwovrg = pc98->system->config.gdcwovrg; // 98標準グラフィックで画面幅80桁超えを認める
	dispsync_renewalhorizontal();
}

