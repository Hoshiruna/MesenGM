/*
 * BMSIO.C: I-O Bank Memory
 *
 */

#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<io/bmsio.h>



// ---- internal

void bmsio_setnumbanks(UINT8 num) {
	UINT32 memsize;

	memsize = ((UINT32)num) * 0x20000;
	if (pc98->bms->bmsiowork.bmsmemsize != memsize) {
		if (pc98->bms->bmsiowork.bmsmem) {
			_MFREE(pc98->bms->bmsiowork.bmsmem);
			pc98->bms->bmsiowork.bmsmem = NULL;
			pc98->bms->bmsiowork.bmsmemsize = 0;
		}
	}
	if (pc98->bms->bmsiowork.bmsmem == NULL) {
		if (memsize > 0) {
			pc98->bms->bmsiowork.bmsmem = (BYTE *)_MALLOC(memsize, "BMSMEM");
			if (pc98->bms->bmsiowork.bmsmem == NULL) {
				num = 0;
				memsize = 0;
			}
		}
	}
	pc98->bms->bmsio.cfg.numbanks = num;
	pc98->bms->bmsiowork.bmsmemsize = memsize;
}

// ---- I/O

static void IOOUTCALL bmsio_o00ec(UINT port, REG8 dat) {
	UINT8 bank;

	bank=dat;
	pc98->bms->bmsio.bank=bank;
	if (bank<pc98->bms->bmsio.cfg.numbanks)  {
		pc98->bms->bmsio.nomem=0;
	}
	else {
		pc98->bms->bmsio.nomem=1;
	}
}

static REG8 IOINPCALL bmsio_i00ec(UINT port) {
	return pc98->bms->bmsio.bank;
}

// ---- I/F

/*
ダイアログで設定した内容を動作環境に反映する
	NP2リセット時に呼ばれる(STATSAVEのロード時は呼ばれない)
*/
void bmsio_set(void) {
	pc98->bms->bmsio.cfg = pc98->bms->bmsiocfg;
}

void bmsio_reset(const NP2CFG *pConfig) {
	(void)pConfig;
	if (pc98->bms->bmsio.cfg.enabled) {
		bmsio_setnumbanks(pc98->bms->bmsio.cfg.numbanks);
		bmsio_o00ec(0,0);
	}
	else {
		bmsio_setnumbanks(1);
		bmsio_o00ec(0,0);
	}
}

void bmsio_bind(void) {
	if (pc98->bms->bmsio.cfg.enabled) {
		iocore_attachout(pc98->bms->bmsio.cfg.port, bmsio_o00ec);
		iocore_attachinp(pc98->bms->bmsio.cfg.port, bmsio_i00ec);
	}
}

