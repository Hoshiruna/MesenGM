#ifndef NP2_IOCORE_H
#define NP2_IOCORE_H

#include <pccore.h>

typedef void (*FNIORESET)(const NP2CFG *pConfig);
typedef void (*FNIOBIND)(void);
typedef void(IOOUTCALL *IOOUT)(UINT port, REG8 val);
typedef REG8(IOINPCALL *IOINP)(UINT port);

#include "lsidef.h"

#include "artic.h"
#include "cgrom.h"
#include "cpuio.h"
#include "crtc.h"
#include "dipsw.h"
#include "egc.h"
#include "emsio.h"
#include "epsonio.h"
#include "fdc.h"
#include "fdd320.h"
#include "gdc.h"
#include "gdc_cmd.h"
#include "mouseif.h"
#include "necio.h"
#include "nmiio.h"
#include "np2sysp.h"
#include "pic.h"
#include "pit.h"
#include "printif.h"
#include "sysport.h"
#include <io/dmac.h>
#include <io/serial.h>
#include <io/upd4990.h>

#if defined(SUPPORT_PC9821)
#include "pcidev.h"
#endif
#if defined(SUPPORT_PEGC)
#include "pegc.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
	IOOUT	ioout[256];
	IOINP	ioinp[256];
	UINT	type;
	UINT	port;
} _IOFUNC, *IOFUNC;

typedef struct {
	IOFUNC		base[256];
	UINT		busclock;
	LISTARRAY	iotbl;
} _IOCORE, *IOCORE;

struct Pc98PortState {
	struct {
		EGCQUAD egc_src;
		EGCQUAD egc_data;
	} planes;
	struct {
		int fdc_lasttreg[4];
		BOOL fdc_diag_nfd1_mode;
		UINT8 fdd320_stat;
	} transfer;
	struct {
		REG8 lastData;
		REG8 i44Data;
		int selectBusyFlag;
		int selectCounter;
		REG8 prtIEEE_data;
		REG8 prtIEEE_status;
		REG8 prtIEEE_control;
		REG8 prtIEEE_mode;
		REG8 i14bData;
		REG8 i14dData;
		REG8 i14eData;
	} printing;
	struct {
		int mouseif_limitcounter;
		int mouseif_test;
		int mouseif_absflag;
	} pointer;
	struct {
		UINT8 rs232c_buf[64];
		UINT8 rs232c_buf_rpos;
		UINT8 rs232c_buf_wpos;
		int rs232c_removecounter;
		UINT8 rs232c_fifo_writebuf[256];
		int rs232c_fifo_writebuf_rpos;
		int rs232c_fifo_writebuf_wpos;
	} serial;
	_ARTIC artic;
	_CGROM cgrom;
	_CGWINDOW cgwindow;
	_CRTC crtc;
	_DMAC dmac;
	_EGC egc;
	_EPSONIO epsonio;
	_EMSIO emsio;
	_FDC fdc;
	_GDC gdc;
	_GDCS gdcs;
	_GRCG grcg;
	_KEYBRD keybrd;
	_MOUSEIF mouseif;
	_NECIO necio;
	_NMIIO nmiio;
	_NP2SYSP np2sysp;
	_PIC pic;
	_PIT pit;
	_RS232C rs232c;
	_RS232CFIFO rs232cfifo;
	_SYSPORT sysport;
	_UPD4990 uPD4990;
	_UPD4990HRT uPD4990HRT;
	_PCIDEV pcidev;
	PCIREGWCB pciWrite[PCI_DEVICES_MAX];
	_PEGC pegc;
	_IOCORE dispatch;
	UINT8 termination[0x100];
	int beepMode;
	int beepPhase;
};

#if defined(SUPPORT_PEGC)

#endif

// I/O - 8bit decode
void iocore_attachcmnout(UINT port, IOOUT func);
void iocore_attachcmninp(UINT port, IOINP func);
void iocore_attachcmnoutex(UINT port, UINT mask, const IOOUT *func, UINT funcs);
void iocore_attachcmninpex(UINT port, UINT mask, const IOINP *func, UINT funcs);

// システムI/O - 10bit decode
void iocore_attachsysout(UINT port, IOOUT func);
void iocore_attachsysinp(UINT port, IOINP func);
void iocore_attachsysoutex(UINT port, UINT mask, const IOOUT *func, UINT funcs);
void iocore_attachsysinpex(UINT port, UINT mask, const IOINP *func, UINT funcs);

// サウンドI/O - 12bit decode
BRESULT iocore_attachsndout(UINT port, IOOUT func);
BRESULT iocore_detachsndout(UINT port);
BRESULT iocore_attachsndinp(UINT port, IOINP func);
BRESULT iocore_detachsndinp(UINT port);

// 拡張I/O - 16bit decode
BRESULT iocore_attachout(UINT port, IOOUT func);
BRESULT iocore_detachout(UINT port);
BRESULT iocore_attachinp(UINT port, IOINP func);
BRESULT iocore_detachinp(UINT port);

void iocore_create(void);
void iocore_destroy(void);
BRESULT iocore_build(void);

void iocore_cbreset(const FNIORESET *pfn, UINT uCount, const NP2CFG *pConfig);
void iocore_cbbind(const FNIOBIND *pfn, UINT uCount);
void iocore_reset(const NP2CFG *pConfig);
void iocore_bind(void);

void IOOUTCALL iocore_out8(UINT port, REG8 dat);
REG8 IOINPCALL iocore_inp8(UINT port);

void IOOUTCALL iocore_out16(UINT port, REG16 dat);
REG16 IOINPCALL iocore_inp16(UINT port);

void IOOUTCALL iocore_out32(UINT port, UINT32 dat);
UINT32 IOINPCALL iocore_inp32(UINT port);

#ifdef __cplusplus
}
#endif

#endif /* NP2_IOCORE_H */
