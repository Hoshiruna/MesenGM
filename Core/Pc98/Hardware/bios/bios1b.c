#include <compiler.h>
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <bios/bios.h>
#include <bios/biosmem.h>
#include <bios/sxsibios.h>
#include <cbus/ideio.h>
#include <cbus/scsicmd.h>
#include <diskimage/fddfile.h>
#include <fdd/fdd_mtr.h>
#include <fdd/sxsi.h>

enum { CACHE_TABLES = 4, CACHE_BUFFER = 32768 };


// ---- FDD

static BRESULT setfdcmode(REG8 drv, REG8 type, REG8 rpm) {

  if (drv >= 4) {
    return (FAILURE);
  }
  if ((rpm) && (!pc98->io->fdc.support144)) {
    return (FAILURE);
  }
  if ((pc98->io->fdc.chgreg ^ type) & 1) {
    return (FAILURE);
  }
  pc98->io->fdc.chgreg = type;
  pc98->io->fdc.rpm[drv] = rpm;
  if (type & 2) {
    CTRL_FDMEDIA = DISKTYPE_2HD;
  } else {
    CTRL_FDMEDIA = DISKTYPE_2DD;
  }
  return (SUCCESS);
}

void fddbios_equip(REG8 type, BOOL clear) {

  REG16 diskequip;

  diskequip = GETBIOSMEM16(MEMW_DISK_EQUIP);
  if (clear) {
    diskequip &= 0x0f00;
  }
  if (type & 1) {
    diskequip &= 0xfff0;
    diskequip |= (pc98->io->fdc.equip & 0x0f);
  } else {
    diskequip &= 0x0fff;
    diskequip |= (pc98->io->fdc.equip & 0x0f) << 12;
  }
  SETBIOSMEM16(MEMW_DISK_EQUIP, diskequip);
}

static void biosfd_setchrn(void) {

  pc98->io->fdc.C = CPU_CL;
  pc98->io->fdc.H = CPU_DH;
  pc98->io->fdc.R = CPU_DL;
  pc98->io->fdc.N = CPU_CH;
}

#if 0
static void biosfd_resultout(UINT32 result) {

	UINT8	*ptr;

	ptr = pc98->ram + 0x00564 + (pc98->io->fdc.us*8);
	ptr[0] = (UINT8)(result & 0xff) | (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
	ptr[1] = (UINT8)(result >> 8);
	ptr[2] = (UINT8)(result >> 16);
	ptr[3] = pc98->io->fdc.C;
	ptr[4] = pc98->io->fdc.H;
	ptr[5] = pc98->io->fdc.R;
	ptr[6] = pc98->io->fdc.N;
	ptr[7] = pc98->io->fdc.ncn;
}
#endif

static BRESULT biosfd_seek(REG8 track, BOOL ndensity) {

  if (ndensity) {
    if (track < 42) {
      track <<= 1;
    } else {
      track = 42 * 2;
    }
  }
  pc98->io->fdc.ncn = track;
  if (fdd_seek()) {
    return (FAILURE);
  }
  return (SUCCESS);
}

static UINT16 fdfmt_biospara(REG8 type, REG8 rpm, REG8 fmt) {

  UINT seg;
  UINT off;
  UINT16 n;

  n = pc98->io->fdc.N;
  if (n >= 4) {
    n = 3;
  }
  if (type & 2) {
    seg = GETBIOSMEM16(MEMW_F2HD_P_SEG);
    off = GETBIOSMEM16(MEMW_F2HD_P_OFF);
  } else {
    seg = GETBIOSMEM16(MEMW_F2DD_P_SEG);
    off = GETBIOSMEM16(MEMW_F2DD_P_OFF);
  }
  if (rpm) {
    off = 0x2361; // see bios.cpp
  }
  off += pc98->io->fdc.us * 2;
  off = MEMR_READ16(seg, off);
  off += n * 8;
  if (!(CPU_AH & 0x40)) {
    off += 4;
  }
  if (fmt) {
    off += 2;
  }
  return (MEMR_READ16(seg, off));
}

enum {
  FDCBIOS_NORESULT,
  FDCBIOS_SUCCESS,
  FDCBIOS_SEEKSUCCESS,
  FDCBIOS_ERROR,
  FDCBIOS_SEEKERROR,
  FDCBIOS_READERROR,
  FDCBIOS_WRITEERROR,
  FDCBIOS_NONREADY,
  FDCBIOS_WRITEPROTECT
};

static void fdd_int(int result) {

  if (result == FDCBIOS_NORESULT) {
    return;
  }
  switch (CPU_AH & 0x0f) {
  case 0x00: // シーク
  case 0x01: // ベリファイ
  case 0x02: // 診断の為の読み込み
  case 0x05: // データの書き込み
  case 0x06: // データの読み込み
             //		case 0x07:
             //// シリンダ０へシーク
  case 0x0a: // READ ID
  case 0x0d: // フォーマット
    break;

  default:
    return;
  }
  //	kaiD
  if (fdd_fdcresult() == FALSE) {
    pc98->io->fdc.stat[pc98->io->fdc.us] = (pc98->io->fdc.hd << 2) | pc98->io->fdc.us;
  }
  //
  switch (result) {
  case FDCBIOS_SUCCESS:
    fdcsend_success7();
    break;

  case FDCBIOS_SEEKSUCCESS:
  case FDCBIOS_SEEKERROR:
    pc98->io->fdc.stat[pc98->io->fdc.us] |= FDCRLT_SE;
    fdc_interrupt();
    pc98->io->fdc.event = FDCEVENT_NEUTRAL;
    pc98->io->fdc.status = FDCSTAT_RQM;
    break;

  case FDCBIOS_READERROR:
    pc98->io->fdc.stat[pc98->io->fdc.us] |= FDCRLT_IC0 | FDCRLT_ND;
    fdcsend_error7();
    break;

  case FDCBIOS_WRITEERROR:
    pc98->io->fdc.stat[pc98->io->fdc.us] |= FDCRLT_IC0 | FDCRLT_EN;
    fdcsend_error7();
    break;

  case FDCBIOS_NONREADY:
    pc98->io->fdc.stat[pc98->io->fdc.us] |= FDCRLT_IC0 | FDCRLT_NR;
    fdcsend_error7();
    break;

  case FDCBIOS_WRITEPROTECT:
    pc98->io->fdc.stat[pc98->io->fdc.us] |= FDCRLT_IC0 | FDCRLT_NW;
    fdcsend_error7();
    break;

  default:
    return;
  }
  if (pc98->io->fdc.chgreg & 1) {
    pc98->ram[MEMB_DISK_INTL] &= ~(0x01 << pc98->io->fdc.us);
  } else {
    pc98->ram[MEMB_DISK_INTH] &= ~(0x10 << pc98->io->fdc.us);
  }
  CPU_IP = BIOSOFST_WAIT;
}

#if 1
static struct {
  BOOL flg;
  UINT16 cx;
  UINT16 dx;
  UINT pos;
  //	UINT	cnt;
} b0p;

static void b0patch(void) {

  if ((!b0p.flg) || (b0p.cx != CPU_CX) || (b0p.dx != CPU_DX)) {
    b0p.flg = TRUE;
    b0p.pos = 0;
    b0p.cx = CPU_CX;
    b0p.dx = CPU_DX;
  } else {
    if (!b0p.pos) {
      UINT32 addr;
      UINT size;
      UINT cnt;
      REG8 c;
      REG8 cl;
      REG8 last;
      addr = CPU_BP;
      size = CPU_BX;
      cnt = 0;
      last = 0;
      while (size--) {
        c = MEMR_READ8(CPU_ES, addr++);
        cl = 0;
        do {
          REG8 now = c & 0x80;
          c <<= 1;
          b0p.pos++;
          if (now == last) {
            cnt++;
            if (cnt > 4) {
              break;
            }
          } else {
            cnt = 0;
            last = now;
          }
          cl++;
        } while (cl < 8);
        if (cnt > 4) {
          break;
        }
      }
    }
    if ((b0p.pos >> 3) < CPU_BX) {
      UINT addr;
      REG8 c;
      addr = CPU_BP + (b0p.pos >> 3);
      c = MEMR_READ8(CPU_ES, addr);
      c ^= (1 << (b0p.pos & 7));
      b0p.pos++;
      MEMR_WRITE8(CPU_ES, addr, c);
    }
  }
}

static void b0clr(void) { b0p.flg = FALSE; }
#endif

static REG8 fdd_operate(REG8 type, REG8 rpm, BOOL ndensity) {

  REG8 ret_ah = 0x60;
  UINT16 size;
  UINT16 pos;
  UINT16 accesssize;
  UINT16 secsize;
  UINT16 para;
  UINT8 s;
  UINT8 ID[4];
  UINT8 hd;
  int result = FDCBIOS_NORESULT;
  UINT32 addr;
  UINT8 mtr_c;
  UINT mtr_r;
  UINT fmode;

  mtr_c = pc98->io->fdc.ncn;
  mtr_r = 0;

  // とりあえずBIOSの時は無視する
  pc98->io->fdc.mf = 0xff;
#ifdef SUPPORT_KAI_IMAGES
	//	NFD r1だけBIOS経由のコマンド値を参照する
	if (pc98->floppy->fddfile[CPU_AL & 3].type == DISKTYPE_NFD &&
		pc98->floppy->fddfile[CPU_AL & 3].inf.nfd.revision) {
		pc98->floppy->fddbioscmd = (UINT8)(CPU_AH & 0x0f);
	}
#endif

  //	TRACE_("int 1Bh", CPU_AH);

  if (setfdcmode((REG8)(CPU_AL & 3), type, rpm) != SUCCESS) {
    return (0x40);
  }

  if ((CPU_AH & 0x0f) != 0x0a) {
    pc98->io->fdc.crcn = 0;
  }
  if ((CPU_AH & 0x0f) != 0x03) {
    if (type & 2) {
      if (pc98->io->pic.pi[1].imr & PIC_INT42) {
        return (0x40);
      }
    } else {
      if (pc98->io->pic.pi[1].imr & PIC_INT41) {
        return (0x40);
      }
    }
    if (pc98->io->fdc.us != (CPU_AL & 0x03)) {
      pc98->io->fdc.us = CPU_AL & 0x03;
      pc98->io->fdc.crcn = 0;
    }
    hd = ((CPU_DH) ^ (CPU_AL >> 2)) & 1;
    if (pc98->io->fdc.hd != hd) {
      pc98->io->fdc.hd = hd;
      pc98->io->fdc.crcn = 0;
    }
    if (!fdd_diskready(pc98->io->fdc.us)) {
      fdd_int(FDCBIOS_NONREADY);
      ret_ah = 0x60;
      if ((CPU_AX & 0x8f40) == 0x8400) {
        ret_ah |= 8; // 1MB/640KB両用ドライブ
        if ((CPU_AH & 0x40) && (pc98->io->fdc.support144)) {
          ret_ah |= 4; // 1.44対応ドライブ
        }
      }
      return (ret_ah);
    }
  }

  // モード選択
  // // ver0.78
  fmode = (type & 1) ? MEMB_F2HD_MODE : MEMB_F2DD_MODE;
  if (!(CPU_AL & 0x80)) {
    if (!(pc98->ram[fmode] & (0x10 << pc98->io->fdc.us))) {
      ndensity = TRUE;
    }
  }

  switch (CPU_AH & 0x0f) {
  case 0x00: // シーク
    if (CPU_AH & 0x10) {
      if (biosfd_seek(CPU_CL, ndensity) == SUCCESS) {
        result = FDCBIOS_SEEKSUCCESS;
      } else {
        result = FDCBIOS_SEEKERROR;
      }
    }
    ret_ah = 0x00;
    break;

  case 0x01: // ベリファイ
    if (CPU_AH & 0x10) {
      if (biosfd_seek(CPU_CL, ndensity) == SUCCESS) {
        result = FDCBIOS_SEEKSUCCESS;
      } else {
        ret_ah = 0xe0;
        result = FDCBIOS_SEEKERROR;
        break;
      }
    }
    biosfd_setchrn();
    para = fdfmt_biospara(type, rpm, 0);
    if (!para) {
      ret_ah = 0xd0;
      break;
    }
    if (pc98->io->fdc.N < 8) {
      secsize = 128 << pc98->io->fdc.N;
    } else {
      secsize = 128 << 8;
    }
    size = CPU_BX;
    while (size) {
				//	NFD r1以外は従来通りsecsize単位で処理する
				if (size > secsize) {
					accesssize = secsize;
				}
				else {
					accesssize = size;
				}
				if (fdd_read()) {
					break;
				}
#ifdef SUPPORT_KAI_IMAGES
				//	NFD r1特殊読み込みだけ実転送長を使用する
				if (pc98->floppy->fddfile[pc98->io->fdc.us].type == DISKTYPE_NFD &&
					pc98->floppy->fddfile[pc98->io->fdc.us].inf.nfd.revision) {
					if (pc98->io->fdc.bufcnt <= 0) {
						break;
					}
					accesssize = (pc98->io->fdc.bufcnt < size) ? (UINT16)pc98->io->fdc.bufcnt : size;
				}
#endif
      size -= accesssize;
      mtr_r += accesssize;
      if ((pc98->io->fdc.R++ == (UINT8)para) && (CPU_AH & 0x80) && (!pc98->io->fdc.hd)) {
        pc98->io->fdc.hd = 1;
        pc98->io->fdc.H = 1;
        pc98->io->fdc.R = 1;
        if (biosfd_seek(pc98->io->fdc.treg[pc98->io->fdc.us], 0) != SUCCESS) {
          break;
        }
      }
    }
    if (!size) {
      ret_ah = 0x00;
      result = FDCBIOS_SUCCESS;
    } else {
      ret_ah = 0xc0;
      result = FDCBIOS_READERROR;
    }
    break;

  case 0x03: // 初期化
    fddbios_equip(type, FALSE);
    ret_ah = 0x00;
    break;

  case 0x04: // センス
    ret_ah = 0x00;
    if (fdd_diskprotect(pc98->io->fdc.us)) {
      ret_ah = 0x10;
    }
    if (CPU_AL & 0x80) { // 2HD
      ret_ah |= 0x01;
    } else { // 2DD
      if (pc98->ram[fmode] & (0x01 << pc98->io->fdc.us)) {
        ret_ah |= 0x01;
      }
      if (pc98->ram[fmode] & (0x10 << pc98->io->fdc.us)) {
        ret_ah |= 0x04;
      }
    }
    if ((CPU_AX & 0x8f40) == 0x8400) {
      ret_ah |= 8; // 1MB/640KB両用ドライブ
      if ((CPU_AH & 0x40) && (pc98->io->fdc.support144)) {
        ret_ah |= 4; // 1.44対応ドライブ
      }
    }
    break;

  case 0x05: // データの書き込み
    if (CPU_AH & 0x10) {
      if (biosfd_seek(CPU_CL, ndensity) == SUCCESS) {
        result = FDCBIOS_SEEKSUCCESS;
      } else {
        ret_ah = 0xe0;
        result = FDCBIOS_SEEKERROR;
        break;
      }
    }
    biosfd_setchrn();
    para = fdfmt_biospara(type, rpm, 0);
    if (!para) {
      ret_ah = 0xd0;
      break;
    }
    if (fdd_diskprotect(pc98->io->fdc.us)) {
      ret_ah = 0x70;
      result = FDCBIOS_WRITEPROTECT;
      break;
    }
    if (pc98->io->fdc.N < 8) {
      secsize = 128 << pc98->io->fdc.N;
    } else {
      secsize = 128 << 8;
    }
    size = CPU_BX;
    addr = ES_BASE + CPU_BP;
    if ((addr & 0xffff) > ((addr + size - 1) & 0xffff)) {
      ret_ah = 0x20;
      result = FDCBIOS_WRITEERROR;
      break;
    }
    while (size) {
      if (size > secsize) {
        accesssize = secsize;
      } else {
        accesssize = size;
      }
      MEML_READS(addr, pc98->io->fdc.buf, accesssize);
      if (fdd_write()) {
        break;
      }
      addr += accesssize;
      size -= accesssize;
      mtr_r += accesssize;
      if ((pc98->io->fdc.R++ == (UINT8)para) && (CPU_AH & 0x80) && (!pc98->io->fdc.hd)) {
        pc98->io->fdc.hd = 1;
        pc98->io->fdc.H = 1;
        pc98->io->fdc.R = 1;
        if (biosfd_seek(pc98->io->fdc.treg[pc98->io->fdc.us], 0) != SUCCESS) {
          break;
        }
      }
    }
    if (!size) {
      ret_ah = 0x00;
      result = FDCBIOS_SUCCESS;
    } else {
      ret_ah = pc98->floppy->fddlasterror; // 0xc0
      result = FDCBIOS_WRITEERROR;
    }
    break;

  case 0x02: // 診断の為の読み込み
  case 0x06: // データの読み込み
    if (CPU_AH & 0x10) {
      if (biosfd_seek(CPU_CL, ndensity) == SUCCESS) {
        result = FDCBIOS_SEEKSUCCESS;
      } else {
        ret_ah = 0xe0;
        result = FDCBIOS_SEEKERROR;
        break;
      }
    }
    biosfd_setchrn();
    para = fdfmt_biospara(type, rpm, 0);
    if (!para) {
      ret_ah = 0xd0;
      break;
    }
#if 0
			if (pc98->io->fdc.R >= 0xf4) {
				ret_ah = 0xb0;
				break;
			}
#endif
    if (pc98->io->fdc.N < 8) {
      secsize = 128 << pc98->io->fdc.N;
    } else {
      secsize = 128 << 8;
    }
    size = CPU_BX;
    addr = ES_BASE + CPU_BP;
    if ((addr & 0xffff) > ((addr + size - 1) & 0xffff)) {
      ret_ah = 0x20;
      result = FDCBIOS_READERROR;
      break;
    }
    while (size) {
				//	D88/XDF/DCP/VFDD等は従来通りsecsize単位で処理する
				if (size > secsize) {
					accesssize = secsize;
				}
				else {
					accesssize = size;
				}
				if (fdd_read()) {
					break;
				}
#ifdef SUPPORT_KAI_IMAGES
				if (pc98->floppy->fddfile[pc98->io->fdc.us].type == DISKTYPE_NFD &&
					pc98->floppy->fddfile[pc98->io->fdc.us].inf.nfd.revision) {
					if (pc98->io->fdc.bufcnt <= 0) {
						break;
					}
					accesssize = (pc98->io->fdc.bufcnt < size) ? (UINT16)pc98->io->fdc.bufcnt : size;
				}
#endif
      MEML_WRITES(addr, pc98->io->fdc.buf, accesssize);
      addr += accesssize;
      size -= accesssize;
      mtr_r += accesssize;
      if (pc98->io->fdc.R++ == (UINT8)para) {
        if ((CPU_AH & 0x80) && (!pc98->io->fdc.hd)) {
          pc98->io->fdc.hd = 1;
          pc98->io->fdc.H = 1;
          pc98->io->fdc.R = 1;
          if (biosfd_seek(pc98->io->fdc.treg[pc98->io->fdc.us], 0) != SUCCESS) {
            break;
          }
        }
#if 1
        else {
          pc98->io->fdc.C++;
          pc98->io->fdc.R = 1;
          break;
        }
#endif
      }
    }
    if (!size) {
      ret_ah = pc98->floppy->fddlasterror; // 0x00;
      result = FDCBIOS_SUCCESS;
#if 1
      if (ret_ah == 0xb0) {
        b0patch();
      } else {
        b0clr();
      }
#endif
    }
#if 1
    else if ((CPU_AH & 0x0f) == 0x02) { // ARS対策…
      ret_ah = 0x00;
      result = FDCBIOS_READERROR;
    }
#endif
    else {
      ret_ah = pc98->floppy->fddlasterror; // 0xc0;
      result = FDCBIOS_READERROR;
    }
    break;

  case 0x07: // シリンダ０へシーク
    biosfd_seek(0, 0);
    ret_ah = 0x00;
    result = FDCBIOS_SEEKSUCCESS;
    break;

  case 0x09:
    //	1001b	WRITE DELETED DATA
    TRACEOUT(("\tWRITE DELETED DATA not Support"));
    break;

  case 0x0a: // READ ID
    pc98->io->fdc.mf = CPU_AH & 0x40;
    if (CPU_AH & 0x10) {
      if (biosfd_seek(CPU_CL, ndensity) == SUCCESS) {
        result = FDCBIOS_SEEKSUCCESS;
      } else {
        ret_ah = 0xe0;
        result = FDCBIOS_SEEKERROR;
        break;
      }
    }
    if (fdd_readid()) {
      ret_ah = pc98->floppy->fddlasterror; // 0xa0;
      break;
    }
    if (pc98->io->fdc.N < 8) {
      mtr_r += 128 << pc98->io->fdc.N;
    } else {
      mtr_r += 128 << 8;
    }
    ret_ah = 0x00;
    CPU_CL = pc98->io->fdc.C;
    CPU_DH = pc98->io->fdc.H;
    CPU_DL = pc98->io->fdc.R;
    CPU_CH = pc98->io->fdc.N;
    result = FDCBIOS_SUCCESS;
    break;

  case 0x0c:
    //	1100b	READ DELETED DATA
    TRACEOUT(("\tREAD DELETED DATA not Support"));
    break;

  case 0x0d: // フォーマット
    if (CPU_AH & 0x10) {
      biosfd_seek(CPU_CL, ndensity);
    }
    if (fdd_diskprotect(pc98->io->fdc.us)) {
      ret_ah = 0x70;
      break;
    }
    pc98->io->fdc.d = CPU_DL;
    pc98->io->fdc.N = CPU_CH;
    para = fdfmt_biospara(type, rpm, 1);
    if (!para) {
      ret_ah = 0xd0;
      break;
    }
    pc98->io->fdc.sc = (UINT8)para;
    fdd_formatinit();
    pos = CPU_BP;
    for (s = 0; s < pc98->io->fdc.sc; s++) {
      MEMR_READS(CPU_ES, pos, ID, 4);
      fdd_formating(ID);
      pos += 4;
      if (ID[3] < 8) {
        mtr_r += 128 << ID[3];
      } else {
        mtr_r += 128 << 8;
      }
    }
    ret_ah = 0x00;
    break;

  case 0x0e:             // ver0.78
    if (CPU_AH & 0x80) { // 密度設定
      pc98->ram[fmode] &= 0x0f;
      pc98->ram[fmode] |= (UINT8)((CPU_AH & 0x0f) << 4);
    } else { // 面設定
      pc98->ram[fmode] &= 0xf0;
      pc98->ram[fmode] |= (UINT8)(CPU_AH & 0x0f);
    }
    ret_ah = 0x00;
    break;
  }
  fdd_int(result);
  if (mtr_c != pc98->io->fdc.ncn) {
    fddmtr_seek(pc98->io->fdc.us, mtr_c, mtr_r);
  }
  return (ret_ah);
}

// -------------------------------------------------------------------- BIOS

static UINT16 boot_fd1(REG8 type, REG8 rpm) {

  UINT remain;
  UINT size;
  UINT32 pos;
  UINT16 bootseg;

  if (setfdcmode(pc98->io->fdc.us, type, rpm) != SUCCESS) {
    return (0);
  }
  if (biosfd_seek(0, 0) != SUCCESS) {
    return (0);
  }
  pc98->io->fdc.hd = 0;
  pc98->io->fdc.mf = 0x40; // とりあえず MFMモードでリード
  if (fdd_readid()) {
    pc98->io->fdc.mf = 0x00; // FMモードでリトライ
    if (fdd_readid()) {
      return (0);
    }
  }
  remain = 0x400;
  pos = 0x1fc00;
  if ((!pc98->io->fdc.N) || (!pc98->io->fdc.mf) || (rpm)) {
    pos = 0x1fe00;
    remain = 0x200;
  }
  pc98->io->fdc.R = 1;
  bootseg = (UINT16)(pos >> 4);
  while (remain) {
    if (fdd_read()) {
      return (0);
    }
    if (pc98->io->fdc.N < 3) {
      size = 128 << pc98->io->fdc.N;
    } else {
      size = 128 << 3;
    }
    if (remain < size) {
      CopyMemory(pc98->ram + pos, pc98->io->fdc.buf, remain);
      break;
    } else {
      CopyMemory(pc98->ram + pos, pc98->io->fdc.buf, size);
      pos += size;
      remain -= size;
      pc98->io->fdc.R++;
    }
  }
  return (bootseg);
}

static UINT16 boot_fd(REG8 drv, REG8 type) {

  UINT16 bootseg;

  if (drv >= 4) {
    return (0);
  }
  pc98->io->fdc.us = drv;
  if (!fdd_diskready(pc98->io->fdc.us)) {
    return (0);
  }

  // 2HD
  if (type & 1) {
    pc98->io->fdc.chgreg |= 0x01;
    // 1.25MB
    bootseg = boot_fd1(3, 0);
    if (bootseg) {
      pc98->ram[MEMB_DISK_BOOT] = (UINT8)(0x90 + drv);
      fddbios_equip(3, TRUE);
      return (bootseg);
    }
    // 1.44MB
    bootseg = boot_fd1(3, 1);
    if (bootseg) {
      pc98->ram[MEMB_DISK_BOOT] = (UINT8)(0x30 + drv);
      fddbios_equip(3, TRUE);
      return (bootseg);
    }
  }
  if (type & 2) {
    pc98->io->fdc.chgreg &= ~0x01;
    // 2DD
    bootseg = boot_fd1(0, 0);
    if (bootseg) {
      pc98->ram[MEMB_DISK_BOOT] = (UINT8)(0x70 + drv);
      fddbios_equip(0, TRUE);
      return (bootseg);
    }
  }
  pc98->io->fdc.chgreg |= 0x01;
  return (0);
}

static REG16 boot_hd(REG8 drv) {

  REG8 ret;

  if (pc98->system->timing.hddif & PCHDD_IDE) {
    ret =
        sxsi_read((drv & 0xf0) == 0x80 ? (0x80 | pc98->diskUnits[drv & 0x3]) : drv,
                  0, pc98->ram + 0x1fc00, 0x400);
  } else {
    ret = sxsi_read(drv, 0, pc98->ram + 0x1fc00, 0x400);
  }
  if (ret < 0x20) {
    pc98->ram[MEMB_DISK_BOOT] = drv;
    return (0x1fc0);
  }
  return (0);
}

static REG16 boot_cd(REG8 drv) {

  REG8 ret;
  UINT8 buf[0x400];

  if (pc98->system->timing.hddif & PCHDD_IDE) {
    ret =
        sxsi_read((drv & 0xf0) == 0x80 ? (0x80 | pc98->diskUnits[drv & 0x3]) : drv,
                  0, buf, sizeof(buf));
  } else {
    ret = sxsi_read(drv, 0, buf, sizeof(buf));
  }
  if (buf[sizeof(buf) - 2] != 0x55 || buf[sizeof(buf) - 1] != 0xAA) {
    // ブータブルではない
    return (0);
  }
  CopyMemory(pc98->ram + 0x1fc00, buf, sizeof(buf));
  if (ret < 0x20) {
    pc98->ram[MEMB_DISK_BOOT] = drv;
    return (0x1fc0);
  }
  return (0);
}

REG16 bootstrapload(void) {

  UINT8 i;
  REG16 bootseg;

  //	fdmode = 0;
  bootseg = 0;

  // 猫エミュレーションBIOSはAH=0,AL=0でやってくる
  // そうでないなら別の場所からジャンプで来ているのでAH, ALの値に基づいてブート
  if (CPU_AX != 0) {
    // AL -> AHで探す
    int ii;
    REG8 regAL = CPU_AL;
    REG8 regAH = CPU_AH;
    int fdsearch = 0;
    for (ii = regAL; ii <= regAH; ii++) {
      // FDD
      if (0x01 <= ii && ii <= 0x04 && !fdsearch) {
        for (i = 0; (i < 4) && (!bootseg); i++) {
          if (fdd_diskready(i)) {
            bootseg = boot_fd(i, 3);
            if (bootseg)
              return (bootseg);
          }
        }
        fdsearch = 1;
      }
      // HDD#1
      if (ii == 0x0A) {
        if (sxsi_getptr(pc98->diskUnits[0])->devtype == SXSIDEV_HDD) {
          bootseg = boot_hd(0x80);
          if (bootseg)
            return (bootseg);
        }
      }
      // HDD#2
      if (ii == 0x0B) {
        if (sxsi_getptr(pc98->diskUnits[0])->devtype == SXSIDEV_HDD) {
          bootseg = boot_hd(0x81);
          if (bootseg)
            return (bootseg);
        }
      }
      // SCSI
      if (ii == 0x0C) {
        for (i = 0; (i < 4) && (!bootseg); i++) {
          bootseg = boot_hd((REG8)(0xa0 + i));
        }
        if (bootseg)
          return (bootseg);
      }
    }
    // XXX: 該当なしなら標準ブート
  }
  switch (pc98->ram[MEMB_MSW5] & 0xf0) { // うぐぅ…本当はALレジスタの値から
  case 0x00:                       // ノーマル
    break;

  case 0x20: // 640KB FDD
    for (i = 0; (i < 4) && (!bootseg); i++) {
      if (fdd_diskready(i)) {
        bootseg = boot_fd(i, 2);
      }
    }
    break;

  case 0x40: // 1.2MB FDD
    for (i = 0; (i < 4) && (!bootseg); i++) {
      if (fdd_diskready(i)) {
        bootseg = boot_fd(i, 1);
      }
    }
    break;

  case 0x60: // MO
    break;

  case 0xa0: // SASI 1
    bootseg = boot_hd(0x80);
    break;

  case 0xb0: // SASI 2
    bootseg = boot_hd(0x81);
    break;

  case 0xc0: // SCSI
    for (i = 0; (i < 4) && (!bootseg); i++) {
      bootseg = boot_hd((REG8)(0xa0 + i));
    }
    break;

  default: // ROM
    return (0);
  }
  for (i = 0; (i < 4) && (!bootseg); i++) {
    if (fdd_diskready(i)) {
      bootseg = boot_fd(i, 3);
    }
  }
  if (pc98->system->timing.hddif & PCHDD_IDE) {
    for (i = 0; (i < 4) && (!bootseg); i++) {
      if (sxsi_getptr(pc98->diskUnits[i])->devtype == SXSIDEV_CDROM &&
          (sxsi_getptr(pc98->diskUnits[i])->flag & SXSIFLAG_READY)) {
        bootseg = boot_cd((REG8)(0x80 + i));
        // MEMW_DISK_EQUIPにブート対象のCD-ROMを含める
        if (bootseg) {
          UINT16 diskequip;
          diskequip = GETBIOSMEM16(MEMW_DISK_EQUIP);
          diskequip |= 0x0100 << i;
          SETBIOSMEM16(MEMW_DISK_EQUIP, diskequip);
        }
      }
    }
    for (i = 0; (i < 4) && (!bootseg); i++) {
      if (sxsi_getptr(pc98->diskUnits[i])->devtype == SXSIDEV_HDD) {
        bootseg = boot_hd((REG8)(0x80 + i));
      }
    }
  } else if (pc98->system->timing.hddif & PCHDD_SASI) {
    for (i = 0; (i < 2) && (!bootseg); i++) {
      bootseg = boot_hd((REG8)(0x80 + i));
    }
  }
  for (i = 0; (i < 4) && (!bootseg); i++) {
    bootseg = boot_hd((REG8)(0xa0 + i));
  }
  return (bootseg);
}

// --------------------------------------------------------------------------

void bios0x1b(void) {

  REG8 ret_ah;
  REG8 flag;
  REG8 devtype;
#if defined(SUPPORT_IDEIO)
  int useidebios = pc98->ide->ideio.bios == IDETC_BIOS;
#else
  int useidebios = 0;
#endif

  devtype = (CPU_AL & 0xf0);
#if 1 // bypass to disk bios
  if (devtype != 0x20 && devtype != 0xa0 && devtype != 0xc0 &&
      (useidebios ||
       (devtype != 0x80 &&
        devtype != 0x00))) // エミュレーションSASI, IDE　あるいは SCSIは除外
  {
    REG8 seg;
    UINT sp;

    seg = pc98->ram[MEMX_DISK_XROM + (CPU_AL >> 4)];
    if (seg) {
      sp = CPU_SP;
      MEMR_WRITE16(CPU_SS, sp - 2, CPU_DS);
      MEMR_WRITE16(CPU_SS, sp - 4, CPU_SI);
      MEMR_WRITE16(CPU_SS, sp - 6, CPU_DI);
      MEMR_WRITE16(CPU_SS, sp - 8, CPU_ES);  // +a
      MEMR_WRITE16(CPU_SS, sp - 10, CPU_BP); // +8
      MEMR_WRITE16(CPU_SS, sp - 12, CPU_DX); // +6
      MEMR_WRITE16(CPU_SS, sp - 14, CPU_CX); // +4
      MEMR_WRITE16(CPU_SS, sp - 16, CPU_BX); // +2
      MEMR_WRITE16(CPU_SS, sp - 18, CPU_AX); // +0
#if 0
			TRACEOUT(("call by %.4x:%.4x",
								MEMR_READ16(CPU_SS, CPU_SP+2),
								MEMR_READ16(CPU_SS, CPU_SP)));
			TRACEOUT(("bypass to %.4x:0018", seg << 8));
			TRACEOUT(("AX=%04x BX=%04x %02x:%02x:%02x:%02x ES=%04x BP=%04x",
								CPU_AX, CPU_BX, CPU_CL, CPU_DH, CPU_DL, CPU_CH,
								CPU_ES, CPU_BP));
#endif
      sp -= 18;
      CPU_SP = sp;
      CPU_BP = sp;
      CPU_DS = 0x0000;
      CPU_BX = 0x04B0;
      CPU_AX = seg << 8;
      CPU_CS = seg << 8;
      CPU_IP = 0x18;
      return;
    }
  }
#endif

#if defined(SUPPORT_SCSI)
  if (devtype == 0xc0) {
    TRACEOUT(("%.4x:%.4x AX=%.4x BX=%.4x CX=%.4x DX=%.4 ES=%.4x BP=%.4x",
              MEMR_READ16(CPU_SS, CPU_SP + 2), MEMR_READ16(CPU_SS, CPU_SP),
              CPU_AX, CPU_BX, CPU_CX, CPU_DX, CPU_ES, CPU_BP));
    scsicmd_bios();
    return;
  }
#endif

  switch (devtype) {
  case 0x90:
    ret_ah = fdd_operate(3, 0, FALSE);
    break;

  case 0x30:
  case 0xb0:
    ret_ah = fdd_operate(3, 1, FALSE);
    break;

  case 0x10:
    ret_ah = fdd_operate(1, 0, FALSE);
    break;

  case 0x70:
    ret_ah = fdd_operate(0, 0, FALSE);
    break;

  case 0xf0:
    ret_ah = fdd_operate(2, 0, FALSE);
    break;

  case 0x50:
    ret_ah = fdd_operate(0, 0, TRUE);
    break;

  case 0x00:
  case 0x80:
    ret_ah = sasibios_operate();
    break;

#if defined(SUPPORT_SCSI)
  case 0x20:
  case 0xa0:
    ret_ah = scsibios_operate();
    break;
#endif

  default:
    ret_ah = 0x40;
    break;
  }
#if 0
	TRACEOUT(("%04x:%04x AX=%04x BX=%04x %02x:%02x:%02x:%02x\n"	\
						"ES=%04x BP=%04x \nret=%02x",
							MEMR_READ16(CPU_SS, CPU_SP+2),
							MEMR_READ16(CPU_SS, CPU_SP),
							CPU_AX, CPU_BX, CPU_CL, CPU_DH, CPU_DL, CPU_CH,
							CPU_ES, CPU_BP, ret_ah));
#endif
  CPU_AH = ret_ah;
  flag = MEMR_READ8(CPU_SS, CPU_SP + 4) & 0xfe;
  if (ret_ah >= 0x20) {
    flag += 1;
  }
  MEMR_WRITE8(CPU_SS, CPU_SP + 4, flag);
}

UINT bios0x1b_wait(void) {

  UINT addr;
  REG8 bit;
  static UINT32 int_timeout =
      0; // np21w ver0.86 rev51 Win3.1用 暫定無限ループ回避

  if (pc98->motor->busy) {
    CPU_REMCLOCK = -1;
  } else {
    if (pc98->io->fdc.chgreg & 1) {
      addr = MEMB_DISK_INTL;
      bit = 0x01;
    } else {
      addr = MEMB_DISK_INTH;
      bit = 0x10;
    }
    bit <<= pc98->io->fdc.us;
    if ((pc98->ram[addr] & bit) || int_timeout > pc98->system->timing.realclock * 3) {
      pc98->ram[addr] &= ~bit;
      int_timeout = 0;
      return (0);
    } else {
      CPU_REMCLOCK -= 1000;
#if defined(CPUCORE_IA32)
      // np21w ver0.86 rev51 Win3.1用 暫定無限ループ回避
      if (CPU_STAT_PM && CPU_STAT_VM86) {
        int_timeout += 1000;
      }
#endif
    }
  }
  CPU_IP--;
  return (1);
}
