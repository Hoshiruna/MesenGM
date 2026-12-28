#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<sound/sound.h>
#include	<sound/beep.h>


void IOOUTCALL dipsw_w8(UINT port, REG8 value) {

	UINT8	set;

	switch(port & 0x0f00) {
		case 0x0400:
			if (!(iflags[value] & 0x04)) {
				set = value & 0xfc;
				if ((pc98->system->timing.dipsw[0] ^ set) & 0xfc) {
					pc98->system->timing.dipsw[0] &= ~(0xfc);
					pc98->system->timing.dipsw[0] |= set;
				}
			}
			break;

		case 0x0500:
			if (!(iflags[value] & 0x04)) {
				set = value & 0xef;
				if ((pc98->system->timing.dipsw[1] ^ set) & 0xef) {
					pc98->system->timing.dipsw[1] &= ~(0xef);
					pc98->system->timing.dipsw[1] |= set;
				}
			}
			break;

		case 0x0600:
			if (!(iflags[value] & 0x04)) {
				set = value & 0x7f;
				if ((pc98->system->timing.dipsw[2] ^ set) & 0x7f) {
					pc98->system->timing.dipsw[2] &= ~(0x7f);
					pc98->system->timing.dipsw[2] |= set;
				}
			}
			break;

		case 0x0700:
			if (!(iflags[value] & 0x04)) {
				set = (value & 0x20) >> 1;
				if ((pc98->system->timing.dipsw[1] ^ set) & 0x10) {
					pc98->system->timing.dipsw[1] ^= 0x10;
				}
				set = (value >> 2) & 0x03;
				if (pc98->system->config.BEEP_VOL != set) {
					pc98->system->config.BEEP_VOL = set;
					beep_setvol(set);
				}
			}
			break;

		case 0x0e00:
			if (!(iflags[value] & 0x04)) {
				set = (value & 0x10) << 3;
				if ((pc98->system->timing.dipsw[2] ^ set) & 0x80) {
					pc98->system->timing.dipsw[2] ^= 0x80;
				}
			}
			break;
	}
}

REG8 IOINPCALL dipsw_r8(UINT port) {

	REG8	ret;

	ret = 0xff;
	switch(port & 0x0f00) {
		case 0x0400:
			ret = pc98->system->timing.dipsw[0] & 0xfc;
			if (iflags[ret] & 0x04) {
				ret |= 0x01;
			}
			break;

		case 0x0500:
			ret = pc98->system->timing.dipsw[1] & 0xef;
			if (iflags[ret] & 0x04) {
				ret |= 0x10;
			}
			break;

		case 0x0600:
			ret = pc98->system->timing.dipsw[2] & 0x7f;
			if (iflags[ret] & 0x04) {
				ret |= 0x80;
			}
			break;

		case 0x0700:
			ret = ((pc98->system->timing.dipsw[1] & 0x10) << 1) |
					((pc98->system->config.BEEP_VOL & 0x03) << 2);
			if (iflags[ret] & 0x04) {
				ret |= 0x80;
			}
			break;

		case 0x0e00:
			ret = (pc98->system->timing.dipsw[2] & 0x80) >> 3;
			if (iflags[ret] & 0x04) {
				ret |= 0x80;
			}
			break;
	}
	return(ret);
}

