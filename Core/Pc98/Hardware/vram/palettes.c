#include	<compiler.h>
#include	<scrnmng.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<vram/scrndraw.h>
#include	<vram/palettes.h>

#if defined(SUPPORT_16BPP)
#endif

static const UINT8 lcdpal_a[27] = {	0, 1, 2, 3, 5, 2, 4, 4, 6,
									7, 9, 2,11,13, 2, 4, 4, 6,
									8, 8,10, 8, 8,10,12,12,14};
static const UINT8 deftbl[4] = {0x04, 0x15, 0x26, 0x37};

void pal_makegrad(RGB32 *pal, int pals, UINT32 bg, UINT32 fg) {

	int		i;

	if (pals >= 2) {
		pals--;
		for (i=0; i<=pals; i++) {
			pal[i].p.b = (UINT8)
				((((fg >> 0) & 0x0000ff) * i + 
				((bg >> 0) & 0x0000ff) * (pals-i)) / pals);
			pal[i].p.g = (UINT8)
				((((fg >> 8) & 0x0000ff) * i + 
				((bg >> 8) & 0x0000ff) * (pals-i)) / pals);
			pal[i].p.r = (UINT8)
				((((fg >> 16) & 0x0000ff) * i + 
				((bg >> 16) & 0x0000ff) * (pals-i)) / pals);
			pal[i].p.e = 0;
		}
	}
}

// ----

void pal_initlcdtable(void) {

	UINT	i;
	int		j;

	for (i=0; i<0x1000; i++) {
		j = 0;
		if ((i & 0x00f) >= 0x004) {					// b
			j++;
			if ((i & 0x00f) >= 0x00b) {
				j++;
			}
		}
		if ((i & 0x0f0) >= 0x040) {					// r
			j += 3;
			if ((i & 0x0f0) >= 0x0b0) {
				j += 3;
			}
		}
		if ((i & 0xf00) >= 0x400) {					// g
			j += 9;
			if ((i & 0xf00) >= 0xb00) {
				j += 9;
			}
		}
		pc98->palette->lcdtbl[i] = lcdpal_a[j];
	}
}

void pal_makelcdpal(void) {

	if (!(pc98->system->config.LCD_MODE & 2)) {
		pal_makegrad(pc98->palette->lcdpal, 15, pc98->system->config.BG_COLOR, pc98->system->config.FG_COLOR);
	}
	else {
		pal_makegrad(pc98->palette->lcdpal, 15, pc98->system->config.FG_COLOR, pc98->system->config.BG_COLOR);
	}
}

void pal_makeskiptable(void) {

	int		i;
	RGB32	pal;
	UINT8	ana;

	for (i=0; i<8; i++) {
		pal.p.b = (UINT8)(i & 1);
		pal.p.r = (UINT8)((i >> 1) & 1);
		pal.p.g = (UINT8)((i >> 2) & 1);
		pal.p.e = 0;
		pc98->palette->degpal1[i].d = pal.d * 255;
		pc98->palette->degpal2[i].d = pal.d * pc98->system->config.skiplight;
	}
	for (i=0; i<16; i++) {
		ana = (UINT8)(i * 0x11);
		pc98->palette->anapal1[i] = ana;
		pc98->palette->anapal2[i] = (UINT8)((pc98->system->config.skiplight * pc98->palette->anapal1[i]) / 255);
	}
}

// ---------------------------------------------------------------------------

void pal_makeanalog(RGB32 *pal, UINT16 bit) {

	UINT	i;

	for (i=0; i<NP2PALS_GRPH; i++, pal++) {
		if (bit & (1 << i)) {
			pc98->palette->rgb32[i+NP2PAL_GRPH].p.b = pc98->palette->anapal1[pal->p.b & 15];
			pc98->palette->rgb32[i+NP2PAL_GRPH].p.g = pc98->palette->anapal1[pal->p.g & 15];
			pc98->palette->rgb32[i+NP2PAL_GRPH].p.r = pc98->palette->anapal1[pal->p.r & 15];
			if (pc98->system->config.skipline) {
				pc98->palette->rgb32[i+NP2PAL_SKIP].p.b = pc98->palette->anapal2[pal->p.b & 15];
				pc98->palette->rgb32[i+NP2PAL_SKIP].p.g = pc98->palette->anapal2[pal->p.g & 15];
				pc98->palette->rgb32[i+NP2PAL_SKIP].p.r = pc98->palette->anapal2[pal->p.r & 15];
			}
		}
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<NP2PALS_GRPH; i++) {
			if (bit & (1 << i)) {
				pc98->palette->rgb16[i+NP2PAL_GRPH] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH]);
				pc98->palette->rgb16[i+NP2PAL_SKIP] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_SKIP]);
			}
		}
	}
#endif
}

static void pal_makedegital(const UINT8 *paltbl) {

	UINT	i;

	for (i=0; i<4; i++) {
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 0].d =
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 8].d =
									pc98->palette->degpal1[(paltbl[i] >> 4) & 7].d;
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 4].d =
		pc98->palette->rgb32[i+NP2PAL_GRPH+12].d =
									pc98->palette->degpal1[paltbl[i] & 7].d;
		if (pc98->system->config.skipline) {
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 0].d =
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 8].d =
									pc98->palette->degpal2[(paltbl[i] >> 4) & 7].d;
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 4].d =
			pc98->palette->rgb32[i+NP2PAL_SKIP+12].d =
									pc98->palette->degpal2[paltbl[i] & 7].d;
		}
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<4; i++) {
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 0] =
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 8] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH+0]);
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 4] =
			pc98->palette->rgb16[i+NP2PAL_GRPH+12] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH+4]);
		}
		if (pc98->system->config.skipline) {
			for (i=0; i<4; i++) {
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 0] =
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 8] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_SKIP+0]);
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 4] =
				pc98->palette->rgb16[i+NP2PAL_SKIP+12] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_SKIP+4]);
			}
		}
	}
#endif
}

static void pal_makedegital_mono(const UINT8 *paltbl) {

	UINT	i;
#if defined(SUPPORT_16BPP)
	RGB16	pal16;
#endif

	if ((pc98->system->config.LCD_MODE & 3) == 3) {
		// LCD mode
		for (i = 0; i < 8; i++)
		{
			pc98->palette->rgb32[i + NP2PAL_GRPH].d = pc98->palette->lcdpal[i].d;
		}
		pc98->palette->rgb32[8 + NP2PAL_GRPH].d = 0xffffff;
		if (pc98->system->config.skipline) {
			for (i = 0; i < 8; i++)
			{
				pc98->palette->rgb32[i + NP2PAL_SKIP].d = pc98->palette->lcdpal[i].d;
			}
		}
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i = 0; i < 8; i++)
		{
			pal16 = scrnmng_makepal16(pc98->palette->lcdpal[i]);
			pc98->palette->rgb16[i + NP2PAL_GRPH] = pal16;
		}
		 pc98->palette->rgb16[8 + NP2PAL_GRPH] = scrnmng_makepal16(pc98->palette->rgb32[8 + NP2PAL_GRPH]);
		if (pc98->system->config.skipline)
		{
			for (i = 0; i < 8; i++)
			{
				pal16 = scrnmng_makepal16(pc98->palette->lcdpal[i]);
				pc98->palette->rgb16[i + NP2PAL_SKIP] = pal16;
			}
		}
	} else
#endif
	{
		for (i = 0; i < 8; i++)
		{
			pc98->palette->rgb32[i + NP2PAL_GRPH].d = pc98->palette->degpal1[i].d;
		}
		pc98->palette->rgb32[8 + NP2PAL_GRPH].d = 0x0000000;
		if (pc98->system->config.skipline) {
			for (i = 0; i < 8; i++)
			{
				pc98->palette->rgb32[i + NP2PAL_SKIP].d = pc98->palette->degpal1[i].d;
			}
		}
#if defined(SUPPORT_16BPP)
		if (scrnmng_getbpp() == 16)
		{
			for (i = 0; i < 8; i++)
			{
				pal16 = scrnmng_makepal16(pc98->palette->degpal1[i]);
				pc98->palette->rgb16[i + NP2PAL_GRPH] = pal16;
			}
			pc98->palette->rgb16[8 + NP2PAL_GRPH] = scrnmng_makepal16(pc98->palette->rgb32[8 + NP2PAL_GRPH]);
			if (pc98->system->config.skipline)
			{
				for (i = 0; i < 8; i++)
				{
					pal16 = scrnmng_makepal16(pc98->palette->degpal1[i]);
					pc98->palette->rgb16[i + NP2PAL_SKIP] = pal16;
				}
			}
		}
#endif
	}
}

void pal_makeanalog_lcd(RGB32 *pal, UINT16 bit) {

	UINT	i;
	UINT	j;

	for (i=0; i<NP2PALS_GRPH; i++, pal++) {
		if (bit & (1 << i)) {
			j = (pal->p.b & 15);
			j |= (pal->p.r & 15) << 4;
			j |= (pal->p.g & 15) << 8;
			pc98->palette->rgb32[i+NP2PAL_SKIP].d =
			pc98->palette->rgb32[i+NP2PAL_GRPH].d = pc98->palette->lcdpal[pc98->palette->lcdtbl[j]].d;
		}
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<NP2PALS_GRPH; i++) {
			if (bit & (1 << i)) {
				pc98->palette->rgb16[i+NP2PAL_GRPH] =
				pc98->palette->rgb16[i+NP2PAL_SKIP] =
								scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH]);
			}
		}
	}
#endif
}

static void pal_makedegital_lcd(const UINT8 *paltbl) {

	UINT	i;
	UINT32	pal32;
#if defined(SUPPORT_16BPP)
	RGB16	pal16;
#endif

	for (i=0; i<4; i++) {
		pal32 = pc98->palette->lcdpal[(paltbl[i] >> 3) & 14].d;
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 0].d = pal32;
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 8].d = pal32;
		pal32 = pc98->palette->lcdpal[(paltbl[i] << 1) & 14].d;
		pc98->palette->rgb32[i+NP2PAL_GRPH+ 4].d = pal32;
		pc98->palette->rgb32[i+NP2PAL_GRPH+12].d = pal32;
		if (pc98->system->config.skipline) {
			pal32 = pc98->palette->rgb32[i+NP2PAL_GRPH+ 0].d;
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 0].d = pal32;
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 8].d = pal32;
			pal32 = pc98->palette->rgb32[i+NP2PAL_GRPH+ 4].d;
			pc98->palette->rgb32[i+NP2PAL_SKIP+ 4].d = pal32;
			pc98->palette->rgb32[i+NP2PAL_SKIP+12].d = pal32;
		}
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<4; i++) {
			pal16 = scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH+0]);
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 0] = pal16;
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 8] = pal16;
			pal16 = scrnmng_makepal16(pc98->palette->rgb32[i+NP2PAL_GRPH+4]);
			pc98->palette->rgb16[i+NP2PAL_GRPH+ 4] = pal16;
			pc98->palette->rgb16[i+NP2PAL_GRPH+12] = pal16;
		}
		if (pc98->system->config.skipline) {
			for (i=0; i<4; i++) {
				pal16 = pc98->palette->rgb16[i+NP2PAL_GRPH+ 0];
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 0] = pal16;
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 8] = pal16;
				pal16 = pc98->palette->rgb16[i+NP2PAL_GRPH+ 4];
				pc98->palette->rgb16[i+NP2PAL_SKIP+ 4] = pal16;
				pc98->palette->rgb16[i+NP2PAL_SKIP+12] = pal16;
			}
		}
	}
#endif
}

static void pal_maketext(void) {

	UINT	i;
	UINT	j;
	UINT	k;
#if defined(SUPPORT_16BPP)
	RGB16	pal16;
#endif

	k = NP2PAL_TEXT2;
	for (i=0; i<8; i++) {
		pc98->palette->rgb32[i+1+NP2PAL_TEXT].d = pc98->palette->degpal1[i].d;
		pc98->palette->rgb32[i+1+NP2PAL_TEXT3].d = pc98->palette->degpal1[i].d;
		for (j=0; j<NP2PALS_GRPH; j++, k++) {
			pc98->palette->rgb32[k].d = pc98->palette->degpal1[i].d;
		}
	}
	pc98->palette->rgb32[NP2PAL_TEXT3] = pc98->palette->rgb32[NP2PAL_TEXT3 + 1];
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		k = NP2PAL_TEXT2;
		for (i=0; i<8; i++) {
			pal16 = scrnmng_makepal16(pc98->palette->degpal1[i]);
			pc98->palette->rgb16[i+1+NP2PAL_TEXT] = pal16;
			pc98->palette->rgb16[i+1+NP2PAL_TEXT3] = pal16;
			for (j=0; j<NP2PALS_GRPH; j++, k++) {
				pc98->palette->rgb16[k] = pal16;
			}
		}
		pc98->palette->rgb16[NP2PAL_TEXT3] = pc98->palette->rgb16[NP2PAL_TEXT3 + 1];
	}
#endif
}

static void pal_maketext_lcd(void) {

	UINT	i;
	UINT	j;
	UINT	k;
#if defined(SUPPORT_16BPP)
	RGB16	pal16;
#endif

	k = NP2PAL_TEXT2;
	for (i=0; i<8; i++) {
		pc98->palette->rgb32[i+1+NP2PAL_TEXT].d = pc98->palette->lcdpal[i*2].d;
		pc98->palette->rgb32[i+1+NP2PAL_TEXT3].d = pc98->palette->lcdpal[i*2].d;
		for (j=0; j<NP2PALS_GRPH; j++, k++) {
			pc98->palette->rgb32[k].d = pc98->palette->lcdpal[i*2].d;
		}
	}
	pc98->palette->rgb32[NP2PAL_TEXT3] = pc98->palette->rgb32[NP2PAL_TEXT3 + 1];
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		k = NP2PAL_TEXT2;
		for (i=0; i<8; i++) {
			pal16 = scrnmng_makepal16(pc98->palette->lcdpal[i*2]);
			pc98->palette->rgb16[i+1+NP2PAL_TEXT] = pal16;
			pc98->palette->rgb16[i+1+NP2PAL_TEXT3] = pal16;
			for (j=0; j<NP2PALS_GRPH; j++, k++) {
				pc98->palette->rgb16[k] = pal16;
			}
		}
		pc98->palette->rgb16[NP2PAL_TEXT3] = pc98->palette->rgb16[NP2PAL_TEXT3 + 1];
	}
#endif
}

#if defined(SUPPORT_PC9821)
static void pal_maketext256(void) {

	UINT	i;
#if defined(SUPPORT_16BPP)
	RGB16	pal16;
#endif

	for (i=0; i<8; i++) {
		pc98->palette->rgb32[i+1+NP2PAL_TEXTEX].d = pc98->palette->degpal1[i].d;
		pc98->palette->rgb32[i+1+NP2PAL_TEXTEX3].d = pc98->palette->degpal1[i].d;
	}
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<8; i++) {
			pal16 = scrnmng_makepal16(pc98->palette->degpal1[i]);
			pc98->palette->rgb16[i+1+NP2PAL_TEXTEX] = pal16;
			pc98->palette->rgb16[i+1+NP2PAL_TEXTEX3] = pal16;
		}
	}
#endif
}
#endif

static void pal_makeingmono(void) {							// ver0.28/pr4

	int		i;

	if (pc98->io->gdc.analog) {
		for (i=0; i<16; i++) {
			pc98->palette->pal_monotable[i] = pc98->io->gdc.anapal[i].p.g & 8;
		}
	}
	else {
		for (i=0; i<4; i++) {
			pc98->palette->pal_monotable[i+0] = pc98->io->gdc.degpal[i] & 0x40;
			pc98->palette->pal_monotable[i+8] = pc98->io->gdc.degpal[i] & 0x40;
			pc98->palette->pal_monotable[i+4] = pc98->io->gdc.degpal[i] & 0x4;
			pc98->palette->pal_monotable[i+12] = pc98->io->gdc.degpal[i] & 0x4;
		}
	}
}

#if defined(SUPPORT_PC9821)
static void pal_make9821(const UINT8 *pal) {

	int		i;
	RGB32	*p;

	p = pc98->palette->rgb32 + NP2PAL_GRPHEX;
	for (i=0; i<256; i++) {
		p[i].p.g = pal[i*4+0];
		p[i].p.r = pal[i*4+1];
		p[i].p.b = pal[i*4+2];
	}
	pc98->palette->rgb32[NP2PAL_TEXTEX3].d = pc98->palette->rgb32[NP2PAL_GRPHEX].d;
#if defined(SUPPORT_16BPP)
	if (scrnmng_getbpp() == 16) {
		for (i=0; i<256; i++) {
			pc98->palette->rgb16[i + NP2PAL_GRPHEX] =
							scrnmng_makepal16(pc98->palette->rgb32[i + NP2PAL_GRPHEX]);
		}
		pc98->palette->rgb16[NP2PAL_TEXTEX3] = pc98->palette->rgb16[NP2PAL_GRPHEX];
	}
#endif
}
#endif

void pal_change(UINT8 textpalset) {

	if (textpalset) {
		if (!(pc98->system->config.LCD_MODE & 1)) {
			pal_maketext();
		}
		else {
			pal_maketext_lcd();
		}
		pc98->palette->rgb32[NP2PAL_TEXT].d = pc98->palette->rgb32[NP2PAL_TEXT2].d;
#if defined(SUPPORT_16BPP)
		pc98->palette->rgb16[NP2PAL_TEXT] = pc98->palette->rgb16[NP2PAL_TEXT2];
#endif
#if defined(SUPPORT_PC9821)
		pal_maketext256();
#endif
	}
#if defined(SUPPORT_PC9821)
	if (pc98->io->gdc.analog & 2) {
		pal_make9821(pc98->io->gdc.anareg + (16 * 3));
		scrndraw_changepalette();
		return;
	}
#endif
	if (!(pc98->system->config.LCD_MODE & 1)) {
		if (pc98->io->gdc.mode1 & 2) {
			if (pc98->io->gdcs.textdisp & GDCSCRN_ENABLE) {
				pal_makedegital(deftbl);
			}else{
				pal_makedegital_mono(pc98->io->gdc.degpal);
			}
			pal_makeingmono();
		}
		else {
			if (pc98->io->gdc.analog) {
				pal_makeanalog(pc98->io->gdc.anapal, 0xffff);
			}
			else {
				pal_makedegital(pc98->io->gdc.degpal);
			}
		}
	}
	else {
		if (pc98->io->gdc.mode1 & 2) {
			if (pc98->io->gdcs.textdisp & GDCSCRN_ENABLE) {
				pal_makedegital(deftbl);
			}else{
				pal_makedegital_mono(pc98->io->gdc.degpal);
			}
			pal_makeingmono();
		}
		else {
			if (pc98->io->gdc.analog) {
				pal_makeanalog_lcd(pc98->io->gdc.anapal, 0xffff);
			}
			else {
				pal_makedegital_lcd(pc98->io->gdc.degpal);
			}
		}
	}
	if (pc98->system->config.skipline) {
		pc98->palette->rgb32[NP2PAL_TEXT].d = pc98->palette->rgb32[NP2PAL_SKIP].d;
#if defined(SUPPORT_16BPP)
		pc98->palette->rgb16[NP2PAL_TEXT] = pc98->palette->rgb16[NP2PAL_SKIP];
#endif
	}
	scrndraw_changepalette();
}

void pal_eventclear(void) {

	pc98->palette->palevent.anabit = 0;
	pc98->palette->palevent.events = 0;
	if ((!pc98->system->status.drawframe) || (!pc98->system->config.RASTER) || (scrnmng_getbpp() == 8)) {
		pc98->palette->palevent.events--;					// 0xffffffff にする...
	}
	else {
		CopyMemory(pc98->palette->palevent.pal, pc98->io->gdc.anapal, sizeof(pc98->io->gdc.anapal));
		pc98->palette->palevent.vsyncpal = 0;
	}
}

