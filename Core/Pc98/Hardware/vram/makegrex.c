#include	<compiler.h>

#if defined(SUPPORT_PC9821)

#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<vram/vram.h>
#include	<vram/scrndraw.h>
#include	<vram/dispsync.h>
#include	<vram/makegrex.h>
#include	"maketext.h"


typedef struct {
	UINT32	*vm;
	UINT	liney;
	UINT	pitch;
} _MKGREX, *MKGREX;


static BOOL grphput_indirty0(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW14(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			if (pc98->video->vramupdate[vc] & 1) {
				pc98->display->renewal_line[mg.liney] |= 1;
				p[0] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 0);
				p[1] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 4);
			}
			vc = LOW15(vc + 1);
			p += 2;
		} while(p < pterm);
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW15(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_all0(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW14(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			p[0] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 0);
			p[1] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 4);
			vc = LOW15(vc + 1);
			p += 2;
		} while(p < pterm);
		pc98->display->renewal_line[mg.liney] |= 1;
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW15(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_indirty1(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW14(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			if (pc98->video->vramupdate[vc] & 2) {
				pc98->display->renewal_line[mg.liney] |= 2;
				p[0] = *(UINT32 *)(pc98->video->vramex + 0x40000 + (vc * 8) + 0);
				p[1] = *(UINT32 *)(pc98->video->vramex + 0x40000 + (vc * 8) + 4);
			}
			vc = LOW15(vc + 1);
			p += 2;
		} while(p < pterm);
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW15(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_all1(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW14(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			p[0] = *(UINT32 *)(pc98->video->vramex + 0x40000 + (vc * 8) + 0);
			p[1] = *(UINT32 *)(pc98->video->vramex + 0x40000 + (vc * 8) + 4);
			vc = LOW15(vc + 1);
			p += 2;
		} while(p < pterm);
		pc98->display->renewal_line[mg.liney] |= 2;
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW15(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}


// ---- all

static BOOL grphput_indirty(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW16(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW15(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			if (pc98->video->vramupdate[LOW15(vc)] & 3) {
				pc98->display->renewal_line[mg.liney] |= 3;
				p[0] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 0);
				p[1] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 4);
			}
			vc = LOW16(vc + 1);
			p += 2;
		} while(p < pterm);
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW16(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_all(MKGREX mkgrex, int gpos) {

	_MKGREX	mg;
	UINT	vad;
	UINT	remain;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrex;
	vad = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW16(vad << 1);
	remain = LOADINTELWORD(pc98->io->gdc.s.para + GDC_SCROLL + gpos + 2);
	remain = LOW15(remain) >> 4;
	while(1) {
		vc = vad;
		p = mg.vm;
		pterm = p + (TEXTXMAX * 2);
		do {
			p[0] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 0);
			p[1] = *(UINT32 *)(pc98->video->vramex + (vc * 8) + 4);
			vc = LOW16(vc + 1);
			p += 2;
		} while(p < pterm);
		pc98->display->renewal_line[mg.liney] |= 3;
		mg.liney++;
		if (mg.liney >= pc98->sync->dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		vad = LOW16(vad + mg.pitch);
	}
	mkgrex->vm = mg.vm;
	mkgrex->liney = mg.liney;
	return(FALSE);
}


// ----

void VRAMCALL makegrphex(int page, int alldraw) {

	_MKGREX	mg;
	int		i;
	BOOL	(*grphput)(MKGREX mkgrex, int gpos);
	UINT32	mask;

	mg.pitch = pc98->io->gdc.s.para[GDC_PITCH];
	if (!(pc98->io->gdc.clock & 0x80)) {
		mg.pitch <<= 1;
	}
	mg.pitch &= 0xfe;
	mg.liney = pc98->sync->dsync.grph_vbp;

	if (pc98->io->gdc.analog & 4) {
		mg.vm = (UINT32 *)(pc98->display->graphics[0] + pc98->sync->dsync.grphvad);
		grphput = (alldraw)?grphput_all:grphput_indirty;
		mask = ~0x03030303;
	}
	else if (!page) {
		mg.vm = (UINT32 *)(pc98->display->graphics[0] + pc98->sync->dsync.grphvad);
		grphput = (alldraw)?grphput_all0:grphput_indirty0;
		mask = ~0x01010101;
	}
	else {
		mg.vm = (UINT32 *)(pc98->display->graphics[1] + pc98->sync->dsync.grphvad);
		grphput = (alldraw)?grphput_all1:grphput_indirty1;
		mask = ~0x02020202;
	}
	while(1) {
		if ((*grphput)(&mg, 0)) {
			break;
		}
		if ((*grphput)(&mg, 4)) {
			break;
		}
	}
	for (i=0; i<0x8000; i+=4) {
		*(UINT32 *)(pc98->video->vramupdate + i) &= mask;
	}
}
#endif

