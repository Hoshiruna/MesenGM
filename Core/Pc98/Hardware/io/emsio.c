#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>


// ---- I/O

static void IOOUTCALL emsio_o08e1(UINT port, REG8 dat) {

	UINT	pos;
	UINT32	addr;

	pos = (port >> 1) & 3;
	if (!pc98->io->emsio.target) {
		addr = 0xc0000 + (pos << 14);
		pc98->io->emsio.addr[pos] = addr;
		CPU_SETEMM(pos, addr);
	}
	else if (pc98->io->emsio.target <= pc98->io->emsio.maxmem) {
		dat &= 0xfc;
		addr = (pc98->io->emsio.target << 20) + (dat << 12);
		pc98->io->emsio.addr[pos] = addr;
		CPU_SETEMM(pos, addr);
	}
}

static void IOOUTCALL emsio_o08e9(UINT port, REG8 dat) {

	pc98->io->emsio.target = (UINT8)(dat & 0x0f);
	(void)port;
}

static REG8 IOINPCALL emsio_i08e9(UINT port) {

	if ((pc98->io->emsio.target) && (pc98->io->emsio.target <= pc98->io->emsio.maxmem)) {
		return(0);
	}
	else {
		return(0xff);
	}
	(void)port;
}

// ---- I/F

void emsio_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pc98->io->emsio, sizeof(pc98->io->emsio));
#if 1 || !defined(CPUCORE_IA32)
	pc98->io->emsio.maxmem = (pc98->system->timing.extmem > 255 ? 255 : pc98->system->timing.extmem); // XXX: 256MB以上のときどうなる？
#endif
	pc98->io->emsio.addr[0] = 0xc0000;
	pc98->io->emsio.addr[1] = 0xc4000;
	pc98->io->emsio.addr[2] = 0xc8000;
	pc98->io->emsio.addr[3] = 0xcc000;

	(void)pConfig;
}

void emsio_bind(void) {

	UINT	i;

	for (i=0; i<4; i++) {
		CPU_SETEMM(i, pc98->io->emsio.addr[i]);
	}
	if (pc98->io->emsio.maxmem) {
		iocore_attachout(0x08e1, emsio_o08e1);
		iocore_attachout(0x08e3, emsio_o08e1);
		iocore_attachout(0x08e5, emsio_o08e1);
		iocore_attachout(0x08e7, emsio_o08e1);
		iocore_attachout(0x08e9, emsio_o08e9);
		iocore_attachinp(0x08e9, emsio_i08e9);
	}
}

