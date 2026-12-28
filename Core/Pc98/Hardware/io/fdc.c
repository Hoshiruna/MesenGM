//
// FDC μPD765A
//

#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<diskimage/fddfile.h>

#if 1
#undef	TRACEOUT
#define	TRACEOUT(s)	(void)(s)
#endif	/* 0 */


enum {
	FDC_DMACH2HD	= 2,
	FDC_DMACH2DD	= 3
};

static const UINT8 FDCCMD_TABLE[32] = {
						0, 0, 8, 2, 1, 8, 8, 1, 0, 8, 1, 0, 8, 5, 0, 2,
						0, 8, 0, 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0};


#define FDC_FORCEREADY (1)
#define	FDC_DELAYERROR7

#define FDC_INT_DELAY		6			/*!< Delay 100ms */
						

void fdc_intwait(NEVENTITEM item) {
	
	if (item->flag & NEVENT_SETEVENT) {
		pc98->io->fdc.intreq = TRUE;
		if (pc98->io->fdc.chgreg & 1) {
			pic_setirq(0x0b);
		}
		else {
			pic_setirq(0x0a);
		}
	}
}

void fdc_interrupt(void) {
	
	nevent_set(NEVENT_FDCINT, 512, fdc_intwait, NEVENT_ABSOLUTE);
}

static void fdc_interruptreset(void) {

	pc98->io->fdc.intreq = FALSE;
}

static BOOL fdc_isfdcinterrupt(void) {

	return(pc98->io->fdc.intreq);
}

REG8 DMACCALL fdc_dmafunc(REG8 func) {

//	TRACEOUT(("fdc_dmafunc = %d", func));
	switch(func) {
		case DMAEXT_START:
			return(1);

		case DMAEXT_END:				// TC
			pc98->io->fdc.tc = 1;
			break;
	}
	return(0);
}

static void fdc_dmaready(REG8 enable) {

	if (pc98->io->fdc.chgreg & 1) {
		pc98->io->dmac.dmach[FDC_DMACH2HD].ready = enable;
	}
	else {
		pc98->io->dmac.dmach[FDC_DMACH2DD].ready = enable;
	}
}


// ----------------------------------------------------------------------

void fdcsend_error7(void) {

	pc98->io->fdc.tc = 0;
	pc98->io->fdc.event = FDCEVENT_BUFSEND;
	pc98->io->fdc.bufp = 0;
	pc98->io->fdc.bufcnt = 7;
	pc98->io->fdc.buf[0] = (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >>  0);
	pc98->io->fdc.buf[1] = (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >>  8);
	pc98->io->fdc.buf[2] = (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >> 16);
	pc98->io->fdc.buf[3] = pc98->io->fdc.C;
	pc98->io->fdc.buf[4] = pc98->io->fdc.H;
	pc98->io->fdc.buf[5] = pc98->io->fdc.R;
	pc98->io->fdc.buf[6] = pc98->io->fdc.N;
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB | FDCSTAT_DIO;
	pc98->io->fdc.stat[pc98->io->fdc.us] = 0;										// ver0.29
	fdc_dmaready(0);
	dmac_check();
	fdc_interrupt();
}

void fdcsend_success7(void) {

	pc98->io->fdc.tc = 0;
	pc98->io->fdc.event = FDCEVENT_BUFSEND;
	pc98->io->fdc.bufp = 0;
	pc98->io->fdc.bufcnt = 7;
#ifdef SUPPORT_KAI_IMAGES
	if (fdd_fdcresult() == FALSE) {
		pc98->io->fdc.buf[0] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
		pc98->io->fdc.buf[1] = 0;
		pc98->io->fdc.buf[2] = 0;
	}
	else {
		//	FDイメージファイルがFDCリザルトコードを持っている場合は
		//	(fdc.statに設定しているはずなので)そちらを設定
		pc98->io->fdc.buf[0] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us | (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >>  0);
		pc98->io->fdc.buf[1] = (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >>  8);
		pc98->io->fdc.buf[2] = (UINT8)(pc98->io->fdc.stat[pc98->io->fdc.us] >> 16);
	}
#else
	pc98->io->fdc.buf[0] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
	pc98->io->fdc.buf[1] = 0;
	pc98->io->fdc.buf[2] = 0;
#endif
	pc98->io->fdc.buf[3] = pc98->io->fdc.C;
	pc98->io->fdc.buf[4] = pc98->io->fdc.H;
	pc98->io->fdc.buf[5] = pc98->io->fdc.R;
	pc98->io->fdc.buf[6] = pc98->io->fdc.N;
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB | FDCSTAT_DIO;
	pc98->io->fdc.stat[pc98->io->fdc.us] = 0;										// ver0.29
	fdc_dmaready(0);
	dmac_check();
	fdc_interrupt();
}

#if 0
// FDCのタイムアウト			まぁ本当はこんなんじゃダメだけど…	ver0.29
void fdctimeoutproc(NEVENTITEM item) {

	if (item->flag & NEVENT_SETEVENT) {
		pc98->io->fdc.stat[pc98->io->fdc.us] = FDCRLT_IC0 | FDCRLT_EN | (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
		fdcsend_error7();
	}
}

static void fdc_timeoutset(void) {

	nevent_setbyms(NEVENT_FDCTIMEOUT, 166, fdctimeoutproc, NEVENT_ABSOLUTE);
}
#endif



static BOOL FDC_DriveCheck(BOOL protectcheck) {

//	if (!fddfile[fdc.us].fname[0]) {
	if (!fdd_diskready(pc98->io->fdc.us)) {
		pc98->io->fdc.stat[pc98->io->fdc.us] = FDCRLT_IC0 | FDCRLT_NR | (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
		fdcsend_error7();
		return(FALSE);
	}
//	else if ((protectcheck) && (fddfile[fdc.us].protect)) {
	else if ((protectcheck) && fdd_diskprotect(pc98->io->fdc.us)) {
		pc98->io->fdc.stat[pc98->io->fdc.us] = FDCRLT_IC0 | FDCRLT_NW | (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
		fdcsend_error7();
		return(FALSE);
	}
	return(TRUE);
}

// ----------------------------------------------------------------------

static void get_mtmfsk(void) {

	pc98->io->fdc.mt = (pc98->io->fdc.cmd >> 7) & 1;
	pc98->io->fdc.mf = pc98->io->fdc.cmd & 0x40;							// ver0.29
	pc98->io->fdc.sk = (pc98->io->fdc.cmd >> 5) & 1;
}

static void get_hdus(void) {

	pc98->io->fdc.hd = (pc98->io->fdc.cmds[0] >> 2) & 1;
	pc98->io->fdc.us = pc98->io->fdc.cmds[0] & 3;
}

static void get_chrn(void) {

	pc98->io->fdc.C = pc98->io->fdc.cmds[1];
	pc98->io->fdc.H = pc98->io->fdc.cmds[2];
	pc98->io->fdc.R = pc98->io->fdc.cmds[3];
	pc98->io->fdc.N = pc98->io->fdc.cmds[4];
}

static void get_eotgsldtl(void) {

	pc98->io->fdc.eot = pc98->io->fdc.cmds[5];
	pc98->io->fdc.gpl = pc98->io->fdc.cmds[6];
	pc98->io->fdc.dtl = pc98->io->fdc.cmds[7];
}

// --------------------------------------------------------------------------

static void readsector(void);
static void FDC_ReadData(void);

static void FDC_Invalid(void) {							// cmd: xx

	pc98->io->fdc.event = FDCEVENT_BUFSEND;
	pc98->io->fdc.bufcnt = 1;
	pc98->io->fdc.bufp = 0;
	pc98->io->fdc.buf[0] = 0x80;
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB | FDCSTAT_DIO;
}

#ifdef SUPPORT_KAI_IMAGES

static BOOL fdc_nfd1_diag_target(void) {

	UINT	drv;

	//	get_hdus()前なので、FDC状態を変更せずコマンドバイトから対象ドライブを得る
	drv = pc98->io->fdc.cmds[0] & 3;
	return(pc98->floppy->fddfile[drv].type == DISKTYPE_NFD &&
		pc98->floppy->fddfile[drv].inf.nfd.revision);
}

static void fdc_nfd1_diag_ready(void) {


	pc98->io->fdc.event = FDCEVENT_BUFSEND2;
	pc98->io->fdc.bufp = 0;
#if 0
	pc98->io->fdc.status = FDCSTAT_NDM | FDCSTAT_CB;
	if (!(pc98->io->fdc.ctrlreg & 0x10)) {
		pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_DIO;
	}
#else
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_DIO | FDCSTAT_CB;
	if (pc98->io->fdc.nd) {
		pc98->io->fdc.status |= FDCSTAT_NDM;
	}
#endif
	fdc_dmaready(1);
	dmac_check();
}

static void FDC_ReadDiagnostic(void) {					// cmd: 02

	//	コマンド開始時にNFD r1かを確認　NFD以外は従来のREAD DATA
	if (pc98->io->fdc.event == FDCEVENT_CMDRECV) {
		pc98->io->transfer.fdc_diag_nfd1_mode = fdc_nfd1_diag_target();
	}
	if (!pc98->io->transfer.fdc_diag_nfd1_mode) {
		FDC_ReadData();
		return;
	}

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
			get_chrn();
			get_eotgsldtl();
			if (pc98->io->transfer.fdc_lasttreg[pc98->io->fdc.us] != pc98->io->fdc.treg[pc98->io->fdc.us]) {
				pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.C;
			}
			pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
			if (!FDC_DriveCheck(FALSE)) {
				pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
				return;
			}
			if (fdd_diagread() == SUCCESS) {
				fdc_nfd1_diag_ready();
				break;
			}
			//	0xc0は特殊読み込み情報無し。従来のREAD DATAへ切り替える
			if (pc98->floppy->fddlasterror == 0xc0) {
				pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
				FDC_ReadData();
				break;
			}
			pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
			pc98->io->fdc.stat[pc98->io->fdc.us] = pc98->io->fdc.us | (pc98->io->fdc.hd << 2) | FDCRLT_IC0 | FDCRLT_ND;
			fdcsend_error7();
			break;

		case FDCEVENT_NEXTDATA:
			pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
			pc98->io->fdc.bufcnt = 0;
			fdcsend_success7();
			break;

		default:
			pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
			FDC_ReadData();
			break;
	}
}
#endif

static void FDC_Specify(void) {							// cmd: 03

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			pc98->io->fdc.srt = pc98->io->fdc.cmds[0] >> 4;
			pc98->io->fdc.hut = pc98->io->fdc.cmds[0] & 0x0f;
			pc98->io->fdc.hlt = pc98->io->fdc.cmds[1] >> 1;
			pc98->io->fdc.nd = pc98->io->fdc.cmds[1] & 1;
			//fdc.stat[fdc.us] = (fdc.hd << 2) | fdc.us;
			break;
	}
	pc98->io->fdc.event = FDCEVENT_NEUTRAL;
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= FDCSTAT_RQM;
}

static void FDC_SenseDeviceStatus(void) {				// cmd: 04

	switch (pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
			pc98->io->fdc.buf[0] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
			//fdc.stat[fdc.us] = (fdc.hd << 2) | fdc.us;
			//fdc.stat[fdc.us] = fdc.us;
			if (pc98->io->fdc.equip & (1 << pc98->io->fdc.us)) {
				pc98->io->fdc.buf[0] |= 0x08;
				if (!pc98->io->fdc.treg[pc98->io->fdc.us]) {
					pc98->io->fdc.buf[0] |= 0x10;
				}
				if (fdd_diskready(pc98->io->fdc.us) || (pc98->io->fdc.ctrlreg & 0x40)) {/* 170107 念のため */
					pc98->io->fdc.buf[0] |= 0x20;
				}
				if (pc98->floppy->fddfile[pc98->io->fdc.us].protect) {
					pc98->io->fdc.buf[0] |= 0x40;
				}
			}
			else {
				pc98->io->fdc.buf[0] |= 0x80;
			}
//			TRACEOUT(("FDC_SenseDeviceStatus %.2x", fdc.buf[0]));
			pc98->io->fdc.event = FDCEVENT_BUFSEND;
			pc98->io->fdc.bufcnt = 1;
			pc98->io->fdc.bufp = 0;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
			pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB | FDCSTAT_DIO;
			break;

		default:
			pc98->io->fdc.event = FDCEVENT_NEUTRAL;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= FDCSTAT_RQM;
			break;
	}
}

static BRESULT writesector(void) {

	pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
	if (!FDC_DriveCheck(TRUE)) {
		return(FAILURE);
	}
	if (fdd_write()) {
		pc98->io->fdc.stat[pc98->io->fdc.us] = pc98->io->fdc.us | (pc98->io->fdc.hd << 2) | FDCRLT_IC0 | FDCRLT_ND;
		fdcsend_error7();
		return(FAILURE);
	}
	pc98->io->fdc.event = FDCEVENT_BUFRECV;
	pc98->io->fdc.bufcnt = 128 << pc98->io->fdc.N;
	pc98->io->fdc.bufp = 0;
//	fdc.status = FDCSTAT_RQM | FDCSTAT_NDM | FDCSTAT_CB;
	fdc_dmaready(1);
	dmac_check();
	return(SUCCESS);
}

static void FDC_WriteData(void) {						// cmd: 05
														// cmd: 09
	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
			get_chrn();
			get_eotgsldtl();
			pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
			if(pc98->io->transfer.fdc_lasttreg[pc98->io->fdc.us] != pc98->io->fdc.treg[pc98->io->fdc.us]){
				pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.C;	/* 170101 ST modified to work on Windows 9x/2000 */
			}
			if (FDC_DriveCheck(TRUE)) {
				pc98->io->fdc.event = FDCEVENT_BUFRECV;
				pc98->io->fdc.bufcnt = 128 << pc98->io->fdc.N;
				pc98->io->fdc.bufp = 0;
#if 1															// ver0.27 ??
				pc98->io->fdc.status &= 0x0f;
				pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
				pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB;
				if (pc98->io->fdc.nd) {
					pc98->io->fdc.status |= FDCSTAT_NDM;
				}
#else
				pc98->io->fdc.status = FDCSTAT_RQM | FDCSTAT_NDM | FDCSTAT_CB;
#endif
				fdc_dmaready(1);
				dmac_check();
			}
			break;

		case FDCEVENT_BUFRECV:
			if (writesector()) {
				return;
			}
			/* 170101 ST modified to work on Windows 9x/2000 form ... */
			//if (fdc.tc) {
			//	fdcsend_success7();
			//	return;
			//}
			if ((pc98->io->fdc.tc) || (pc98->io->fdc.R++ == pc98->io->fdc.eot)) {
				pc98->io->fdc.R = 1;
				if (pc98->io->fdc.mt) {
					pc98->io->fdc.hd ^= 1;
					pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
					pc98->io->fdc.H ^= 1;
					if (pc98->io->fdc.tc || !pc98->io->fdc.H) {
						pc98->io->fdc.C++;
						fdcsend_success7();
						break;
					}
				}
				else {
					pc98->io->fdc.C++;
					fdcsend_success7();
				}
				//fdc.stat[fdc.us] = fdc.us | (fdc.hd << 2) |
				//									FDCRLT_IC0 | FDCRLT_EN;
				//fdcsend_error7();
				break;
			}
			/* 170101 ST modified to work on Windows 9x/2000 ... to */
			break;

		default:
			pc98->io->fdc.event = FDCEVENT_NEUTRAL;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= FDCSTAT_RQM;
			break;
	}
}

static void readsector(void) {

	pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
	if (!FDC_DriveCheck(FALSE)) {
		return;
	}
	if (fdd_read()) {
		pc98->io->fdc.stat[pc98->io->fdc.us] = pc98->io->fdc.us | (pc98->io->fdc.hd << 2) | FDCRLT_IC0 | FDCRLT_ND;
		fdcsend_error7();
		return;
	}

	pc98->io->fdc.event = FDCEVENT_BUFSEND2;
	pc98->io->fdc.bufp = 0;
#if 0															// ver0.27 ??
	pc98->io->fdc.status = FDCSTAT_NDM | FDCSTAT_CB;
	if (!(pc98->io->fdc.ctrlreg & 0x10)) {
		pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_DIO;
	}
#else
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_DIO | FDCSTAT_CB;
	if (pc98->io->fdc.nd) {
		pc98->io->fdc.status |= FDCSTAT_NDM;
	}
#endif
	fdc_dmaready(1);
	dmac_check();
}

static void FDC_ReadData(void) {						// cmd: 06
														// cmd: 0c
	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
			get_chrn();
			get_eotgsldtl();
			if(pc98->io->transfer.fdc_lasttreg[pc98->io->fdc.us] != pc98->io->fdc.treg[pc98->io->fdc.us]){
				pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.C;	/* 170101 ST modified to work on Windows 9x/2000 */
			}
			readsector();
			break;

		case FDCEVENT_NEXTDATA:
			pc98->io->fdc.bufcnt = 0;
			if (pc98->io->fdc.R++ == pc98->io->fdc.eot) {
				/* 170101 ST modified to work on Windows 9x/2000 form ... */
				pc98->io->fdc.R = 1;
				if (pc98->io->fdc.mt) {
					pc98->io->fdc.hd ^= 1;
					pc98->io->fdc.H ^= 1;
					if (pc98->io->fdc.H) {
						readsector();
						break;
					}
				}
				pc98->io->fdc.C++;
				fdcsend_success7();
				//fdc.stat[fdc.us] = fdc.us | (fdc.hd << 2) |
				//									FDCRLT_IC0 | FDCRLT_EN;
				//fdcsend_error7();
				break;
				/* 170101 ST modified to work on Windows 9x/2000 ... to */
			}
			readsector();
			break;

#ifdef FDC_DELAYERROR7
		case FDCEVENT_BUSY:
			break;
#endif

		default:
			pc98->io->fdc.event = FDCEVENT_NEUTRAL;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= FDCSTAT_RQM;
			break;
	}
}

static void FDC_Recalibrate(void) {						// cmd: 07

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
//			fdc.ncn = 0;
//			fdc.R = 1;						/* 170107 for Windows95 */
//			fdc.crcn = fdc.R;				/* 170107 for Windows95 */
			pc98->io->fdc.int_stat[pc98->io->fdc.us] = /* (fdc.hd << 2) | */ pc98->io->fdc.us;
			pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_SE;
			if (!(pc98->io->fdc.equip & (1 << pc98->io->fdc.us))) {
				pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_IC0;
				if (!(pc98->io->fdc.ctrlreg & 0x40)) {
					// 強制ReadyでなければNR
					pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_NR;
				}
				else {
					// 強制ReadyならばNRは立たないがECが立つ(sector0が見つからないので)
					pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_EC;
				}
			}
			else if (!fdd_diskready(pc98->io->fdc.us)) {
				// Win95, 98用
				pc98->io->fdc.ncn = 0;
				pc98->io->fdc.R = 1;						/* 170107 for Windows95 */
				pc98->io->fdc.crcn = pc98->io->fdc.R;				/* 170107 for Windows95 */
				if (pc98->io->fdc.ctrlreg & 0x40) {
					pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.ncn;
				}else{
					pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_NR;
				}
			}
			else {
				pc98->io->fdc.ncn = 0;
				pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.ncn;
				pc98->io->fdc.R = 1;						/* 170107 for Windows95 */
				pc98->io->fdc.crcn = pc98->io->fdc.R;				/* 170107 for Windows95 */
			}
			pc98->io->fdc.int_timer[pc98->io->fdc.us] = FDC_INT_DELAY;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= (1 << pc98->io->fdc.us);

//			fdc_interrupt();
			break;
//		default:
//		fdc_interrupt();
//		break;
	}
	pc98->io->fdc.event = FDCEVENT_NEUTRAL;
	pc98->io->fdc.status |= FDCSTAT_RQM;
	pc98->io->fdc.status &= ~FDCSTAT_CB;
}

static void FDC_SenceintStatus(void) {					// cmd: 08

	int		i;

	pc98->io->fdc.event = FDCEVENT_BUFSEND;
	pc98->io->fdc.bufp = 0;
	pc98->io->fdc.bufcnt = 0;
	pc98->io->fdc.status &= 0x0f;
	pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB | FDCSTAT_DIO;


//	if (fdc_isfdcinterrupt()) {
//		i = 0;
		if (pc98->io->fdc.stat[pc98->io->fdc.us]) {
			pc98->io->fdc.buf[0] = (UINT8)pc98->io->fdc.stat[pc98->io->fdc.us];
			pc98->io->fdc.buf[1] = pc98->io->fdc.treg[pc98->io->fdc.us];
			pc98->io->fdc.bufcnt = 2;
			pc98->io->fdc.stat[pc98->io->fdc.us] = 0;
//			TRACEOUT(("fdc stat - %d [%.2x]", fdc.us, fdc.buf[0]));
		}
		else {
			for (i=0; i<4; i++) {
				if (pc98->io->fdc.stat[i]) {
					pc98->io->fdc.buf[0] = (UINT8)pc98->io->fdc.stat[i];
					pc98->io->fdc.buf[1] = pc98->io->fdc.treg[i];
					pc98->io->fdc.bufcnt = 2;
					pc98->io->fdc.stat[i] = 0;
//					TRACEOUT(("fdc stat - %d [%.2x]", i, fdc.buf[0]));
					break;
				}
			}
		}
//		for (; i<4; i++) {
//			if (fdc.stat[i]) {
//				break;
//			}
//		}
//		if (i >= 4) {
//			fdc_interruptreset();
//		}
//
//	}
	if (!pc98->io->fdc.bufcnt) {
		pc98->io->fdc.buf[0] = FDCRLT_IC1;
		pc98->io->fdc.bufcnt = 1;
	}
	/* 170101 ST modified to work on Windows 9x/2000 form ... */
	else if ((pc98->io->fdc.ctrlreg & 0x08) == 0) {
		//fdc.buf[0] |= 0x08;
		//fdc.bufcnt = 1;
		pc98->io->fdc.ctrlreg |= 0x08; // アクセスされたらモータ回す･･･ np21w ver0.86 rev39
	}
	/* 170101 ST modified to work on Windows 9x/2000 ... to */
}

static void FDC_ReadID(void) {							// cmd: 0a

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			pc98->io->fdc.mf = pc98->io->fdc.cmd & 0x40;
			get_hdus();
			if (fdd_readid() == SUCCESS) {
				fdcsend_success7();
				//fdc.status = 0x80; // TEST
			}
			else {
				pc98->io->fdc.stat[pc98->io->fdc.us] = pc98->io->fdc.us | (pc98->io->fdc.hd << 2) |
//													FDCRLT_IC0 | FDCRLT_MA;
													FDCRLT_IC0 | FDCRLT_ND;

				fdcsend_error7();
			}
			break;
	}
}

static void FDC_WriteID(void) {							// cmd: 0d

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
//			TRACE_("FDC_WriteID FDCEVENT_CMDRECV", 0);
			get_hdus();
			pc98->io->fdc.N = pc98->io->fdc.cmds[1];
			pc98->io->fdc.sc = pc98->io->fdc.cmds[2];
			pc98->io->fdc.gpl = pc98->io->fdc.cmds[3];
			pc98->io->fdc.d = pc98->io->fdc.cmds[4];
			if (FDC_DriveCheck(TRUE)) {
//				TRACE_("FDC_WriteID FDC_DriveCheck", 0);
				if (fdd_formatinit()) {
//					TRACE_("FDC_WriteID fdd_formatinit", 0);
					fdcsend_error7();
					break;
				}
				/* 170107 modified to work on Windows 9x/2000 form ... */
				if (!fdd_isformating()) {
					pc98->io->fdc.crcn = 1;
					fdcsend_success7();
					break;
				}
				/* 170107 modified to work on Windows 9x/2000 ... to */
//				TRACE_("FDC_WriteID FDCEVENT_BUFRECV", 0);
				pc98->io->fdc.event = FDCEVENT_BUFRECV;
				pc98->io->fdc.bufcnt = 4;
				pc98->io->fdc.bufp = 0;
#if 1															// ver0.27 ??
				pc98->io->fdc.status &= 0x0f;
				pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
				pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB;
				if (pc98->io->fdc.nd) {
					pc98->io->fdc.status |= FDCSTAT_NDM;
				}
#else
				pc98->io->fdc.status = FDCSTAT_RQM | FDCSTAT_NDM | FDCSTAT_CB;
#endif
				fdc_dmaready(1);
				dmac_check();
			}
			break;

		case FDCEVENT_BUFRECV:
			if (fdd_formating(pc98->io->fdc.buf)) {
				fdcsend_error7();
				break;
			}
			if ((pc98->io->fdc.tc) || (!fdd_isformating())) {
				fdcsend_success7();
				return;
			}
			pc98->io->fdc.event = FDCEVENT_BUFRECV;
			pc98->io->fdc.bufcnt = 4;
			pc98->io->fdc.bufp = 0;
#if 1															// ver0.27 ??
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
			pc98->io->fdc.status |= FDCSTAT_RQM | FDCSTAT_CB;
			if (pc98->io->fdc.nd) {
				pc98->io->fdc.status |= FDCSTAT_NDM;
			}
#else
			pc98->io->fdc.status = FDCSTAT_RQM | FDCSTAT_NDM | FDCSTAT_CB;
#endif
			break;

		default:
			pc98->io->fdc.event = FDCEVENT_NEUTRAL;
			pc98->io->fdc.status = FDCSTAT_RQM;
			break;
	}
}

static void FDC_Seek(void) {							// cmd: 0f

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
//			fdc.ncn = fdc.cmds[1];
//			fdc.treg[fdc.us] = fdc.ncn;
//			fdc.R = 1;
//			fdc.crcn = fdc.R;				/* 170107 for Windows95 */
			/* 170101 ST modified to work on Windows 9x/2000 */
			pc98->io->fdc.int_stat[pc98->io->fdc.us] = /*(fdc.hd << 2) |*/ pc98->io->fdc.us;
			pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_SE;
			if (!fdd_diskready(pc98->io->fdc.us)) {
				pc98->io->fdc.int_stat[pc98->io->fdc.us] |= FDCRLT_IC0 | FDCRLT_NR;
			}
			else {
				pc98->io->fdc.ncn = pc98->io->fdc.cmds[1];
				pc98->io->fdc.treg[pc98->io->fdc.us] = pc98->io->fdc.ncn;
				pc98->io->fdc.R = 1;
				pc98->io->fdc.crcn = pc98->io->fdc.R;				/* 170107 for Windows95 */
				/* 170107 for Windows95 form ... */
				//if (fdd_seek()) {
				//	fdc.stat[fdc.us] |= FDCRLT_IC0;
				//}
				pc98->io->transfer.fdc_lasttreg[pc98->io->fdc.us] = pc98->io->fdc.treg[pc98->io->fdc.us];
				/* 170107 for Windows95 ... to */
			}
			pc98->io->fdc.int_timer[pc98->io->fdc.us] = FDC_INT_DELAY;
			pc98->io->fdc.status &= 0x0f;
			pc98->io->fdc.status |= (1 << pc98->io->fdc.us);
//			fdc_interrupt();
			break;
	}
	pc98->io->fdc.event = FDCEVENT_NEUTRAL;
	pc98->io->fdc.status |= FDCSTAT_RQM;
	pc98->io->fdc.status &= ~FDCSTAT_CB;
}

#ifdef SUPPORT_KAI_IMAGES
static void FDC_ScanEqual(void) {						// cmd: 11, 19, 1d

	switch(pc98->io->fdc.event) {
		case FDCEVENT_CMDRECV:
			get_hdus();
			get_chrn();
			pc98->io->fdc.eot = pc98->io->fdc.cmds[5];
			pc98->io->fdc.gpl = pc98->io->fdc.cmds[6];
			pc98->io->fdc.stp = pc98->io->fdc.cmds[7];
			break;
	}
}
#endif

// --------------------------------------------------------------------------

typedef void (*FDCOPE)(void);

static const FDCOPE FDC_Ope[0x20] = {
				FDC_Invalid,
				FDC_Invalid,
#ifdef SUPPORT_KAI_IMAGES
				FDC_ReadDiagnostic,
#else
				FDC_ReadData,
#endif
				FDC_Specify,
				FDC_SenseDeviceStatus,
				FDC_WriteData,
				FDC_ReadData,
				FDC_Recalibrate,
				FDC_SenceintStatus,
				FDC_WriteData,
				FDC_ReadID,
				FDC_Invalid,
				FDC_ReadData,
				FDC_WriteID,
				FDC_Invalid,
				FDC_Seek,
				FDC_Invalid,					// 10
#ifdef SUPPORT_KAI_IMAGES
				FDC_ScanEqual,
#else
				FDC_Invalid,			// FDC_ScanEqual,
#endif
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
#ifdef SUPPORT_KAI_IMAGES
				FDC_ScanEqual,
#else
				FDC_Invalid,			// FDC_ScanEqual,
#endif
				FDC_Invalid,
				FDC_Invalid,
				FDC_Invalid,
#ifdef SUPPORT_KAI_IMAGES
				FDC_ScanEqual,
#else
				FDC_Invalid,			// FDC_ScanEqual,
#endif
				FDC_Invalid,
				FDC_Invalid};


// --------------------------------------------------------------------------

static void fdcstatusreset(void) {

	pc98->io->fdc.event = FDCEVENT_NEUTRAL;
	pc98->io->fdc.status = FDCSTAT_RQM;
#ifdef SUPPORT_KAI_IMAGES
	pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
#endif
}

void DMACCALL fdc_datawrite(REG8 data) {

//	if ((fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO)) == FDCSTAT_RQM) {
		switch(pc98->io->fdc.event) {
			case FDCEVENT_BUFRECV:
//				TRACE_("write", fdc.bufp);
				pc98->io->fdc.buf[pc98->io->fdc.bufp++] = data;
				if ((!(--pc98->io->fdc.bufcnt)) || (pc98->io->fdc.tc)) {
					pc98->io->fdc.status &= ~FDCSTAT_RQM;
					FDC_Ope[pc98->io->fdc.cmd & 0x1f]();
				}
				break;

			case FDCEVENT_CMDRECV:
				pc98->io->fdc.cmds[pc98->io->fdc.cmdp++] = data;
				if (!(--pc98->io->fdc.cmdcnt)) {
					pc98->io->fdc.status &= ~FDCSTAT_RQM;
					FDC_Ope[pc98->io->fdc.cmd & 0x1f]();
				}
				break;

			default:
				pc98->io->fdc.cmd = data;
				get_mtmfsk();
				pc98->io->fdc.status |= FDCSTAT_CB;	// コマンド受けたらCBをセット
				if (FDCCMD_TABLE[data & 0x1f]) {
					pc98->io->fdc.event = FDCEVENT_CMDRECV;
					pc98->io->fdc.cmdp = 0;
					pc98->io->fdc.cmdcnt = FDCCMD_TABLE[data & 0x1f];
					pc98->io->fdc.status |= FDCSTAT_RQM;
				}
				else {
					pc98->io->fdc.status &= ~FDCSTAT_RQM;
					FDC_Ope[pc98->io->fdc.cmd & 0x1f]();
				}
				break;
		}
//	}
}

REG8 DMACCALL fdc_dataread(void) {

	int		i;

//	if ((fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO))
//									== (FDCSTAT_RQM | FDCSTAT_DIO)) {
		switch(pc98->io->fdc.event) {
			case FDCEVENT_BUFSEND:
				pc98->io->fdc.lastdata = pc98->io->fdc.buf[pc98->io->fdc.bufp++];
				if (!(--pc98->io->fdc.bufcnt)) {
					pc98->io->fdc.event = FDCEVENT_NEUTRAL;
					pc98->io->fdc.status &= ~(1 << pc98->io->fdc.us);
					pc98->io->fdc.status &= ~(FDCSTAT_DIO | FDCSTAT_CB);
					pc98->io->fdc.status |= FDCSTAT_RQM;
				}
				// 割り込みクリア処理
				for (i = 0; i < 4; i++) {
					if (pc98->io->fdc.stat[i]) {
						break;
					}
				}
				if (i >= 4) {
					fdc_interruptreset();
				}
				break;

			case FDCEVENT_BUFSEND2:
				if (pc98->io->fdc.bufcnt) {
					pc98->io->fdc.lastdata = pc98->io->fdc.buf[pc98->io->fdc.bufp++];
					pc98->io->fdc.bufcnt--;
				}
				if (pc98->io->fdc.tc) {
					if (!pc98->io->fdc.bufcnt) {						// ver0.26
						pc98->io->fdc.R++;
						if ((pc98->io->fdc.cmd & 0x80) && fdd_seeksector()) {
							pc98->io->fdc.C += pc98->io->fdc.hd;
							pc98->io->fdc.H = pc98->io->fdc.hd ^ 1;
							pc98->io->fdc.R = 1;
						}
					}
					/* 170101 ST modified to work on Windows 9x/2000 */
					pc98->io->fdc.R = 1;
					fdcsend_success7();
				}
				if (!pc98->io->fdc.bufcnt) {
					pc98->io->fdc.event = FDCEVENT_NEXTDATA;
					pc98->io->fdc.status &= ~(FDCSTAT_RQM | FDCSTAT_NDM);
					FDC_Ope[pc98->io->fdc.cmd & 0x1f]();
				}
				break;
		}
//	}
	return(pc98->io->fdc.lastdata);
}

/* SEEKとRECALIBRATEの割り込み通知処理 */
void fdc_intdelay(void) {

	int		i;

	for (i = 0; i < 4; i++) {
		if (pc98->io->fdc.int_timer[i]) {
			pc98->io->fdc.int_timer[i]--;
			if (!pc98->io->fdc.int_timer[i]) {
				pc98->io->fdc.stat[i] = pc98->io->fdc.int_stat[i];
				fdc_interrupt();
			}
		}
	}
}

// ---- I/O

static void IOOUTCALL fdc_o92(UINT port, REG8 dat) {

	TRACEOUT(("fdc out %.2x %.2x [%.4x:%.4x]", port, dat, CPU_CS, CPU_IP));

	if (((port >> 4) ^ pc98->io->fdc.chgreg) & 1) {
		return;
	}
//	/* 170101 ST modified to work on Windows 9x/2000 form ... */
//	if (fdc.status & FDCSTAT_DIO) {
//		fdc.status &= ~FDCSTAT_DIO;
//		fdc.status |= FDCSTAT_RQM;
//	}
//	/* 170101 ST modified to work on Windows 9x/2000 ... to */

	if ((pc98->io->fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO)) == FDCSTAT_RQM) {
		fdc_datawrite(dat);
	}
}

static void IOOUTCALL fdc_o94(UINT port, REG8 dat) {

	UINT8	i;

	TRACEOUT(("fdc out %.2x %.2x [%.4x:%.4x]", port, dat, CPU_CS, CPU_IP));

	if (((port >> 4) ^ pc98->io->fdc.chgreg) & 1) {
		return;
	}
	if ((pc98->io->fdc.ctrlreg ^ dat) & 0x10) {
		fdcstatusreset();
		fdc_dmaready(0);
		dmac_check();
	}
	/* 170101 ST modified to work on Windows 9x/2000 form ... */
	if ((pc98->io->fdc.ctrlreg ^ dat) & 0x80) {
		if (dat & 0x80) {
			fdcstatusreset();

			if(dat & 0x08){ // XXX: Workaround for OSASK
				// FDCリセット後 1,024ms以内にINTがアクティブになる
				for (i = 0; i < 4; i++) {
					pc98->io->fdc.int_stat[i] = pc98->io->fdc.stat[i];
					pc98->io->fdc.int_timer[i] = FDC_INT_DELAY;
				}
			}
		}
	}
	if (pc98->io->fdc.chgreg & 4) {
		if ((pc98->io->fdc.ctrlreg ^ dat) & 0x08) {
			if (dat & 0x08) {
				for (i = 0; i < 4; i++) {
					if (fdd_diskready(i)) {
						pc98->io->fdc.int_stat[i] = FDCRLT_AI | i;
						pc98->io->fdc.int_timer[i] = FDC_INT_DELAY;
						pc98->io->fdc.status |= (1 << i);
					}
				}
			}
		}
	}
	/* 170101 ST modified to work on Windows 9x/2000 ... to */
	pc98->io->fdc.ctrlreg = dat;
}

static REG8 IOINPCALL fdc_i90(UINT port) {

	TRACEOUT(("fdc in %.2x %.2x [%.4x:%.4x]", port, pc98->io->fdc.status,
															CPU_CS, CPU_IP));

	if (((port >> 4) ^ pc98->io->fdc.chgreg) & 1) {
		return(0xff);
	}
	return(pc98->io->fdc.status);
}

static REG8 IOINPCALL fdc_i92(UINT port) {

	REG8	ret;

	if (((port >> 4) ^ pc98->io->fdc.chgreg) & 1) {
		return(0xff);
	}
	if ((pc98->io->fdc.status & (FDCSTAT_RQM | FDCSTAT_DIO))
										== (FDCSTAT_RQM | FDCSTAT_DIO)) {
		ret = fdc_dataread();
	}
	else {
		ret = pc98->io->fdc.lastdata;
	}
	TRACEOUT(("fdc in %.2x %.2x [%.4x:%.4x]", port, ret, CPU_CS, CPU_IP));
	return(ret);
}

static REG8 IOINPCALL fdc_i94(UINT port) {

	REG8 ret;

	if (((port >> 4) ^ pc98->io->fdc.chgreg) & 1) {
		return(0xff);
	}

	ret = 0x40;
	if (!(port & 0x10))		/* CC */
	{
		ret |= 0x20;		/* DMA */
		ret |= 0x10;		/* readyを立てるるる */
	}

	if (pc98->system->timing.dipsw[0] & 8)
	{
		ret |= 0x04;		/* 内蔵優先 */
	}
	else
	{
		ret |= 0x08;		/* 外付け優先 */
	}
	TRACEOUT(("fdc in %.2x %.2x [%.4x:%.4x]", port, ret,
														CPU_CS, CPU_IP));

	return ret;
}


static void IOOUTCALL fdc_obe(UINT port, REG8 dat) {
	
	TRACEOUT(("fdc out %.2x %.2x [%.4x:%.4x]", port, dat, CPU_CS, CPU_IP));

	pc98->io->fdc.chgreg = dat;
	if (pc98->io->fdc.chgreg & 2) {
		CTRL_FDMEDIA = DISKTYPE_2HD;
	}
	else {
		CTRL_FDMEDIA = DISKTYPE_2DD;
	}
	(void)port;
}

static REG8 IOINPCALL fdc_ibe(UINT port) {

	(void)port;
	TRACEOUT(("fdc in %.2x %.2x [%.4x:%.4x]", port, ((pc98->io->fdc.chgreg & 3) | 8),
														CPU_CS, CPU_IP));

	return((pc98->io->fdc.chgreg & 3) | 8 | 0xf0);
}

static void IOOUTCALL fdc_o4be(UINT port, REG8 dat) {
	
	TRACEOUT(("fdc out %.2x %.2x [%.4x:%.4x]", port, dat, CPU_CS, CPU_IP));

	pc98->io->fdc.reg144 = dat;
	if (dat & 0x10) {
		pc98->io->fdc.rpm[(dat >> 5) & 3] = dat & 1;
	}
	(void)port;
}

static REG8 IOINPCALL fdc_i4be(UINT port) {

	(void)port;
	TRACEOUT(("fdc in %.2x %.2x [%.4x:%.4x]", port, (pc98->io->fdc.rpm[(pc98->io->fdc.reg144 >> 5) & 3] | 0xf0),
													CPU_CS, CPU_IP));
	return(pc98->io->fdc.rpm[(pc98->io->fdc.reg144 >> 5) & 3] | 0xfe);
}


// ---- I/F

static const IOOUT fdco90[4] = {
					NULL,		fdc_o92,	fdc_o94,	NULL};
static const IOINP fdci90[4] = {
					fdc_i90,	fdc_i92,	fdc_i94,	NULL};
static const IOOUT fdcobe[1] = {fdc_obe};
static const IOINP fdcibe[1] = {fdc_ibe};

void fdc_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pc98->io->fdc, sizeof(pc98->io->fdc));
#ifdef SUPPORT_KAI_IMAGES
	pc98->io->transfer.fdc_diag_nfd1_mode = FALSE;
#endif
	pc98->io->fdc.equip = pConfig->fddequip;
#if defined(SUPPORT_PC9821)
	pc98->io->fdc.support144 = 1;
#else
	pc98->io->fdc.support144 = pConfig->usefd144;
#endif
	fdcstatusreset();
	dmac_attach(DMADEV_2HD, FDC_DMACH2HD);
	dmac_attach(DMADEV_2DD, FDC_DMACH2DD);
	CTRL_FDMEDIA = DISKTYPE_2HD;
	pc98->io->fdc.chgreg = 3;
}

void fdc_bind(void) {

	iocore_attachcmnoutex(0x0090, 0x00f9, fdco90, 4);
	iocore_attachcmninpex(0x0090, 0x00f9, fdci90, 4);
	iocore_attachcmnoutex(0x00c8, 0x00f9, fdco90, 4);
	iocore_attachcmninpex(0x00c8, 0x00f9, fdci90, 4);

	if (pc98->io->fdc.support144) {
		iocore_attachout(0x04be, fdc_o4be);
		iocore_attachinp(0x04be, fdc_i4be);
	}
	iocore_attachsysoutex(0x00be, 0x0cff, fdcobe, 1);
	iocore_attachsysinpex(0x00be, 0x0cff, fdcibe, 1);
}

