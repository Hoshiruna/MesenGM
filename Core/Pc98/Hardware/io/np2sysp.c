#include <common/strres.h>
#include <compiler.h>

#if defined(OSLANG_UCS2)
#include "oemtext.h"
#endif
#include <bios/sxsibios.h>
#include <cpucore.h>
#include <io/iocore.h>
#include <pccore.h>

#include <cbus/mpu98ii.h>
#include <sound/beep.h>
#include <sound/fmboard.h>
#include <sound/sound.h>
#include <sound/soundrom.h>
#include	<sound/s98.h>
#include	<cbus/boardws.h>
#if defined(SUPPORT_SMPU98)
#include <cbus/smpu98.h>
#endif
#if defined(SUPPORT_IDEIO)
#include <cbus/ideio.h>
#endif
#include <Pc98Communication.h>
#if defined(SUPPORT_HRTIMER)
#include <timemng.h>
#endif
#include "dosio.h"
#include "mousemng.h"

// #include <shlwapi.h>


// 性能上最適化で優先しない方がいいコードなのでわざと別セグメントに置く
#pragma code_seg(".MISCCODE")

#if 0
#undef TRACEOUT
static void trace_fmt_ex(const char* fmt, ...)
{
	char stmp[2048];
	va_list ap;
	va_start(ap, fmt);
	vsprintf(stmp, fmt, ap);
	strcat(stmp, "¥n");
	va_end(ap);
	OutputDebugStringA(stmp);
}
#define TRACEOUT(s) trace_fmt_ex s
static void trace_fmt_exw(const WCHAR* fmt, ...)
{
	WCHAR stmp[2048];
	va_list ap;
	va_start(ap, fmt);
	vswprintf(stmp, 2048, fmt, ap);
	wcscat(stmp, L"¥n");
	va_end(ap);
	OutputDebugStringW(stmp);
}
#define TRACEOUTW(s) trace_fmt_exw s
#else
#define TRACEOUTW(s) (void)0
#endif /* 1 */

#define NP2SYSP_VER "C"
// #define	NP2SYSP_CREDIT		"" // 要るなら・・・

// NP2依存ポート
// port:07edh	np2 value comm
// port:07efh	np2 string comm

// 基本的に STRINGでやり取りする
// ポート 7efh に 'NP2' と出力で "NP2"が返ってきたら NP2である

// verA
//		out->str: 'ver'				in->str:	ver番号
// A〜 		out->str: 'poweroff'		NP2を終了

// verB
//		out->str: 'cpu'				in->str:	CPU型番
//		out->str: 'clock'			in->str:
// 動作クロック数

// ----

typedef struct {
  const char *key;
  void (*func)(const void *arg1, long arg2);
  const void *arg1;
  long arg2;
} SYSPCMD;

static const OEMCHAR str_80286[] = OEMTEXT("80286");
static const OEMCHAR str_v30[] = OEMTEXT("V30");
#if defined(CPUCORE_IA32)
static const OEMCHAR str_pentium[] = OEMTEXT("PENTIUM");
#endif /* 0 */
static const OEMCHAR str_mhz[] = OEMTEXT("%uMHz");

// np21/w dynamic config
#define NP21W_SWITCH_DUMMY 0
#define NP21W_SWITCH_GD54XXTYPE 1
#define NP21W_SWITCH_SOUNDBOARD 2
#define NP21W_SWITCH_SYNCCLOCK 3
#define NP21W_SWITCH_PCIENABLE 4
#define NP21W_SWITCH_ASYNCCPU 5
#define NP21W_SWITCH_DISABLESOUNDROM 6
#define NP21W_SWITCH_SETIDEWAIT_R 7
#define NP21W_SWITCH_SETIDEWAIT_W 8
#define NP21W_SWITCH_AUTOHIDECURSOR 9
#define NP21W_SWITCH_SETDEVICEIRQ 10
#define NP21W_SWITCH_NPDISPENABLE		11
#define NP21W_SWITCH_GA1280AENABLE		12

#define NP21W_SWITCH_SETDEVICEIRQ_SUPPORTED 0
#define NP21W_SWITCH_SETDEVICEIRQ_SND_26 1
#define NP21W_SWITCH_SETDEVICEIRQ_SND_86 2
#define NP21W_SWITCH_SETDEVICEIRQ_SND_118 3
#define NP21W_SWITCH_SETDEVICEIRQ_SND_MATEX 4
#define NP21W_SWITCH_SETDEVICEIRQ_SND_SB16 5
#define NP21W_SWITCH_SETDEVICEIRQ_SND_SPB 6
#define NP21W_SWITCH_SETDEVICEIRQ_MIDI_MPU 7
#define NP21W_SWITCH_SETDEVICEIRQ_MIDI_SMPU 8
#define NP21W_SWITCH_SETDEVICEIRQ_NET_LGY98 9
#define NP21W_SWITCH_SETDEVICEIRQ_SND_SO 10

static void setoutstr(const OEMCHAR *str) {

#if defined(OSLANG_UCS2)
  oemtext_oemtosjis(pc98->io->np2sysp.outstr, sizeof(pc98->io->np2sysp.outstr), str, -1);
#else
  milstr_ncpy(pc98->io->np2sysp.outstr, str, sizeof(pc98->io->np2sysp.outstr));
#endif
  pc98->io->np2sysp.outpos = 0;
}

void np2sysp_outstr(const void *arg1, long arg2) {

  setoutstr((OEMCHAR *)arg1);
  (void)arg2;
}

static void np2sysp_poweroff(const void *arg1, long arg2) {

  // A guest power-off command must not close the host application.
  (void)arg1;
  (void)arg2;
}

static void np2sysp_cpu(const void *arg1, long arg2) {

  // CPUを返す
#if !defined(CPUCORE_IA32) // 80286 or V30
  if (!(CPU_TYPE & CPUTYPE_V30)) {
    setoutstr(str_80286);
  } else {
    setoutstr(str_v30);
  }
#else
  // 386機以降の場合 V30モードはエミュレーションだから固定(?)
  setoutstr(str_pentium);
#endif
  (void)arg1;
  (void)arg2;
}

static void np2sysp_clock(const void *arg1, long arg2) {

  OEMCHAR str[16];

  OEMSPRINTF(str, str_mhz, (pc98->system->timing.realclock + 500000) / 1000000);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}

static void np2sysp_multiple(const void *arg1, long arg2) {

  OEMCHAR str[16];

  OEMSPRINTF(str, str_u, pc98->system->timing.multiple);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}

static void np2sysp_hwreset(const void *arg1, long arg2) {

  pc98->system->status.hardwarereset = TRUE;
  (void)arg1;
  (void)arg2;
}

static void np2sysp_changeclock(const void *arg1, long arg2) {

  OEMCHAR str[16];

  OEMSPRINTF(str, str_mhz, (pc98->system->timing.realclock + 500000) / 1000000);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}

// np21/w extensions
static void np2sysp_cngclkmul(const void *arg1, long arg2) {

  OEMCHAR str[16];
  UINT8 oldclockmul = pc98->system->timing.maxmultiple;
  UINT8 oldclockmult = pc98->system->timing.multiple;
  UINT8 newclockmul = (pc98->io->np2sysp.outval >> 24);

  if (newclockmul > 0 && pc98->system->timing.multiple != newclockmul) {
    pc98->io->np2sysp.outval = (oldclockmul << 24) + (pc98->io->np2sysp.outval >> 8);

    pc98->system->timing.multiple = newclockmul;
    pc98->system->timing.maxmultiple = newclockmul;
    pc98->system->timing.realclock = pc98->system->timing.baseclock * pc98->system->timing.multiple;
    pcm86_changeclock(oldclockmult);
    nevent_changeclock(oldclockmult, pc98->system->timing.multiple);
		S98_changeclock();

    sound_changeclock();
    beep_changeclock();
    mpu98ii_changeclock();
#if defined(SUPPORT_SMPU98)
    smpu98_changeclock();
#endif
    keyboard_changeclock();
    mouseif_changeclock();
    gdc_updateclock();
  }

  OEMSPRINTF(str, OEMTEXT("%u"), pc98->system->timing.maxmultiple);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}

static void np2sysp_getconfig(const void *arg1, long arg2) {

  OEMCHAR str[16];
  UINT8 configid = (pc98->io->np2sysp.outval >> 24) & 0xff;
  UINT8 configvalue = 0;
  UINT16 configvalue16 = 0;

  switch (configid) {
  case NP21W_SWITCH_SOUNDBOARD:
    configvalue = pc98->sound->boardId;
    break;
  case NP21W_SWITCH_GD54XXTYPE:
    OEMSPRINTF(str, OEMTEXT("%u"), configvalue16);
    setoutstr(str);
    return;
  case NP21W_SWITCH_PCIENABLE:
#if defined(SUPPORT_PCI)
    configvalue = pc98->io->pcidev.enable ? 1 : 0;
#endif
    return;
  case NP21W_SWITCH_ASYNCCPU:
    break;
  case NP21W_SWITCH_DISABLESOUNDROM:
    configvalue = 0; // 常時0
    break;
#if defined(SUPPORT_IDEIO)
  case NP21W_SWITCH_SETIDEWAIT_R:
    configvalue = (UINT8)(pc98->ide->ideio.rwait >> 8);
    break;
  case NP21W_SWITCH_SETIDEWAIT_W:
    configvalue = (UINT8)(pc98->ide->ideio.wwait >> 8);
    break;
#endif
  case NP21W_SWITCH_AUTOHIDECURSOR:
    break;
  case NP21W_SWITCH_SETDEVICEIRQ: {
    UINT8 targetvalue = (pc98->io->np2sysp.outval >> 16) & 0xff;
    int opna_idx;
		if (pc98->sound->boardId == SOUNDID_PC_9801_86_WSS || pc98->sound->boardId == SOUNDID_PC_9801_86_118 || pc98->sound->boardId == SOUNDID_PC_9801_86_WSS_SB16 || pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16) {
      opna_idx = 1;
    } else {
      opna_idx = 0;
    }
    configvalue = 0xfe; // デバイスがない場合は0xfeを返す
    switch (targetvalue) {
    case NP21W_SWITCH_SETDEVICEIRQ_SUPPORTED:
      configvalue = 98; // サポート確認用　常時98を返す
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_26:
      if (pc98->sound->boardId == SOUNDID_PC_9801_26K) {
        configvalue = pc98->sound->opna[0].s.irq;
      } else if (pc98->sound->boardId == SOUNDID_PC_9801_86_26K) {
        configvalue = pc98->sound->opna[1].s.irq;
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_86:
			if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
				configvalue = boardws_getirq();
			}
			else if (pc98->sound->boardId == SOUNDID_PC_9801_86 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_26K ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_ADPCM ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_SB16 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_WSS ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_WSS_SB16 ||
          pc98->sound->boardId == SOUNDID_86_SPEAKBOARD) {
        configvalue = pc98->sound->pcm86.irq;
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_118:
      if (pc98->sound->boardId == SOUNDID_PC_9801_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_118_SB16 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16) {
        configvalue = pc98->sound->cs4231.dmairq;
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_MATEX:
			if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
				configvalue = boardws_getirq();
			}
			else if (pc98->sound->boardId == SOUNDID_MATE_X_PCM ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_WSS ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_WSS_SB16) {
        configvalue = pc98->sound->cs4231.dmairq;
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_SPB:
      if (pc98->sound->boardId == SOUNDID_SPEAKBOARD ||
          pc98->sound->boardId == SOUNDID_SPARKBOARD) {
        configvalue = pc98->sound->opna[0].s.irq;
      } else if (pc98->sound->boardId == SOUNDID_86_SPEAKBOARD) {
        configvalue = pc98->sound->opna[1].s.irq;
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_MIDI_MPU:
      if (pc98->midi->mpu98.enable) {
				configvalue = (pc98->sound->boardId == SOUNDID_WAVESTAR) ? boardws_getmpuirq() : pc98->midi->mpu98.irqnum;
      }
      break;
#if defined(SUPPORT_SMPU98)
    case NP21W_SWITCH_SETDEVICEIRQ_MIDI_SMPU:
      if (pc98->smpu->smpu98.enable) {
        configvalue = pc98->smpu->smpu98.irqnum;
      }
      break;
#endif
    case NP21W_SWITCH_SETDEVICEIRQ_SND_SO:
			if (pc98->sound->boardId == SOUNDID_SOUNDORCHESTRA || pc98->sound->boardId == SOUNDID_SOUNDORCHESTRAV || pc98->sound->boardId == SOUNDID_MULTIMEDIAORCHESTRA) {
        configvalue = pc98->sound->opna[0].s.irq;
      }
      break;
    default:
      configvalue = 0xfd; // 番号自体無効なら0xfdを返す
      break;
    }
    break;
  }
	case NP21W_SWITCH_NPDISPENABLE:
		return;
	case NP21W_SWITCH_GA1280AENABLE:
		return;
  case NP21W_SWITCH_DUMMY:
  default:
    break;
  }

  OEMSPRINTF(str, OEMTEXT("%u"), configvalue);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}
static void np2sysp_cngconfig(const void *arg1, long arg2) {

  OEMCHAR str[16];
  UINT8 configid = (pc98->io->np2sysp.outval >> 24) & 0xff;
  UINT8 configvalue = (pc98->io->np2sysp.outval >> 16) & 0xff;
  UINT16 configvalue16 = 0;

  switch (configid) {
  case NP21W_SWITCH_SYNCCLOCK:
#if defined(SUPPORT_HRTIMER)
    if (configvalue == 1) {
      _SYSTIME hrtimertime;
      UINT32 hrtimertimeuint;

      timemng_gettime(&hrtimertime);
      hrtimertimeuint =
          (((UINT32)hrtimertime.hour * 60 + (UINT32)hrtimertime.minute) * 60 +
           (UINT32)hrtimertime.second) *
              32 +
          ((UINT32)hrtimertime.milli * 32) / 1000;
      hrtimertimeuint |= 0x400000; // こうしないとWin98の時計が1日ずれる?
      STOREINTELDWORD(
          pc98->ram + 0x04F1,
          hrtimertimeuint); // XXX:
                            // 04F4にも書いちゃってるけど差し当たっては問題なさそうなので･･･
    }
#endif /* defined(SUPPORT_HRTIMER) */
    break;
  case NP21W_SWITCH_SOUNDBOARD:
    if (configvalue != (UINT8)pc98->sound->boardId) {
      sound_reset();
      fmboard_unbind();
      if (pc98->sound->boardId == SOUNDID_PC_9801_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_118_SB16) {
        iocore_detachout(pc98->sound->cs4231.port[10]);
        iocore_detachinp(pc98->sound->cs4231.port[10]);
        iocore_detachout(pc98->sound->cs4231.port[10] + 1);
        iocore_detachinp(pc98->sound->cs4231.port[10] + 1);
      }
      soundrom_reset();
      fmboard_reset(&pc98->system->config, (SOUNDID)configvalue);
			pc98->system->timing.sound = (SOUNDID)pc98->sound->boardId;
      fmboard_bind();
      if (((pc98->system->timing.model & PCMODELMASK) >= PCMODEL_VX) &&
          (pc98->system->timing.sound & 0x7e)) {
        if (pc98->sound->boardId == SOUNDID_MATE_X_PCM ||
            ((pc98->sound->boardId == SOUNDID_PC_9801_118 ||
              pc98->sound->boardId == SOUNDID_PC_9801_86_118 ||
              pc98->sound->boardId == SOUNDID_PC_9801_118_SB16 ||
              pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16) &&
             pc98->system->config.snd118irqf == pc98->system->config.snd118irqp) ||
            pc98->sound->boardId == SOUNDID_PC_9801_86_WSS ||
            pc98->sound->boardId == SOUNDID_WAVESTAR ||
            pc98->sound->boardId == SOUNDID_PC_9801_86_WSS_SB16) {
					if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
						iocore_out8(pc98->system->config.sndwsio, 0x27);
						iocore_out8(pc98->system->config.sndwsio + 2, 0x30);
					}
					else {
						iocore_out8(0x188, 0x27);
						iocore_out8(0x18a, 0x30);
					}
					if(pc98->sound->boardId == SOUNDID_PC_9801_118 || pc98->sound->boardId == SOUNDID_PC_9801_86_118 || pc98->sound->boardId == SOUNDID_PC_9801_118_SB16 || pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16){
            iocore_out8(pc98->sound->cs4231.port[4], 0x27);
            iocore_out8(pc98->sound->cs4231.port[4] + 2, 0x30);
          }
        } else {
          iocore_out8(0x188, 0x27);
          iocore_out8(0x18a, 0x3f);
        }
      }
      if (pc98->sound->boardId == SOUNDID_PC_9801_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118 ||
          pc98->sound->boardId == SOUNDID_PC_9801_118_SB16 ||
          pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16) {
        iocore_attachout(pc98->sound->cs4231.port[10], mpu98ii_o0);
        iocore_attachinp(pc98->sound->cs4231.port[10], mpu98ii_i0);
        iocore_attachout(pc98->sound->cs4231.port[10] + 1, mpu98ii_o2);
        iocore_attachinp(pc98->sound->cs4231.port[10] + 1, mpu98ii_i2);
        switch (pc98->system->config.snd118irqm) {
        case 10:
          pc98->midi->mpu98.irqnum = 10;
          break;
        }
      }
#if defined(SUPPORT_IDEIO)
      ideio_bindCDDA();
#endif /* defined(SUPPORT_IDEIO) */
    }
    break;
  case NP21W_SWITCH_GD54XXTYPE:
    OEMSPRINTF(str, OEMTEXT("%u"), configvalue16);
    setoutstr(str);
    return;
  case NP21W_SWITCH_PCIENABLE:
#if defined(SUPPORT_PCI)
    if (configvalue == 0) {
      pc98->io->pcidev.enable = configvalue;
    } else {
      if (!pc98->io->pcidev.enable) {
        int oldusepci = pc98->system->config.usepci;
        pc98->system->config.usepci = 1;
        pcidev_reset(&pc98->system->config);
        pcidev_bind();
        pc98->system->config.usepci = oldusepci;
      }
    }
    configvalue = pc98->io->pcidev.enable;
#endif
    return;
  case NP21W_SWITCH_ASYNCCPU:
    break;
  case NP21W_SWITCH_DISABLESOUNDROM:
    if (configvalue == 1) {
      soundrom_reset(); // サウンドROMを消す
    }
    break;
#if defined(SUPPORT_IDEIO)
  case NP21W_SWITCH_SETIDEWAIT_R:
    pc98->ide->ideio.rwait = configvalue << 8;
    break;
  case NP21W_SWITCH_SETIDEWAIT_W:
    pc98->ide->ideio.wwait = configvalue << 8;
    break;
#endif
  case NP21W_SWITCH_AUTOHIDECURSOR:
    break;
  case NP21W_SWITCH_SETDEVICEIRQ: {
    // デバイスのIRQLを設定　デバイスで有効なIRQのみ設定可能　ただし事実上の無効化のためにIRQ14には設定できるようにする
    UINT8 retvalue = 0xfe; // デバイスがない場合は0xfeを返す
    UINT8 irqvalue = (pc98->io->np2sysp.outval >> 8) & 0xff;
    int opna_idx;
		if (pc98->sound->boardId == SOUNDID_PC_9801_86_WSS || pc98->sound->boardId == SOUNDID_PC_9801_86_118 || pc98->sound->boardId == SOUNDID_PC_9801_86_WSS_SB16 || pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16) {
      opna_idx = 1;
    } else {
      opna_idx = 0;
    }
    switch (configvalue) {
    case NP21W_SWITCH_SETDEVICEIRQ_SUPPORTED:
      retvalue = 98; // サポート確認用　常時98を返す
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_26:
      if (irqvalue == 0x03 || irqvalue == 0x0d || irqvalue == 0x0a ||
          irqvalue == 0x0c || irqvalue == 0xff) {
        if (pc98->sound->boardId == SOUNDID_PC_9801_26K) {
          pc98->sound->opna[0].s.irq = irqvalue;
          retvalue = irqvalue; // 受付されたらその値を返す
        } else if (pc98->sound->boardId == SOUNDID_PC_9801_86_26K) {
          pc98->sound->opna[1].s.irq = irqvalue;
          retvalue = irqvalue; // 受付されたらその値を返す
        }
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_86:
			if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
				if (boardws_setirq(irqvalue)) {
					retvalue = irqvalue;
				}
			}
			else if (irqvalue == 0x03 || irqvalue == 0x0d || irqvalue == 0x0a || irqvalue == 0x0c || irqvalue == 0xff) {
        pc98->sound->opna[0].s.irq = irqvalue;
        pc98->sound->pcm86.irq = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_118:
      if (irqvalue == 0x03 || irqvalue == 0x06 || irqvalue == 0x0a ||
          irqvalue == 0x0c || irqvalue == 0xff) {
        pc98->sound->opna[opna_idx].s.irq = irqvalue;
        pc98->sound->cs4231.dmairq = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_MATEX:
			if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
				if (boardws_setirq(irqvalue)) {
					retvalue = irqvalue;
				}
			}
			else if (irqvalue == 0x03 || irqvalue == 0x06 || irqvalue == 0x0a || irqvalue == 0x0c || irqvalue == 0xff) {
        pc98->sound->cs4231.dmairq = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_SND_SPB:
      if (irqvalue == 0x03 || irqvalue == 0x0d || irqvalue == 0x0a ||
          irqvalue == 0x0c || irqvalue == 0xff) {
        pc98->sound->opna[0].s.irq = irqvalue;
        pc98->sound->pcm86.irq = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
    case NP21W_SWITCH_SETDEVICEIRQ_MIDI_MPU:
			if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
				if (boardws_setmpuirq(irqvalue)) {
					retvalue = irqvalue;
				}
			}
			else if (irqvalue == 3 || irqvalue == 5 || irqvalue == 6 || irqvalue == 12 || irqvalue == 0xff) {
        pc98->midi->mpu98.irqnum = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
#if defined(SUPPORT_SMPU98)
    case NP21W_SWITCH_SETDEVICEIRQ_MIDI_SMPU:
      if (irqvalue == 3 || irqvalue == 5 || irqvalue == 6 || irqvalue == 12 ||
          irqvalue == 0xff) {
        pc98->smpu->smpu98.irqnum = irqvalue;
        retvalue = irqvalue; // 受付されたらその値を返す
      }
      break;
#endif
    case NP21W_SWITCH_SETDEVICEIRQ_SND_SO:
				if (pc98->sound->boardId == SOUNDID_SOUNDORCHESTRA || pc98->sound->boardId == SOUNDID_SOUNDORCHESTRAV || pc98->sound->boardId == SOUNDID_MULTIMEDIAORCHESTRA) {
          pc98->sound->opna[0].s.irq = irqvalue;
          retvalue = irqvalue; // 受付されたらその値を返す
        }
      break;
    default:
      retvalue = 0xfd; // 番号自体無効なら0xfdを返す
      break;
    }
    configvalue = retvalue;
    break;
  }
	case NP21W_SWITCH_NPDISPENABLE:
		break;
	case NP21W_SWITCH_GA1280AENABLE:
		break;
  case NP21W_SWITCH_DUMMY:
  default:
    break;
  }

  OEMSPRINTF(str, OEMTEXT("%u"), configvalue);
  setoutstr(str);
  (void)arg1;
  (void)arg2;
}
static void np2sysp_getmpos(const void *arg1, long arg2) {
  OEMCHAR str[16] = {0};
  int mouseX, mouseY;
  UINT8 mode = (pc98->io->np2sysp.outval >> 24) & 0xff;

  if (mode == 0 || mode == 1 || mode == 2 || mode == 3) {
    if (0)
    {
      if (mouseX < 0)
        mouseX = 0;
      if (mouseX > 65535)
        mouseX = 65535;
      if (mouseY < 0)
        mouseY = 0;
      if (mouseY > 65535)
        mouseY = 65535;

      if (mode == 1) {
        // Win3.1向け 強制レジスタ書き換えモード
        CPU_DI |=
            0x8000; // 絶対座標モード　本当はAXレジスタだが触れないのでDIで
        CPU_BX = mouseX; // X座標
        CPU_CX = mouseY; // Y座標
        OEMSPRINTF(str, OEMTEXT("OK"));
      } else if (mode == 2) {
        // 一般向け 強制レジスタ書き換えモード
        CPU_BX = mouseX;    // X座標
        CPU_CX = mouseY;    // Y座標
        CPU_FLAG |= C_FLAG; // 成功ならC_FLAGを立てる
        OEMSPRINTF(str, OEMTEXT("OK"));
        pc98->io->pointer.mouseif_absflag = 5; // 5回取得分はマウス移動量を微小化
      } else if (mode == 3) {
        // 一般向け 強制レジスタ書き換えモード ボタンも取得
        SINT16 x, y;
        UINT8 btn = mousemng_getstat(&x, &y, 0);
        CPU_BX = mouseX;    // X座標
        CPU_CX = mouseY;    // Y座標
        CPU_DI = btn;       // ボタンの状態
        CPU_FLAG |= C_FLAG; // 成功ならC_FLAGを立てる
        OEMSPRINTF(str, OEMTEXT("OK"));
        pc98->io->pointer.mouseif_absflag = 0; // 相対座標取得なのでabsflag即解除
      } else {
        OEMSPRINTF(str, OEMTEXT("%d,%d"), mouseX, mouseY);
      }
      setoutstr(str);
    } else {
      if (mode == 2 || mode == 3) {
        // 一般向け 強制レジスタ書き換えモード
        CPU_FLAG &= ~C_FLAG; // 失敗ならC_FLAGを消す
      }
			pc98->io->pointer.mouseif_absflag = 0; // 失敗なのでabsflag即解除
			setoutstr(str); // 空文字列（エラー）
		}
	}
	else if (mode == 6)
	{
	}
        else if (mode == 4 || mode == 5)
        {
    // 一般向け 強制レジスタ書き換えモード 相対座標とボタンの取得
    SINT16 x, y;
    UINT8 btn = mousemng_getstat(
        &x, &y, mode == 5 ? 1 : 0); // モード5は取得した座標をクリアする
    CPU_BX = x;                     // X座標
    CPU_CX = y;                     // Y座標
    CPU_DI = btn;                   // ボタンの状態
    CPU_FLAG |= C_FLAG;             // 成功ならC_FLAGを立てる
    pc98->io->pointer.mouseif_absflag = 0; // 相対座標取得なのでabsflag即解除
    OEMSPRINTF(str, OEMTEXT("OK"));
  } else {
    setoutstr(str); // 空文字列（エラー）
  }
  (void)arg1;
  (void)arg2;
}

// ----

static const char cmd_np2[] = "NP2";
static const OEMCHAR rep_np2[] = OEMTEXT("NP2");

static const char cmd_ver[] = "ver";
static const char cmd_poweroff[] = "poweroff";
static const char cmd_credit[] = "credit";
static const char cmd_cpu[] = "cpu";
static const char cmd_clock[] = "clock";
static const char cmd_multiple[] = "multiple";
static const char cmd_hwreset[] = "hardwarereset";
#if defined(SUPPORT_IDEIO) || defined(SUPPORT_SASI)
static const char cmd_sasibios[] = "sasibios";
#endif
#if defined(SUPPORT_SCSI)
static const char cmd_scsibios[] = "scsibios";
static const char cmd_scsidev[] = "scsi_dev";
#endif

// np21/w extensions
static const char cmd_cngclkmul[] = "changeclockmul"; // np21w ver0.86 rev44
static const char cmd_cngconfig[] = "changeconfig";   // np21w ver0.86 rev44
static const char cmd_getconfig[] = "getconfig";      // np21w ver0.86 rev44
static const char cmd_getmpos[] = "getmpos";          // np21w ver0.86 rev94

#if defined(NP2SYSP_VER)
static const OEMCHAR str_syspver[] = OEMTEXT(NP2SYSP_VER);
#else
#define str_syspver str_null
#endif

#if defined(NP2SYSP_CREDIT)
static const OEMCHAR str_syspcredit[] = OEMTEXT(NP2SYSP_CREDIT);
#else
#define str_syspcredit str_null
#endif

static const SYSPCMD np2spcmd[] = {
    {cmd_np2, np2sysp_outstr, rep_np2, 0},
    {cmd_ver, np2sysp_outstr, str_syspver, 0},

    // version:A
    {cmd_poweroff, np2sysp_poweroff, NULL, 0},

    // version:B
    {cmd_credit, np2sysp_outstr, str_syspcredit, 0},
    {cmd_cpu, np2sysp_cpu, NULL, 0},
    {cmd_clock, np2sysp_clock, NULL, 0},
    {cmd_multiple, np2sysp_multiple, NULL, 0},

    // version:C
    {cmd_hwreset, np2sysp_hwreset, NULL, 0},

// extension
#if defined(SUPPORT_IDEIO) || defined(SUPPORT_SASI)
    {cmd_sasibios, np2sysp_sasi, NULL, 0},
#endif
#if defined(SUPPORT_SCSI)
    {cmd_scsibios, np2sysp_scsi, NULL, 0},
    {cmd_scsidev, np2sysp_scsidev, NULL, 0},
#endif

    {cmd_cngclkmul, np2sysp_cngclkmul, NULL, 0},
    {cmd_getconfig, np2sysp_getconfig, NULL, 0},
    {cmd_cngconfig, np2sysp_cngconfig, NULL, 0},
    {cmd_getmpos, np2sysp_getmpos, NULL, 0},
};

static BRESULT np2syspcmp(const char *p) {

  int len;
  int pos;

  len = (int)STRLEN(p);
  if (!len) {
    return (FAILURE);
  }
  pos = pc98->io->np2sysp.strpos;
  while (len--) {
    if (p[len] != pc98->io->np2sysp.substr[pos]) {
      return (FAILURE);
    }
    pos--;
    pos &= NP2SYSP_MASK;
  }
  return (SUCCESS);
}

static void IOOUTCALL np2sysp_o7ed(UINT port, REG8 dat) {

  pc98->io->np2sysp.outval = (dat << 24) | (pc98->io->np2sysp.outval >> 8);
  (void)port;
}

static void IOOUTCALL np2sysp_o7ef(UINT port, REG8 dat) {

  const SYSPCMD *cmd;
  const SYSPCMD *cmdterm;

  pc98->io->np2sysp.substr[pc98->io->np2sysp.strpos] = (char)dat;
  cmd = np2spcmd;
  cmdterm = cmd + NELEMENTS(np2spcmd);
  while (cmd < cmdterm) {
    if (!np2syspcmp(cmd->key)) {
      cmd->func(cmd->arg1, cmd->arg2);
      break;
    }
    cmd++;
  }
  pc98->io->np2sysp.strpos++;
  pc98->io->np2sysp.strpos &= NP2SYSP_MASK;
  (void)port;
}

static REG8 IOINPCALL np2sysp_i7ed(UINT port) {

  REG8 ret;

  ret = (REG8)(pc98->io->np2sysp.inpval & 0xff);
  pc98->io->np2sysp.inpval = (ret << 24) | (pc98->io->np2sysp.inpval >> 8);
  (void)port;
  return (ret);
}

static REG8 IOINPCALL np2sysp_i7ef(UINT port) {

  REG8 ret;

  ret = (UINT8)pc98->io->np2sysp.outstr[pc98->io->np2sysp.outpos];
  if (ret) {
    pc98->io->np2sysp.outpos++;
    pc98->io->np2sysp.outpos &= NP2SYSP_MASK;
  }
  (void)port;
  return (ret);
}

#if defined(NP2APPDEV)
static void IOOUTCALL np2sysp_o0e9(UINT port, REG8 dat) {

  APPDEVOUT(dat);
  (void)port;
}

static REG8 IOINPCALL np2sysp_i0e9(UINT port) { return ((UINT8)port); }
#endif

// ---- I/F

void np2sysp_reset(const NP2CFG *pConfig) {

  ZeroMemory(&pc98->io->np2sysp, sizeof(pc98->io->np2sysp));

  (void)pConfig;
}

void np2sysp_bind(void) {

  iocore_attachout(0x07ed, np2sysp_o7ed);
  iocore_attachout(0x07ef, np2sysp_o7ef);
  iocore_attachinp(0x07ed, np2sysp_i7ed);
  iocore_attachinp(0x07ef, np2sysp_i7ef);

	// 他、
	// hostdrv for 9x (generic/hostdrv9x.c) が0x07e4, 0x07e6（デバッグの場合0x07e0-0x07e2）
	// hostdrv for NT（generic/hostdrvnt.c）が0x07ec, 0x07ee
	// Neko Project II Fast SCSI（cbus/scsiio.c）が0x07ea, 0x07eb
	// Neko Project II Display Adapter（wab/npdisp.c）が0x07e8, 0x07e9
	// を使う

#if defined(NP2APPDEV)
  iocore_attachout(0x00e9, np2sysp_o0e9);
  iocore_attachinp(0x00e9, np2sysp_i0e9);
#endif
}

#pragma code_seg()
