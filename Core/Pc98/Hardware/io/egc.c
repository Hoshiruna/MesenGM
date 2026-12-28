#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<mem/memegc.h>
#include	<vram/vram.h>


// エンディアン修正しる。

static const UINT16 maskword[16][4] = {
				{0x0000,0x0000,0x0000,0x0000}, {0xffff,0x0000,0x0000,0x0000},
				{0x0000,0xffff,0x0000,0x0000}, {0xffff,0xffff,0x0000,0x0000},
				{0x0000,0x0000,0xffff,0x0000}, {0xffff,0x0000,0xffff,0x0000},
				{0x0000,0xffff,0xffff,0x0000}, {0xffff,0xffff,0xffff,0x0000},
				{0x0000,0x0000,0x0000,0xffff}, {0xffff,0x0000,0x0000,0xffff},
				{0x0000,0xffff,0x0000,0xffff}, {0xffff,0xffff,0x0000,0xffff},
				{0x0000,0x0000,0xffff,0xffff}, {0xffff,0x0000,0xffff,0xffff},
				{0x0000,0xffff,0xffff,0xffff}, {0xffff,0xffff,0xffff,0xffff}};


static void IOOUTCALL egc_o4a0(UINT port, REG8 value) {

	if (!(pc98->video->vramop.operate & (1 << VOPBIT_EGC))) {
		return;
	}

//	TRACEOUT(port, value);
	switch(port & 0x000f) {
		case 0x00:
			pc98->io->egc.access &= 0xff00;
			pc98->io->egc.access |= value;
			break;
		case 0x01:
			pc98->io->egc.access &= 0x00ff;
			pc98->io->egc.access |= value << 8;
			break;

		case 0x02:
			pc98->io->egc.fgbg &= 0xff00;
			pc98->io->egc.fgbg |= value;
			break;
		case 0x03:
			pc98->io->egc.fgbg &= 0x00ff;
			pc98->io->egc.fgbg |= value << 8;
			break;

		case 0x04:
			pc98->io->egc.ope &= 0xff00;
			pc98->io->egc.ope |= value;
			break;
		case 0x05:
			pc98->io->egc.ope &= 0x00ff;
			pc98->io->egc.ope |= value << 8;
			break;

		case 0x06:
			pc98->io->egc.fg &= 0xff00;
			pc98->io->egc.fg |= value;
			pc98->io->egc.fgc.d[0] = *(UINT32 *)(maskword[value & 15] + 0);
			pc98->io->egc.fgc.d[1] = *(UINT32 *)(maskword[value & 15] + 2);
			break;
		case 0x07:
			pc98->io->egc.fg &= 0x00ff;
			pc98->io->egc.fg |= value << 8;
			break;

		case 0x08:
			if (!(pc98->io->egc.fgbg & 0x6000)) {
				pc98->io->egc.mask._b[0] = value;
			}
			break;
		case 0x09:
			if (!(pc98->io->egc.fgbg & 0x6000)) {
				pc98->io->egc.mask._b[1] = value;
			}
			break;

		case 0x0a:
			pc98->io->egc.bg &= 0xff00;
			pc98->io->egc.bg |= value;
			pc98->io->egc.bgc.d[0] = *(UINT32 *)(maskword[value & 15] + 0);
			pc98->io->egc.bgc.d[1] = *(UINT32 *)(maskword[value & 15] + 2);
			break;
		case 0x0b:
			pc98->io->egc.bg &= 0x00ff;
			pc98->io->egc.bg |= value << 8;
			break;

		case 0x0c:
			pc98->io->egc.sft &= 0xff00;
			pc98->io->egc.sft |= value;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;
		case 0x0d:
			pc98->io->egc.sft &= 0x00ff;
			pc98->io->egc.sft |= value << 8;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;

		case 0x0e:
			pc98->io->egc.leng &= 0xff00;
			pc98->io->egc.leng |= value;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;
		case 0x0f:
			pc98->io->egc.leng &= 0x00ff;
			pc98->io->egc.leng |= value << 8;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;
	}
}

void egc_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pc98->io->egc, sizeof(pc98->io->egc));
	pc98->io->egc.access = 0xfff0;
	pc98->io->egc.fgbg = 0x00ff;
	pc98->io->egc.mask.w = 0xffff;
	pc98->io->egc.leng = 0x000f;
	egcshift();
	pc98->io->egc.srcmask.w = 0xffff;

	(void)pConfig;
}

void egc_bind(void) {

	UINT	i;

	for (i=0; i<16; i++) {
		iocore_attachout(0x04a0 + i, egc_o4a0);
	}
}

void IOOUTCALL egc_w16(UINT port, REG16 value) {

	if (!(pc98->video->vramop.operate & (1 << VOPBIT_EGC))) {
		return;
	}

//	TRACEOUTW(port, value);
	switch(port & 0x000f) {
		case 0x00:
			pc98->io->egc.access = value;
			break;

		case 0x02:
			pc98->io->egc.fgbg = value;
			break;

		case 0x04:
			pc98->io->egc.ope = value;
			break;

		case 0x06:
			pc98->io->egc.fg = value;
			pc98->io->egc.fgc.d[0] = *(UINT32 *)(maskword[value & 15] + 0);
			pc98->io->egc.fgc.d[1] = *(UINT32 *)(maskword[value & 15] + 2);
			break;

		case 0x08:
			if (!(pc98->io->egc.fgbg & 0x6000)) {
				pc98->io->egc.mask.w = value;
			}
			break;

		case 0x0a:
			pc98->io->egc.bg = value;
			pc98->io->egc.bgc.d[0] = *(UINT32 *)(maskword[value & 15] + 0);
			pc98->io->egc.bgc.d[1] = *(UINT32 *)(maskword[value & 15] + 2);
			break;

		case 0x0c:
			pc98->io->egc.sft = value;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;

		case 0x0e:
			pc98->io->egc.leng = value;
			egcshift();
			pc98->io->egc.srcmask.w = 0xffff;
			break;
	}
}

