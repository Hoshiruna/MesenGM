
// PC-9821 PCIバス

// 現状はConfiguration Mechanism #1対応でバス番号0のみ。bios1a.cにエミュレーションPCI BIOSがあります。

#include	<compiler.h>

#if defined(SUPPORT_PC9821)

#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>

#if defined(SUPPORT_PCI)

#include	<dosio.h>
#include	"pci/cbusbridge.h"
#include	"pci/98graphbridge.h"
#include	<wab/cirrus_vga_extern.h>

#define GETCFGREG_B(reg, ofs)			PCI_GETCFGREG_B(reg, ofs)
#define GETCFGREG_W(reg, ofs)			PCI_GETCFGREG_W(reg, ofs)
#define GETCFGREG_D(reg, ofs)			PCI_GETCFGREG_D(reg, ofs)

#define SETCFGREG_B(reg, ofs, value)	PCI_SETCFGREG_B(reg, ofs, value)
#define SETCFGREG_W(reg, ofs, value)	PCI_SETCFGREG_W(reg, ofs, value)
#define SETCFGREG_D(reg, ofs, value)	PCI_SETCFGREG_D(reg, ofs, value)

#define SETCFGREG_B_MASK(reg, ofs, value, mask)	PCI_SETCFGREG_B_MASK(reg, ofs, value, mask)
#define SETCFGREG_W_MASK(reg, ofs, value, mask)	PCI_SETCFGREG_W_MASK(reg, ofs, value, mask)
#define SETCFGREG_D_MASK(reg, ofs, value, mask)	PCI_SETCFGREG_D_MASK(reg, ofs, value, mask)

enum { pcidev_pcmc_deviceid = 0 };

//UINT8 PCI_INTLINE2IRQTBL[] = {
////  INTA INTB INTC INTD
//	0,   1,   2,   3, // slot #0
//	1,   2,   3,   0, // slot #1 
//	2,   3,   0,   1, // slot #2 
//	3,   2,   1,   0, // slot #3
//};

// これはなんだろう？
static void setRAM_D000(UINT8 dat){
	//UINT8 dat = *((UINT8*)(pcidev.devices[0].cfgreg8 + 0x64));
	UINT32	work;
	work = CPU_RAM_D000 & 0x03ff;
	if (dat & 0x10) {
		work |= 0x0400;
	}
	if (dat & 0x20) {
		work |= 0x0800;
	}
	if (dat & 0x80) {
		work |= 0xf000;
	}
	CPU_RAM_D000 = (UINT16)work;
}


void pcidev_pcmc_cfgreg_w(UINT32 devNumber, UINT8 funcNumber, UINT8 cfgregOffset, UINT8 sizeinbytes, UINT32 value){

}

static void IOOUTCALL pci_o0cf8(UINT port, REG8 dat) {

	pc98->io->pcidev.reg_cse = dat & 0xfe;
}
static void IOOUTCALL pci_o0cf9(UINT port, REG8 dat) {
	
	pc98->io->pcidev.reg_trc = dat;
}
static void IOOUTCALL pci_o0cfa(UINT port, REG8 dat) {
	
	pc98->io->pcidev.reg_fwd = dat;
}
static void IOOUTCALL pci_o0cfb(UINT port, REG8 dat) {
	
	pc98->io->pcidev.reg_cms = dat;
}

static REG8 IOINPCALL pci_i0cf8(UINT port) {

	return pc98->io->pcidev.reg_cse;
}
static REG8 IOINPCALL pci_i0cf9(UINT port) {
	
	return pc98->io->pcidev.reg_trc;
}
static REG8 IOINPCALL pci_i0cfa(UINT port) {
	
	return pc98->io->pcidev.reg_fwd;
}
static REG8 IOINPCALL pci_i0cfb(UINT port) {
	
	return pc98->io->pcidev.reg_cms;
}

void IOOUTCALL pcidev_w8_0xcfc(UINT port, UINT8 value) {
	
	if (pc98->io->pcidev.reg32_caddr & 0x80000000) {
		//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
			// Configuration Mechanism #1 Type0,1
			UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
			UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
			UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
			UINT8 cfgregOffset = ((pc98->io->pcidev.reg32_caddr >> 0) & 0xff) + (port-0xcfc);
			if(!pc98->io->pcidev.enable && idselSelect!=0) return;
			if(busNumber==0){
				if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
					UINT32 mask = GETCFGREG_B(pc98->io->pcidev.devices[idselSelect].cfgreg8rom, cfgregOffset);
					SETCFGREG_B_MASK(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset, value, mask);
					if(pc98->io->pciWrite[idselSelect]){
						(*pc98->io->pciWrite[idselSelect])(idselSelect, funcNumber, cfgregOffset, 1, value);
					}
				}
			}
			if(idselSelect==0 && cfgregOffset==0x64) setRAM_D000(value);
		//}else{ 
		//	// Configuration Mechanism #1 Type1
		//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
		//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
		//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
		//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
		//}
	}
}
void IOOUTCALL pcidev_w16_0xcfc(UINT port, UINT16 value) {
	
	if (pc98->io->pcidev.reg32_caddr & 0x80000000) {
		//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
			// Configuration Mechanism #1 Type0,1
			UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
			UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
			UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
			UINT8 cfgregOffset = ((pc98->io->pcidev.reg32_caddr >> 0) & 0xff) + (port-0xcfc);
			if(!pc98->io->pcidev.enable && idselSelect!=0) return;
			if(busNumber==0){
				if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
					UINT32 mask = GETCFGREG_W(pc98->io->pcidev.devices[idselSelect].cfgreg8rom, cfgregOffset);
					SETCFGREG_W_MASK(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset, value, mask);
					if(pc98->io->pciWrite[idselSelect]){
						(*pc98->io->pciWrite[idselSelect])(idselSelect, funcNumber, cfgregOffset, 2, value);
					}
				}
			}
			if(idselSelect==0 && cfgregOffset==0x64){
				//setRAM_D000((value >> 0) & 0xff);
				setRAM_D000((value >> 8) & 0xff);
			}
		//}else{ 
		//	// Configuration Mechanism #1 Type1
		//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
		//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
		//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
		//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
		//}
	}
}
void IOOUTCALL pcidev_w32(UINT port, UINT32 value) {
	
	if(port==0xcf8){
		pc98->io->pcidev.reg32_caddr = value;
	}else{
		if (pc98->io->pcidev.reg32_caddr & 0x80000000) {
			//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
				// Configuration Mechanism #1 Type0,1
				UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
				UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
				UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
				UINT8 cfgregOffset = (pc98->io->pcidev.reg32_caddr >> 0) & 0xff;
				if(!pc98->io->pcidev.enable && idselSelect!=0) return;
				if(busNumber==0){
					if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
						UINT32 mask = GETCFGREG_D(pc98->io->pcidev.devices[idselSelect].cfgreg8rom, cfgregOffset);
						SETCFGREG_D_MASK(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset, value, mask);
						if(pc98->io->pciWrite[idselSelect]){
							(*pc98->io->pciWrite[idselSelect])(idselSelect, funcNumber, cfgregOffset, 4, value);
						}
					}
				}
				if(idselSelect==0 && cfgregOffset==0x64){
					//setRAM_D000((value >> 0) & 0xff);
					//setRAM_D000((value >> 8) & 0xff);
					//setRAM_D000((value >> 16) & 0xff);
					setRAM_D000((value >> 24) & 0xff);
				}
			//}else{ 
			//	// Configuration Mechanism #1 Type1
			//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
			//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
			//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
			//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
			//}
		}
	}
}

UINT8 IOOUTCALL pcidev_r8_0xcfc(UINT port) {
	
	//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
		// Configuration Mechanism #1 Type0,1
		UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
		UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
		UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
		UINT8 cfgregOffset = ((pc98->io->pcidev.reg32_caddr >> 0) & 0xff) + (port-0xcfc);
		if(!pc98->io->pcidev.enable && idselSelect!=0) return 0xff;
		if(busNumber==0){
			if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
				return GETCFGREG_B(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset);
			}
		}
	//}else{ 
	//	// Configuration Mechanism #1 Type1
	//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
	//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
	//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
	//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
	//}
	return 0xff;
}
UINT16 IOOUTCALL pcidev_r16_0xcfc(UINT port) {
	
	//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
		// Configuration Mechanism #1 Type0,1
		UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
		UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
		UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
		UINT8 cfgregOffset = ((pc98->io->pcidev.reg32_caddr >> 0) & 0xff) + (port-0xcfc);
		if(!pc98->io->pcidev.enable && idselSelect!=0) return 0xffff;
		if(busNumber==0){
			if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
				return GETCFGREG_W(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset);
			}
		}
	//}else{ 
	//	// Configuration Mechanism #1 Type1
	//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
	//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
	//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
	//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
	//}
	return 0xffff;
}
UINT32 IOOUTCALL pcidev_r32(UINT port) {
	
	if(port==0xcf8){
		return pc98->io->pcidev.reg32_caddr;
	}else{
		//if((pcidev.reg32_caddr & 0x00ff0000) == 0){ 
			// Configuration Mechanism #1 Type0,1
			UINT8 busNumber = (pc98->io->pcidev.reg32_caddr >> 16) & 0xff;
			UINT8 idselSelect = (pc98->io->pcidev.reg32_caddr >> 11) & 0x1f;
			UINT8 funcNumber = (pc98->io->pcidev.reg32_caddr >> 8) & 0x7;
			UINT8 cfgregOffset = (pc98->io->pcidev.reg32_caddr >> 0) & 0xff;
			if(!pc98->io->pcidev.enable && idselSelect!=0) return 0xffffffff;
			if(busNumber==0){
				if(pc98->io->pcidev.devices[idselSelect].enable/* && funcNumber==0*/){
					return GETCFGREG_D(pc98->io->pcidev.devices[idselSelect].cfgreg8, cfgregOffset);
				}
			}
		//}else{ 
		//	// Configuration Mechanism #1 Type1
		//	UINT8 busNumber = (pcidev.reg32_caddr >> 16) & 0xff;
		//	UINT8 devNumber = (pcidev.reg32_caddr >> 11) & 0x1f;
		//	UINT8 funcNumber = (pcidev.reg32_caddr >> 8) & 0x7;
		//	UINT8 cfgregOffset = (pcidev.reg32_caddr >> 0) & 0xff;
		//}
	}
	return 0xffffffff;
}

static void IOOUTCALL pci_o063c(UINT port, REG8 dat) {

	//// とりあえずバンク切り替えらしきが出来るように･･･（手抜きなので頻繁に切り替えられると困る）
	switch(dat & 0x3) {
		case 0x1:
			if((pc98->io->pcidev.membankd8 & 0x3) != 0x01){
				memcpy(pc98->io->pcidev.biosromtmp, pc98->ram + 0x0d8000, 0x8000);
				memcpy(pc98->ram + 0x0d8000, pc98->io->pcidev.biosrom, 0x8000);
			}
			break;

		case 0x2:
		case 0x3:
		case 0x0:
		default:
			if((pc98->io->pcidev.membankd8 & 0x3) == 0x01){
				memcpy(pc98->io->pcidev.biosrom, pc98->ram + 0x0d8000, 0x8000);
				memcpy(pc98->ram + 0x0d8000, pc98->io->pcidev.biosromtmp, 0x8000);
			}
			break;
	}
	pc98->io->pcidev.membankd8 = dat;
	(void)port;
}
static REG8 IOINPCALL pci_i063c(UINT port) {

	return pc98->io->pcidev.membankd8;
}

// 謎のI/Oポート
static void IOOUTCALL pci_o18f0(UINT port, REG8 dat) {

	pc98->io->pcidev.unkreg_bank1 = dat;
	pc98->io->pcidev.unkreg_bank2 = 0;
	(void)port;
}
static REG8 IOINPCALL pci_i18f0(UINT port) {

	return pc98->io->pcidev.unkreg_bank1;
}
static void IOOUTCALL pci_o18f2(UINT port, REG8 dat) {
	
    pc98->io->pcidev.unkreg[(pc98->io->pcidev.unkreg_bank2++) & 3][pc98->io->pcidev.unkreg_bank1] = dat;
	(void)port;
}
static REG8 IOINPCALL pci_i18f2(UINT port) {

	return pc98->io->pcidev.unkreg[(pc98->io->pcidev.unkreg_bank2++) & 3][pc98->io->pcidev.unkreg_bank1];
}

void pcidev_basereset() {
	OEMCHAR	path[MAX_PATH];
	FILEH	fh;
	OEMCHAR tmpbiosname[16];
	
	// 実機PCI BIOSがあれば配置
	_tcscpy(pc98->io->pcidev.biosname, OEMTEXT(""));
	_tcscpy(tmpbiosname, OEMTEXT("pci.rom"));
	getbiospath(path, tmpbiosname, NELEMENTS(path));
	fh = file_open_rb(path);
	if (fh == FILEH_INVALID) {
		_tcscpy(tmpbiosname, OEMTEXT("bank0.bin"));
		getbiospath(path, tmpbiosname, NELEMENTS(path));
		fh = file_open_rb(path);
	}
	if (fh != FILEH_INVALID) {
		// PCI BIOS
		if (file_read(fh, pc98->io->pcidev.biosrom, 0x8000) == 0x8000) {
			TRACEOUT(("load pci.rom"));
			_tcscpy(pc98->io->pcidev.biosname, tmpbiosname);
		}else{
			TRACEOUT(("use simulate pci.rom"));
		}
		file_close(fh);
	}else{
		TRACEOUT(("use simulate pci.rom"));
	}
	
	// レジスタ初期化
	pc98->io->pcidev.reg_cse = 0;
	pc98->io->pcidev.reg_trc = 0;
	pc98->io->pcidev.reg_fwd = 0;
	pc98->io->pcidev.reg_cms = 0x80; // Configuration Mechanism #1 Enable
}

void pcidev_reset(const NP2CFG *pConfig) {

	int i;
	int devid = pcidev_pcmc_deviceid;
	
	ZeroMemory(&pc98->io->pcidev, sizeof(pc98->io->pcidev));

	pc98->io->pcidev.enable = pc98->system->config.usepci;
	pc98->io->pcidev.usebios32 = pc98->system->config.pci_bios32;
	
	pc98->io->pcidev.membankd8 = 0xFE; // IDE bank にしておく
	
	pcidev_basereset();
	
	memset(pc98->io->pcidev.devices, 0xff, sizeof(_PCIDEVICE)*PCI_DEVICES_MAX);

	for(i=0;i<PCI_DEVICES_MAX;i++){
		pc98->io->pcidev.devices[i].enable = 0; // デバイス有効フラグ
		pc98->io->pcidev.devices[i].reserved = 0;
		pc98->io->pciWrite[i] = NULL; // Configuration register書き込み時に呼ばれる
		pc98->io->pcidev.devices[i].slot = 0; // PCIスロット番号（0はオンボード）
	}

	if(pc98->io->pcidev.enable){
		ZeroMemory(pc98->io->pcidev.devices+devid, sizeof(_PCIDEVICE));
		pc98->io->pcidev.devices[devid].enable = 1;
		pc98->io->pcidev.devices[devid].skipirqtbl = 1;
		pc98->io->pciWrite[devid] = &pcidev_pcmc_cfgreg_w;
		if(pc98->system->config.pci_pcmc == PCI_PCMC_82441FX){
			// i82441FX
			pc98->io->pcidev.devices[devid].header.vendorID = 0x8086;
			pc98->io->pcidev.devices[devid].header.deviceID = 0x1237;
		}else if(pc98->system->config.pci_pcmc == PCI_PCMC_WILDCAT){
			// VLSI Wildcat
			pc98->io->pcidev.devices[devid].header.vendorID = 0x1004;
			pc98->io->pcidev.devices[devid].header.deviceID = 0x0007;
		}else{
			// i82434LX
			pc98->io->pcidev.devices[devid].header.vendorID = 0x8086;
			pc98->io->pcidev.devices[devid].header.deviceID = 0x04A3;
		}
		pc98->io->pcidev.devices[devid].header.command = 0x0006;//0x0006;//0x0106;//0x0006;
		pc98->io->pcidev.devices[devid].header.status = 0x0200;//0x0200;//0x2280;//0x0400;
		pc98->io->pcidev.devices[devid].header.revisionID = 0x02;//0x03;
		pc98->io->pcidev.devices[devid].header.classcode[0] = 0x00; // レジスタレベルプログラミングインタフェース
		pc98->io->pcidev.devices[devid].header.classcode[1] = 0x00; // サブクラスコード
		pc98->io->pcidev.devices[devid].header.classcode[2] = 0x06; // ベースクラスコード
		pc98->io->pcidev.devices[devid].header.cachelinesize = 0;
		pc98->io->pcidev.devices[devid].header.latencytimer = 0x00;
		pc98->io->pcidev.devices[devid].header.headertype = 0;
		pc98->io->pcidev.devices[devid].header.BIST = 0x00;
		pc98->io->pcidev.devices[devid].header.interruptline = 0x00;
		pc98->io->pcidev.devices[devid].header.interruptpin = 0x01;
		pc98->io->pcidev.devices[devid].header.subsysID = 0x00;
		pc98->io->pcidev.devices[devid].header.subsysventorID = 0x00;
		pc98->io->pcidev.devices[devid].cfgreg8[0x50] = 0x00; // ホストCPU選択(HCS)
		pc98->io->pcidev.devices[devid].cfgreg8[0x51] = 0x01; // デターボ周波数制御(DFC)
		pc98->io->pcidev.devices[devid].cfgreg8[0x52] = 0x01; // 2次キャッシュ制御(SCC)
		pc98->io->pcidev.devices[devid].cfgreg8[0x53] = 0x00; // ホスト読取り／書込みバッファ制御(HBC)
		pc98->io->pcidev.devices[devid].cfgreg8[0x54] = 0x00; // PCI読取り／書込みバッファ制御(PBC)
		pc98->io->pcidev.devices[devid].cfgreg8[0x55] = 0x00; // 2次キャッシュ制御拡張レジスタ(SCCE)
		pc98->io->pcidev.devices[devid].cfgreg8[0x57] = 0x01; // DRAM制御
		pc98->io->pcidev.devices[devid].cfgreg8[0x58] = 0x00; // DRAMタイミング(DT)
		pc98->io->pcidev.devices[devid].cfgreg8[0x59] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5a] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5b] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5c] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5d] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5e] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x5f] = 0x00; // プログラム可能属性マップ(PAM)
		pc98->io->pcidev.devices[devid].cfgreg8[0x60] = 0x10; // DRAMロー境界レジスタ(DRB) ROW#0 
		pc98->io->pcidev.devices[devid].cfgreg8[0x61] = 0x20; // ROW#0,#1
		pc98->io->pcidev.devices[devid].cfgreg8[0x62] = 0x20; // ROW#0〜2
		pc98->io->pcidev.devices[devid].cfgreg8[0x63] = 0x20; // ROW#0〜3
		pc98->io->pcidev.devices[devid].cfgreg8[0x64] = 0x20; // ????? pcidev.devices[0].cfgreg8[0x63]; // ROW#0〜4
		pc98->io->pcidev.devices[devid].cfgreg8[0x65] = 0x20; // ????? pcidev.devices[0].cfgreg8[0x65]; // ROW#0〜5
		pc98->io->pcidev.devices[devid].cfgreg8[0x70] = 0x00; // エラーコマンド(ERRCMD)
		pc98->io->pcidev.devices[devid].cfgreg8[0x71] = 0x00; // エラーステータス(ERRSTS)
		pc98->io->pcidev.devices[devid].cfgreg8[0x72] = 0x00; // SMRAM空間制御(SMRS)
		SETCFGREG_W(pc98->io->pcidev.devices[devid].cfgreg8, 0x78, 0x0000); // メモリ空間ギャップ(MSG)
		SETCFGREG_D(pc98->io->pcidev.devices[devid].cfgreg8, 0x7C, 0x00000000); // フレームバッファ領域(FBR)

		// ROM領域設定
		pc98->io->pcidev.devices[devid].headerrom.vendorID = 0xffff;
		pc98->io->pcidev.devices[devid].headerrom.deviceID = 0xffff;
		pc98->io->pcidev.devices[devid].headerrom.status = 0xffff;
		pc98->io->pcidev.devices[devid].headerrom.revisionID = 0xff;
		pc98->io->pcidev.devices[devid].headerrom.classcode[0] = 0xff;
		pc98->io->pcidev.devices[devid].headerrom.classcode[1] = 0xff;
		pc98->io->pcidev.devices[devid].headerrom.classcode[2] = 0xff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[0] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[1] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[2] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[3] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[4] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.baseaddrregs[5] = 0xffffffff;
		pc98->io->pcidev.devices[devid].headerrom.expROMbaseaddr = 0xffffffff;
	
		// PCI PC-9821標準デバイスreset
		pcidev_cbusbridge_reset(pConfig);
		pcidev_98graphbridge_reset(pConfig);
		
		// BIOS32 Entry Pointの位置未確定
		pc98->io->pcidev.bios32entrypoint = 0;

		TRACEOUT(("PCI: Peripheral Component Interconnect Enabled"));
	}
	
	(void)pConfig;
}

void pcidev_bind(void) {
	
	UINT	i, j;
	int	emptyflag;

	//for (i=0x0cfc; i<0x0d00; i++) {
	//	iocore_attachout(i, pci_o04);
	//	iocore_attachinp(i, pci_i04);
	//}
	// PCI I/Oポート割り当て
	iocore_attachout(0xcf8, pci_o0cf8);
	iocore_attachout(0xcf9, pci_o0cf9);
	iocore_attachout(0xcfa, pci_o0cfa);
	iocore_attachout(0xcfb, pci_o0cfb);
	iocore_attachinp(0xcf8, pci_i0cf8);
	iocore_attachinp(0xcf9, pci_i0cf9);
	iocore_attachinp(0xcfa, pci_i0cfa);
	iocore_attachinp(0xcfb, pci_i0cfb);
	
	for (i=0; i<4; i++) {
		iocore_attachout(0xcfc+i, pcidev_w8_0xcfc);
		iocore_attachinp(0xcfc+i, pcidev_r8_0xcfc);
	}
	
	// バンク切り替え
	//iocore_attachout(0x63c, pci_o063c);
	//iocore_attachinp(0x63c, pci_i063c);
	
	//iocore_attachout(0x18f0, pci_o18f0);
	//iocore_attachout(0x18f2, pci_o18f2);
	//iocore_attachinp(0x18f0, pci_i18f0);
	//iocore_attachinp(0x18f2, pci_i18f2);
	memset(pc98->io->pcidev.unkreg, 0, sizeof(pc98->io->pcidev.unkreg));
    pc98->io->pcidev.unkreg_bank1 = pc98->io->pcidev.unkreg_bank2 = 0;
	
	if(pc98->io->pcidev.enable){
		// 関数アドレス入れ直し（ステートセーブ用）
		pc98->io->pciWrite[pcidev_pcmc_deviceid] = &pcidev_pcmc_cfgreg_w;

		// PCI PC-9821標準デバイスbind
		pcidev_cbusbridge_bind();
		pcidev_98graphbridge_bind();
		
		if(pc98->io->pcidev.usebios32){
			if(pc98->io->pcidev.bios32entrypoint==0){
				// BIOS32 Entry Pointが位置未確定ならBIOS32 Entry Pointを置く
				// XXX: 多分この辺なら空いてるだろーということで･･･
				pc98->io->pcidev.bios32entrypoint = 0x000fffe0;
				emptyflag = 1;
				// 2byte分空いてるかチェック（0だからといって空いてるとは限らないけど･･･）
				for(j=0;j<2;j++){
					if(pc98->ram[pc98->io->pcidev.bios32entrypoint+j] != 0x00){
						emptyflag = 0;
					}
				}
				if(emptyflag){
					// 猫BIOSで乗っ取るためにNOPを置いてすぐにRET
					pc98->ram[pc98->io->pcidev.bios32entrypoint] = 0x90;
					pc98->ram[pc98->io->pcidev.bios32entrypoint+1] = 0xCB;
				}else{
					pc98->io->pcidev.bios32entrypoint = 0;
				}
			}
		}
		// BIOS32 Service Directoryとルーティングテーブルを生成
		pcidev_updateBIOS32data();
		pcidev_updateRoutingTable();
	}
}
void pcidev_updateRoutingTable(){
	UINT16 i;
	UINT16 allpciirq = (1<<12)|(1<<6)|(1<<5)|(1<<3);
	
	ZeroMemory(pc98->io->pcidev.biosdata.data, sizeof(pc98->io->pcidev.biosdata.data));

	// PCI IRQ ルーティングテーブルを生成する
	pc98->io->pcidev.biosdata.datacount = 0;
	pc98->io->pcidev.allirqbitmap = 0;
	for(i=1;i<PCI_DEVICES_MAX;i++){ // 0は除く
		if(pc98->io->pcidev.devices[i].enable && !pc98->io->pcidev.devices[i].skipirqtbl){
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].busnumber = 0; // バス番号
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].devicenumber = (i << 3); // デバイス番号
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intA = (pc98->io->pcidev.devices[i].header.interruptpin == 1 ? pc98->io->pcidev.devices[i].header.interruptline : 0); // このデバイスのINT#A(PCI仕様上はデバイス毎に独立)の接続先。0=接続無し, 1=PIRQ#0, 2=PIRQ#1, 3=PIRQ#2, 4=PIRQ#3, 5以上:その他接続（同じ番号同士が接続）
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intA = allpciirq; // このデバイスのINT#Aで使用できるIRQ(PIRQではない)のマップ。bit0=IRQ0, bit1=IRQ1, ... , bit15=IRQ15に対応 
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intB = (pc98->io->pcidev.devices[i].header.interruptpin == 2 ? pc98->io->pcidev.devices[i].header.interruptline : 0); // このデバイスのINT#B(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intB = allpciirq; // このデバイスのINT#Bで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intC = (pc98->io->pcidev.devices[i].header.interruptpin == 3 ? pc98->io->pcidev.devices[i].header.interruptline : 0); // このデバイスのINT#C(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intC = allpciirq; // このデバイスのINT#Cで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intD = (pc98->io->pcidev.devices[i].header.interruptpin == 4 ? pc98->io->pcidev.devices[i].header.interruptline : 0); // このデバイスのINT#D(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intD = allpciirq; // このデバイスのINT#Dで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].slot = pc98->io->pcidev.devices[i].slot; // PCIスロット番号（0はオンボード）
			pc98->io->pcidev.allirqbitmap |= 
				pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intA | 
				pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intB |
				pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intC |
				pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intD; // PCIで使用できる全IRQのマップ？ bit0=IRQ0, bit1=IRQ1, ... , bit15=IRQ15に対応 
			pc98->io->pcidev.biosdata.datacount++;
		}else if(i==12 || i==13 || i==14 || i==15){
			// 12, 13, 14, 15はPCIスロットとする
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].busnumber = 0; // バス番号
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].devicenumber = (i << 3); // デバイス番号
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intA = ((i-12) & 0x3)+1; // このデバイスのINT#A(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intA = allpciirq; // このデバイスのINT#Aで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intB = ((i-12+1) & 0x3)+1; // このデバイスのINT#B(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intB = allpciirq; // このデバイスのINT#Bで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intC = ((i-12+2) & 0x3)+1; // このデバイスのINT#C(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intC = allpciirq; // このデバイスのINT#Cで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].link4intD = ((i-12+3) & 0x3)+1; // このデバイスのINT#D(PCI仕様上はデバイス毎に独立)の接続先。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].irqmap4intD = allpciirq; // このデバイスのINT#Dで使用できるIRQ(PIRQではない)のマップ。
			pc98->io->pcidev.biosdata.data[pc98->io->pcidev.biosdata.datacount].slot = (i-12)+1; // PCIスロット番号（0はオンボード）
			pc98->io->pcidev.biosdata.datacount++;
		}
	}
}

void pcidev_updateBIOS32data(){
	UINT16 j;
	UINT8 checksum;
	UINT8 pcibios_BIOS32SD[16] = {0x5F, 0x33, 0x32, 0x5F, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x01, 0x0, 0x00, 0x00, 0x00, 0x00, 0x00};

	/*
	 BIOS32 Service Directory (16byte)

	 ofs=0 4byte シグネチャ("_32_")
	 ofs=4 4byte BIOS32 Entry Pointの32bitアドレス
	 ofs=8 1byte リビジョン番号（0をセットする）
	 ofs=9 1byte BIOS32 Service Directoryのサイズ（16byte単位）。1を指定する
	 ofs=A 1byte BIOS32 Service Directory全体のチェックサム（全バイトの和が0になるようにする）
	 ofs=B 5byte 予約（0にする）
	*/
	
	// BIOS32 Service Directoryをメモリに書き込む
	if(pc98->io->pcidev.bios32svcdir != 0){
		if(pc98->io->pcidev.bios32entrypoint!=0 && pc98->io->pcidev.usebios32){
			// アドレスをセット
			CopyMemory(pcibios_BIOS32SD + 4, &pc98->io->pcidev.bios32entrypoint, 4);
	
			// サイズをセット
			pcibios_BIOS32SD[9] = 1;
		
			// チェックサムを計算
			checksum = 0;
			pcibios_BIOS32SD[10] = 0;
			for(j=0;j<16;j++){
				checksum += pcibios_BIOS32SD[j];
			}
			pcibios_BIOS32SD[10] = (UINT8)(0x100 - checksum);
		
			// メモリに書き込む
			CopyMemory(pc98->ram + pc98->io->pcidev.bios32svcdir, pcibios_BIOS32SD, sizeof(pcibios_BIOS32SD));
		}else{
			// BIOS32を潰す
			ZeroMemory(pc98->ram + pc98->io->pcidev.bios32svcdir, sizeof(pcibios_BIOS32SD));
		}
	}
}

#else

// とりあえず config #1 type0固定で…

static void pcidevset10(UINT32 addr, REG8 dat) {

	UINT32	work;

	switch(addr) {
		case 0x000064 + 3:
			pc98->io->pcidev.membankd0 = dat;
			work = CPU_RAM_D000 & 0x03ff;
			if (dat & 0x10) {
				work |= 0x0400;
			}
			if (dat & 0x20) {
				work |= 0x0800;
			}
			if (dat & 0x80) {
				work |= 0xf000;
			}
			CPU_RAM_D000 = (UINT16)work;
			break;
	}
}

static REG8 pcidevget10(UINT32 addr) {

	switch(addr) {
		case 0x000064 + 3:
			return(pc98->io->pcidev.membankd0);
	}
	return(0xff);
}


// ----

static void IOOUTCALL pci_o04(UINT port, REG8 dat) {

	UINT32	addr;

	if (pc98->io->pcidev.base & 0x80000000) {
		addr = pc98->io->pcidev.base & 0x00fffffc;
		addr += port & 3;
		pcidevset10(addr, dat);
	}
}

static REG8 IOINPCALL pci_i04(UINT port) {

	UINT32	addr;

	if (pc98->io->pcidev.base & 0x80000000) {
		addr = pc98->io->pcidev.base & 0x00fffffc;
		addr += port & 3;
		return(pcidevget10(addr));
	}
	else {
		return(0xff);
	}
}

void IOOUTCALL pcidev_w32(UINT port, UINT32 value) {

	UINT32	addr;

	if (!(port & 4)) {
		pc98->io->pcidev.base = value;
	}
	else {
		if (pc98->io->pcidev.base & 0x80000000) {
			addr = pc98->io->pcidev.base & 0x00fffffc;
			pcidevset10(addr + 0, (UINT8)(value >> 0));
			pcidevset10(addr + 1, (UINT8)(value >> 8));
			pcidevset10(addr + 2, (UINT8)(value >> 16));
			pcidevset10(addr + 3, (UINT8)(value >> 24));
		}
	}
}

UINT32 IOOUTCALL pcidev_r32(UINT port) {

	UINT32	ret;
	UINT32	addr;

	ret = (UINT32)-1;
	if (!(port & 4)) {
		ret = pc98->io->pcidev.base;
	}
	else {
		if (pc98->io->pcidev.base & 0x80000000) {
			addr = pc98->io->pcidev.base & 0x00fffffc;
			ret = pcidevget10(addr + 0);
			ret |= (pcidevget10(addr + 1) << 8);
			ret |= (pcidevget10(addr + 2) << 16);
			ret |= (pcidevget10(addr + 3) << 24);
		}
	}
	return(ret);
}

void pcidev_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pc98->io->pcidev, sizeof(pc98->io->pcidev));

	(void)pConfig;
}

void pcidev_bind(void) {

	UINT	i;

	for (i=0x0cfc; i<0x0d00; i++) {
		iocore_attachout(i, pci_o04);
		iocore_attachinp(i, pci_i04);
	}
}
#endif
#endif

