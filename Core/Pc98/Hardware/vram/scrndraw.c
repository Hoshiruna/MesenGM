#include	<compiler.h>
#include	<scrnmng.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<vram/scrndraw.h>
#include	"sdraw.h"
#include	<vram/dispsync.h>
#include	<vram/palettes.h>



static void updateallline(UINT32 update) {

	UINT	i;

	for (i=0; i<SURFACE_HEIGHT; i+=4) {
		*(UINT32 *)(pc98->display->renewal_line + i) |= update;
	}
}

void scrndraw_updateallline(void) {
	pc98->display->redrawpending = 1;
}

// ----

void scrndraw_initialize(void) {

	ZeroMemory(pc98->display->text, sizeof(pc98->display->text));
	ZeroMemory(pc98->display->graphics, sizeof(pc98->display->graphics));
	updateallline(0x80808080);
	scrnmng_allflash();
}

void scrndraw_changepalette(void) {

#if defined(SUPPORT_8BPP)
	if (scrnmng_getbpp() == 8) {
		scrnmng_palchanged();
		return;
	}
#endif
	updateallline(0x80808080);
}

static UINT8 rasterdraw(SDRAWFN sdrawfn, SDRAW sdraw, int maxy) {

	RGB32		pal[16];
	SINT32		clk;
	PAL1EVENT	*event;
	PAL1EVENT	*eventterm;
	int			nextupdate;
	int			y;

	//TRACEOUT(("rasterdraw: maxy = %d", maxy));
	CopyMemory(pal, pc98->palette->palevent.pal, sizeof(pal));
	clk = maxy;
	clk += 2;
	clk += pc98->system->config.realpal;
	clk -= 32;
	clk += (pc98->io->gdc.m.para[GDC_SYNC + 5] >> 2) & 0x3f;
	clk *= pc98->io->gdc.rasterclock;
	event = pc98->palette->palevent.event;
	eventterm = event + pc98->palette->palevent.events;
	nextupdate = 0;
	for (y=2; y<maxy; y+=2) {
		if (event >= eventterm) {
			break;
		}
		// お弁当はあった？
		if (clk < event->clock) {
			if (!(pc98->system->config.LCD_MODE & 1)) {
				pal_makeanalog(pal, 0xffff);
			}
			else {
				pal_makeanalog_lcd(pal, 0xffff);
			}
			if (pc98->system->config.skipline) {
				pc98->palette->rgb32[0].d = pc98->palette->rgb32[NP2PAL_SKIP].d;
#if defined(SUPPORT_16BPP)
				pc98->palette->rgb16[0] = pc98->palette->rgb16[NP2PAL_SKIP];
#endif
			}
			(*sdrawfn)(sdraw, y);
			nextupdate = y;
			// お弁当を食べる
			while(clk < event->clock) {
				((UINT8 *)pal)[event->color] = event->value;
				event++;
				if (event >= eventterm) {
					break;
				}
			}
		}
		clk -= 2 * pc98->io->gdc.rasterclock;
	}
	if (nextupdate < maxy) {
		if (!(pc98->system->config.LCD_MODE & 1)) {
			pal_makeanalog(pal, 0xffff);
		}
		else {
			pal_makeanalog_lcd(pal, 0xffff);
		}
		if (pc98->system->config.skipline) {
			pc98->palette->rgb32[0].d = pc98->palette->rgb32[NP2PAL_SKIP].d;
#if defined(SUPPORT_16BPP)
			pc98->palette->rgb16[0] = pc98->palette->rgb16[NP2PAL_SKIP];
#endif
		}
		(*sdrawfn)(sdraw, maxy);
	}
	if (pc98->palette->palevent.vsyncpal) {
		return(2);
	}
	else if (nextupdate) {
		for (y=0; y<nextupdate; y+=2) {
			*(UINT16 *)(pc98->display->renewal_line + y) |= 0x8080;
		}
		return(1);
	}
	else {
		return(0);
	}
}


UINT8 scrndraw_draw(UINT8 redraw) {

	UINT8		ret;
const SCRNSURF	*surf;
const SDRAWFN	*sdrawfn;
	_SDRAW		sdraw;
	UINT8		bit;
	int			i;
	int			height;
	
	if (redraw || pc98->display->redrawpending) {
		updateallline(0x80808080);
		pc98->display->redrawpending = 0;
	}

	ret = 0;
	surf = scrnmng_surflock();
	if (surf == NULL) {
		goto sddr_exit1;
	}
#if defined(SUPPORT_PC9821)
	if (pc98->io->gdc.analog & 2) {
		sdrawfn = sdraw_getproctblex(surf);
	}
	else
#endif
	sdrawfn = sdraw_getproctbl(surf);
	if (sdrawfn == NULL) {
		goto sddr_exit2;
	}
	
	bit = 0x00;
	if (pc98->io->gdc.mode1 & 0x80) {						// ver0.28
		if (pc98->io->gdcs.grphdisp & GDCSCRN_ENABLE) {
#if defined(SUPPORT_PC9821)
			if ((pc98->io->gdc.analog & 6) == 6) {
				bit |= 0x01;
			}
			else
#endif
			bit |= (1 << pc98->io->gdcs.disp);
		}
		if (pc98->io->gdcs.textdisp & GDCSCRN_ENABLE) {
			bit |= 4;
		}
		else if (pc98->io->gdc.mode1 & 2) {
			//bit = 0; // nothing to do
		}
	}
	bit |= 0x80;
	for (i=0; i<SURFACE_HEIGHT; i++) {
		sdraw.dirty[i] = pc98->display->renewal_line[i] & bit;
		if (sdraw.dirty[i]) {
			pc98->display->renewal_line[i] &= ~bit;
		}
	}
	height = surf->height;
	do {
#if defined(SUPPORT_PC9821)
		if (pc98->io->gdc.analog & 2) {
			break;
		}
#endif
#if defined(SUPPORT_CRT15KHZ)
		if (pc98->io->gdc.crt15khz & 2) {
			sdrawfn += 12;
			height >>= 1;
			break;
		}
#endif
		if (pc98->io->gdc.mode1 & 0x10) {
			sdrawfn += 4;
			if (pc98->system->config.skipline) {
				sdrawfn += 4;
			}
		}
	} while(0);
	switch(bit & 7) {
		case 1:								// grph1
			sdrawfn += 2;
			sdraw.src = pc98->display->graphics[0];
			break;

		case 2:								// grph2
			sdrawfn += 2;
			sdraw.src = pc98->display->graphics[1];
			break;

		case 4:								// text
			sdrawfn += 1;
			sdraw.src = pc98->display->text;
			break;

		case 5:								// text + grph1
			sdrawfn += 3;
			sdraw.src = pc98->display->graphics[0];
			sdraw.src2 = pc98->display->text;
			break;

		case 6:								// text + grph2
			sdrawfn += 3;
			sdraw.src = pc98->display->graphics[1];
			sdraw.src2 = pc98->display->text;
			break;
	}
	sdraw.dst = surf->ptr;
	sdraw.width = surf->width;
	sdraw.xbytes = surf->xalign * surf->width;
	sdraw.y = 0;
	sdraw.xalign = surf->xalign;
	sdraw.yalign = surf->yalign;
	if (((pc98->io->gdc.analog & 3) != 1) || (pc98->palette->palevent.events >= PALEVENTMAX)) {
		(*(*sdrawfn))(&sdraw, height);
	}
	else {
		ret = rasterdraw(*sdrawfn, &sdraw, height);
	}

sddr_exit2:
	scrnmng_surfunlock(surf);

sddr_exit1:
	return(ret);
}

void scrndraw_redraw(void) {

	scrnmng_allflash();
	pal_change(1);
	dispsync_renewalmode();
	scrndraw_updateallline();
	pc98->system->status.screenupdate = 1;
	//scrndraw_draw(1);
}

