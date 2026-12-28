#include	<compiler.h>
#include	<pccore.h>
#include	<io/iocore.h>


// こっちで処理するか　シリンダ倍移動で誤魔化すか悩ましいところ



static REG8 IOINPCALL fdd320_i51(UINT port) {

	(void)port;
	return(0x00);
}

static REG8 IOINPCALL fdd320_i55(UINT port) {

	pc98->io->transfer.fdd320_stat ^= 0xff;
	(void)port;
	return(pc98->io->transfer.fdd320_stat);
}


// ----

static const IOINP fdd320i51[4] = {
					fdd320_i51,	NULL,		fdd320_i55,	NULL};

void fdd320_reset(const NP2CFG *pConfig) {

	pc98->io->transfer.fdd320_stat = 0xff;
}

void fdd320_bind(void) {

	iocore_attachcmninpex(0x0051, 0x00f9, fdd320i51, 4);
}

