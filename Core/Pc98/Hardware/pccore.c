/**
 * @file	pccore.c
 * @brief	emluration core
 *
 * @author	$Author: yui $
 * @date	$Date: 2011/02/23 10:11:44 $
 */

#include <compiler.h>
#include <common/strres.h>
#include <dosio.h>
#include <timemng.h>
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <io/gdc_sub.h>
#include <cbus/cbuscore.h>
#include <cbus/mpu98ii.h>
#include <cbus/pc9861k.h>

#if defined(SUPPORT_SMPU98)
#include <cbus/smpu98.h>
#endif
#include <bios/bios.h>
#include <bios/biosmem.h>
#include <cbus/amd98.h>
#include <vram/dispsync.h>
#include <vram/makegrex.h>
#include <vram/makegrph.h>
#include <vram/maketext.h>
#include <vram/maketgrp.h>
#include <vram/palettes.h>
#include <vram/scrndraw.h>
#include <vram/vram.h>

#include <sound/fmboard.h>
#include <sound/sound.h>

#include <sound/cs4231.h>
#include <diskimage/fddfile.h>
#include <fdd/diskdrv.h>
#include <fdd/fdd_mtr.h>
#include <fdd/sxsi.h>
#include <font/font.h>
#include <io/bmsio.h>
#include <sound/beep.h>
#include <sound/tms3631.h>

#include <calendar.h>
#include <debugsub.h>
#include <keystat.h>

#if defined(SUPPORT_IDEIO)
#include <cbus/ideio.h>
#include <cbus/atapicmd.h>
#endif
#if defined(CPUCORE_IA32)
#include <ia32/cpu.h>
#include <ia32/instructions/fpu/fp.h>
#else
#define CPU_VENDOR "GenuineIntel"
#define CPU_FAMILY 2
#define CPU_MODEL 1
#define CPU_STEPPING 1
#define CPU_FEATURES (0)
#define CPU_FEATURES_EX (0)
#define CPU_BRAND_STRING "Intel(R) 80286 Processor "
#define CPU_FEATURES_ECX (0)
#define CPU_FEATURES_EX_ECX (0)
#define CPU_BRAND_ID_AUTO (0xffffffff)
#define CPU_EFLAGS_MASK (0)
#endif
#include <time.h>

#if defined(_WIN32_WCE)
#define PCBASEMULTIPLE 2
#else
#define PCBASEMULTIPLE 20
#endif

static const PCCORE initialClock = {PCBASECLOCK25,
                 PCBASEMULTIPLE,
                 0,
                 PCMODEL_VX,
                 0,
                 0,
                 {0x3e, 0xe3, 0x7b},
                 0,
                 SOUNDID_NONE,
                 0,
                 PCBASECLOCK25 *PCBASEMULTIPLE};
static const PCSTAT initialStatus = {3, TRUE, FALSE, FALSE};

//	BOOL	hardwarereset = FALSE;

// ---------------------------------------------------------------------------

void getbiospath(OEMCHAR *path, const OEMCHAR *fname, int maxlen) {

  const OEMCHAR *p;

  p = pc98->system->config.biospath;
  if (p[0]) {
    file_cpyname(path, p, maxlen);
    file_setseparator(path, maxlen);
    file_catname(path, fname, maxlen);
  } else {
    file_cpyname(path, file_getcd(fname), maxlen);
  }
}

// ----

static void pccore_set(const NP2CFG *pConfig) {
  UINT8 model;
  UINT32 multiple;
#if defined(SUPPORT_LARGE_MEMORY)
  UINT16 extsize;
#else
  UINT8 extsize;
#endif

  ZeroMemory(&pc98->system->timing, sizeof(pc98->system->timing));
  model = PCMODEL_VX;
  if (!milstr_cmp(pConfig->model, str_VM)) {
    model = PCMODEL_VM;
  } else if (!milstr_cmp(pConfig->model, str_EPSON)) {
    model = PCMODEL_EPSON | PCMODEL_VM;
  }
  pc98->system->timing.model = model;

  CPU_TYPE = 0;
  if (pConfig->dipsw[2] & 0x80) {
    CPU_TYPE = CPUTYPE_V30;
  }

  if (pc98->system->config.baseclock >= ((PCBASECLOCK25 + PCBASECLOCK20) / 2)) {
    pc98->system->timing.baseclock = PCBASECLOCK25; // 2.5MHz
    pc98->system->timing.cpumode = 0;
  } else {
    pc98->system->timing.baseclock = PCBASECLOCK20; // 2.0MHz
    pc98->system->timing.cpumode = CPUMODE_8MHZ;
  }
  multiple = pConfig->multiple;
  if (multiple == 0) {
    multiple = 1;
  } else if (multiple > CPU_MULTIPLE_MAX) {
    multiple = CPU_MULTIPLE_MAX;
  }
  pc98->system->timing.multiple = multiple;
  pc98->system->timing.maxmultiple = pc98->system->timing.multiple;
  pc98->system->timing.realclock = pc98->system->timing.baseclock * multiple;

  // HDDの接続 (I/Oの使用状態が変わるので..
  if (pConfig->dipsw[1] & 0x20) {
    pc98->system->timing.hddif |= PCHDD_IDE;
#if defined(SUPPORT_IDEIO)
    sxsi_setdevtype(0x00, pc98->system->config.idetype[0]);
    sxsi_setdevtype(0x01, pc98->system->config.idetype[1]);
    sxsi_setdevtype(0x02, pc98->system->config.idetype[2]);
    sxsi_setdevtype(0x03, pc98->system->config.idetype[3]);
#endif
  } else {
    sxsi_setdevtype(0x02, SXSIDEV_NC);
    sxsi_setdevtype(0x03, SXSIDEV_NC);
  }

  // 拡張メモリ
  extsize = 0;
  if (!(pConfig->dipsw[2] & 0x80)) {
    extsize = pc98->system->config.EXTMEM;
#if defined(CPUCORE_IA32)
    extsize = MIN(extsize, MEMORY_MAXSIZE);
#else
    extsize = MIN(extsize, 13);
#endif
  }
  pc98->system->timing.extmem = extsize;
  CopyMemory(pc98->system->timing.dipsw, pConfig->dipsw, 3);

  // サウンドボードの接続
  pc98->system->timing.sound = (SOUNDID)pConfig->SOUND_SW;

  // その他CBUSの接続
  pc98->system->timing.device = 0;
  if (pConfig->pc9861enable) {
    pc98->system->timing.device |= PCCBUS_PC9861K;
  }
#if defined(SUPPORT_SMPU98)
  if (pConfig->smpuenable) {
    pc98->system->timing.device |= PCCBUS_SMPU98;
  } else
#endif
      if (pConfig->mpuenable) {
    pc98->system->timing.device |= PCCBUS_MPU98;
  }
}

// --------------------------------------------------------------------------

#if !defined(DISABLE_SOUND)
static void sound_init(void) {
  UINT rate;

  rate = pc98->system->config.samplingrate;
  if (sound_create(rate, pc98->system->config.delayms) != SUCCESS) {
    rate = 0;
  }
  beep_initialize(rate);
  beep_setvol(pc98->system->config.BEEP_VOL);
  tms3631_initialize(rate);
  tms3631_setvol(pc98->system->config.vol14);
  opngen_initialize(rate);
  opngen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
  psggen_initialize(rate);
  psggen_setvol(pc98->system->config.vol_ssg * pc98->system->config.vol_master / 100);
  rhythm_initialize(rate);
  rhythm_setvol(pc98->system->config.vol_rhythm * pc98->system->config.vol_master / 100);
  adpcm_initialize(rate);
  adpcm_setvol(pc98->system->config.vol_adpcm * pc98->system->config.vol_master / 100);
  ymzadpcm_initialize(rate);
  ymzadpcm_setvol(pc98->system->config.vol_adpcm * pc98->system->config.vol_master / 100);
  pcm86gen_initialize(rate);
  pcm86gen_setvol(pc98->system->config.vol_pcm * pc98->system->config.vol_master / 100);
  cs4231_initialize(rate);
  amd98_initialize(rate);
  oplgen_initialize(rate);
  oplgen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
}

static void sound_term(void) {

  pc98->playing = FALSE;
  amd98_deinitialize();
  rhythm_deinitialize();
  beep_deinitialize();
  sound_destroy();
}
#endif

void pccore_setdefault(void) {
  static const NP2CFG def = {
      0,
      1,
      0,
      32,
      0,
      0,
      0x40,
      0,
      0,
      0,
      0,
      {0x3e, 0xe3, 0x7b},
      0,
      0,
      0,
      {1, 1, 6, 1, 8, 1},
      128,
      0x00,
      1,
      1,
#if defined(SUPPORT_IDEIO)
      0xD8,
#endif
      OEMTEXT("VX"),
      PCBASECLOCK25,
      PCBASEMULTIPLE,
      1,
      {0x48, 0x05, 0x04, 0x08, 0x01, 0x00, 0x00, 0x6e},
      1,
      13,
      2,
      1,
      0x000000,
      0xffffff,
      44100,
      93,
      4,
      0,
      {0, 0, 0},
      0xd1,
      0x7f,
      0xd1,
      0,
      0,
      1,
      0x0188,
      0x80,
      3,
      12,
      12,
      0xff,
      0,
      0x70,
      1,
      3,
      0x0188, 3, 12, 1, 1,
      3,
      {0x0c, 0x0c, 0x08, 0x06, 0x03, 0x0c},
      100,
      64,
      64,
      64,
      64,
      64,
      128, // vol_midi
      1,
      0x82,
      0,
#if defined(SUPPORT_SMPU98)
      0,
      0x82,
      0,
#endif
      0,
      {0x17, 0x04, 0x17},
      {0x0c, 0x0c, 0x02, 0x10, 0x3f, 0x3f},
      3,
      0,
      50,
      0,
      0,
      1,
      0,
      0,
      {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
#if defined(SUPPORT_IDEIO)
      {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
      {SXSIDEV_HDD, SXSIDEV_CDROM, SXSIDEV_HDD, SXSIDEV_HDD},
      {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
#else
      {OEMTEXT(""), OEMTEXT("")},
#endif
#if defined(SUPPORT_SCSI)
      {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
#endif
      OEMTEXT(""),
      OEMTEXT(""),
      OEMTEXT(""),
#if defined(SUPPORT_VGA_MODEX)
      0,
#endif
#if defined(SUPPORT_PCI)
      0,
      0,
      0,
#endif
#if defined(SUPPORT_STATSAVE)
      0,
#endif
      0,
      0,
      0,
      0xff00,
      0,
      0,
      0,
      1,
      CPU_VENDOR,
      CPU_FAMILY,
      CPU_MODEL,
      CPU_STEPPING,
      CPU_FEATURES,
      CPU_FEATURES_EX,
      CPU_BRAND_STRING,
      OEMTEXT(""),
      OEMTEXT(""),
      CPU_BRAND_ID_AUTO,
      CPU_FEATURES_ECX,
      CPU_FEATURES_EX_ECX,
      CPU_EFLAGS_MASK,
      FPU_TYPE_SOFTFLOAT,
#if defined(SUPPORT_FAST_MEMORYCHECK)
      1,
#endif
      0,
      1,
      1,
      0,
#if defined(SUPPORT_GAMEPORT)
      0,
      0,
#endif
      0,
      0,
      0,
      0,
      0,
#if defined(SUPPORT_NP2SCSI)
      1,
#endif
      100,
      OEMTEXT(""),
      0, 1,
      0,
      500,
      50,
  };
  pc98->system->config = def;
  pc98->system->timing = initialClock;
  pc98->system->status = initialStatus;

  /* Merge latest specifications into the working base */
  pc98->system->config.BEEP_VOL = 2; /* Mid */
  pc98->system->config.memcheckspeed = 8; /* Fast memory check: ON */
  pc98->system->config.ITF_WORK = 1; /* Ensure POST screen with BEEP */
  pc98->system->config.usecdecc = 1;

#if defined(CPUCORE_IA32)
  pc98->system->config.EXTMEM = 32; /* 32MB for NP21 */
#else
  pc98->system->config.EXTMEM = 13; /* 13MB for NP2 */
#endif

#if defined(CPUCORE_IA32)
  pc98->system->config.sysiomsk = 0xd1; /* 16bit I/O port addressing ON */
#endif

  pc98->system->config.MOTOR    = 0; /* HDD seek sound: OFF */
  pc98->system->config.MOTORVOL = 0;
  

  pc98->system->config.mpuopt = 0x82; /* E0D0, INT2 */
}

void pccore_init(void) {

  CPU_TYPE = 0;
  if (pc98->system->config.dipsw[2] & 0x80) {
    CPU_TYPE = CPUTYPE_V30;
  }

  CPU_INITIALIZE();



  pal_initlcdtable();
  pal_makelcdpal();
  pal_makeskiptable();
  dispsync_initialize();
  sxsi_initialize();

  font_initialize();
  font_load(pc98->system->config.fontfile, TRUE, pc98->system->config.fontface);
  maketext_initialize();
  makegrph_initialize();
  gdcsub_initialize();
  fddfile_initialize();

#if !defined(DISABLE_SOUND)

  fmboard_construct();
  sound_init();
#endif

  rs232c_construct();
  mpu98ii_construct();
#if defined(SUPPORT_SMPU98)
  smpu98_construct();
#endif
  pc9861k_initialize();

  iocore_create();

#if defined(SUPPORT_IDEIO)
  ideio_initialize();
#endif

}

void pccore_term(void) {

#if !defined(DISABLE_SOUND)
  sound_term();
  fmboard_destruct();
#endif

  fdd_eject(0);
  fdd_eject(1);
  fdd_eject(2);
  fdd_eject(3);

#if defined(SUPPORT_IDEIO)
  ideio_deinitialize();
#endif

  iocore_destroy();

  pc9861k_deinitialize();
#if defined(SUPPORT_SMPU98)
  smpu98_destruct();
#endif
  mpu98ii_destruct();
  rs232c_destruct();

  printif_finalize();

  hook_fontrom_flush();
  hook_fontrom_defdisable();

  sxsi_alltrash();



  CPU_SETEXTSIZE(0); // メモリ解放
  CPU_DEINITIALIZE();

}

void pccore_cfgupdate(void) {
  for (int i = 0; i < 8; i++) {
    pc98->system->config.memsw[i] = pc98->ram[MEMX_MSW + i * 4];
  }
  memcpy(pc98->system->config.dipsw, pc98->system->timing.dipsw, 3);
}

/**
 * Reset the virtual machine
 */
void pccore_reset(void) {

  int i;
  BOOL epson;

  pc98->playing = FALSE;
#if !defined(DISABLE_SOUND)

  if (pc98->system->soundrenewal) {
    pc98->system->soundrenewal = 0;
    sound_term();
    sound_init();
  }
#endif
  ZeroMemory(pc98->ram, 0x110000);
  FillMemory(pc98->ram + 0xC0000, 0xE8000 - 0xC0000, 0xff); // なぞ
  ZeroMemory(pc98->ram + VRAM1_B, 0x18000);
  ZeroMemory(pc98->ram + VRAM1_E, 0x08000);
  ZeroMemory(pc98->ram + FONT_ADRS, 0x08000);

  // メモリスイッチ
  for (i = 0; i < 8; i++) {
    pc98->ram[0xa3fe2 + i * 4] = pc98->system->config.memsw[i];
  }

#if defined(CPUCORE_IA32)
  if (pc98->system->config.cpu_family == CPU_80386_FAMILY &&
      pc98->system->config.cpu_model == CPU_80386_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_80386);
  } else if (pc98->system->config.cpu_family == CPU_I486SX_FAMILY &&
             pc98->system->config.cpu_model == CPU_I486SX_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_I486SX);
  } else if (pc98->system->config.cpu_family == CPU_I486DX_FAMILY &&
             pc98->system->config.cpu_model == CPU_I486DX_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_I486DX);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM);
  } else if (pc98->system->config.cpu_family == CPU_MMX_PENTIUM_FAMILY &&
             pc98->system->config.cpu_model == CPU_MMX_PENTIUM_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_MMX_PENTIUM);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_PRO_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_PRO_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_PRO);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_II_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_II_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_II);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_III_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_III_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_III);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_M_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_M_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_M);
  } else if (pc98->system->config.cpu_family == CPU_PENTIUM_4_FAMILY &&
             pc98->system->config.cpu_model == CPU_PENTIUM_4_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_4);
  } else if (pc98->system->config.cpu_family == CPU_CORE_2_DUO_FAMILY &&
             pc98->system->config.cpu_model == CPU_CORE_2_DUO_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_CORE_2_DUO);
  } else if (pc98->system->config.cpu_family == CPU_CORE_2_DUOW_FAMILY &&
             pc98->system->config.cpu_model == CPU_CORE_2_DUOW_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_CORE_2_DUOW);
  } else if (pc98->system->config.cpu_family == CPU_CORE_I_FAMILY &&
             pc98->system->config.cpu_model == CPU_CORE_I_MODEL &&
             !(pc98->system->config.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_CORE_I);

  } else if (pc98->system->config.cpu_family == CPU_AMD_K6_2_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K6_2_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_2);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K6_III_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K6_III_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_III);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K7_ATHLON_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K7_ATHLON_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K7_ATHLON_XP_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K7_ATHLON_XP_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON_XP);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K8_ATHLON_64_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K8_ATHLON_64_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K8_ATHLON_64);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K8_ATHLON_64X2_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K8_ATHLON_64X2_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K8_ATHLON_64X2);
  } else if (pc98->system->config.cpu_family == CPU_AMD_K10_PHENOM_FAMILY &&
             pc98->system->config.cpu_model == CPU_AMD_K10_PHENOM_MODEL) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K10_PHENOM);

  } else if (pc98->system->config.cpu_family == 0 && pc98->system->config.cpu_model == 0 &&
             pc98->system->config.cpu_stepping == 0 && pc98->system->config.cpu_feature == 0) {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_NEKOPRO);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_NEKOPRO2);
  } else {
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_NEKOPRO);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_NEKOPRO);
  }
#if defined(CPUCORE_IA32)
  if (strlen(pc98->system->config.cpu_vendor_o) != 0) {
    memset(pc98->system->config.cpu_vendor, 0, 12);
    strcpy(pc98->system->config.cpu_vendor, pc98->system->config.cpu_vendor_o);
    // 字数が足りない時スペースで埋める
    for (i = 0; i < 12; i++) {
      if (pc98->system->config.cpu_vendor[i] == '\0') {
        pc98->system->config.cpu_vendor[i] = ' ';
      }
    }
    pc98->system->config.cpu_vendor[12] = '\0';
  }
  if (strlen(pc98->system->config.cpu_brandstring_o) != 0) {
    memset(pc98->system->config.cpu_brandstring, 0, 48);
    strcpy(pc98->system->config.cpu_brandstring, pc98->system->config.cpu_brandstring_o);
    // 最後に1文字スペースを入れる
    strcat(pc98->system->config.cpu_brandstring, " ");
  }
#endif
  strcpy(pc98->cpu->id.cpu_vendor, pc98->system->config.cpu_vendor);
  if (pc98->system->config.cpu_family == 0 && pc98->system->config.cpu_model == 0 &&
      pc98->system->config.cpu_stepping == 0 && pc98->system->config.cpu_feature == 0 &&
      pc98->system->config.cpu_feature_ex == 0) {
    // 設定に関係なく全部使えるようにする
    pc98->cpu->id.cpu_family = CPU_FAMILY;
    pc98->cpu->id.cpu_model = CPU_MODEL;
    pc98->cpu->id.cpu_stepping = CPU_STEPPING;
    pc98->cpu->id.cpu_feature = CPU_FEATURES_ALL;
    pc98->cpu->id.cpu_feature_ex = CPU_FEATURES_EX_ALL;
    pc98->cpu->id.cpu_feature_ecx = CPU_FEATURES_ECX_ALL;
    pc98->cpu->id.cpu_feature_ex_ecx = CPU_FEATURES_EX_ECX_ALL;
    pc98->cpu->id.cpu_eflags_mask = 0;
    pc98->cpu->id.cpu_brandid = 0;
  } else {
    pc98->cpu->id.cpu_family = pc98->system->config.cpu_family;
    pc98->cpu->id.cpu_model = pc98->system->config.cpu_model;
    pc98->cpu->id.cpu_stepping = pc98->system->config.cpu_stepping;
    pc98->cpu->id.cpu_feature = CPU_FEATURES_ALL & pc98->system->config.cpu_feature;
    pc98->cpu->id.cpu_feature_ex = CPU_FEATURES_EX_ALL & pc98->system->config.cpu_feature_ex;
    pc98->cpu->id.cpu_feature_ecx = CPU_FEATURES_ECX_ALL & pc98->system->config.cpu_feature_ecx;
    pc98->cpu->id.cpu_feature_ex_ecx =
        CPU_FEATURES_EX_ECX_ALL & pc98->system->config.cpu_feature_ex_ecx;
    pc98->cpu->id.cpu_eflags_mask = (AC_FLAG)&pc98->system->config.cpu_eflags_mask;
    pc98->cpu->id.cpu_brandid = pc98->system->config.cpu_brandid;
  }
  strcpy(pc98->cpu->id.cpu_brandstring, pc98->system->config.cpu_brandstring);

  // BrandID自動設定（過去バージョンとの互換維持用）
  if (pc98->cpu->id.cpu_brandid == CPU_BRAND_ID_AUTO) {
    if (strncmp(pc98->cpu->id.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_III, 27) ==
        0) {
      CPU_EBX = 0x2;
    } else if (strncmp(pc98->cpu->id.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_M,
                       27) == 0) {
      CPU_EBX = 0x16;
    } else if (strncmp(pc98->cpu->id.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_4,
                       27) == 0) {
      CPU_EBX = 0x9;
    } else {
      CPU_EBX = 0;
    }
  }

  // mov cs,xx許可フラグ
  pc98->cpu->id.allow_movCS = pc98->system->config.allowMOVCS;

  // ia32reset initializes x87 and binds its opcodes after CPUID is set.
  pc98->cpu->id.fpu_type = FPU_TYPE_SOFTFLOAT;
#endif

  pccore_set(&pc98->system->config);
#if defined(SUPPORT_BMS)
  bmsio_set();
#endif
  nevent_allreset();

  CPU_RESET();
  CPU_SETEXTSIZE((UINT32)pc98->system->timing.extmem);

  epson = (pc98->system->timing.model & PCMODEL_EPSON) ? TRUE : FALSE;
  if (epson || pc98->system->config.useram_d) {
    /* enable RAM (D0000-DFFFF) */
    CPU_RAM_D000 = 0xffff;
  }
  font_setchargraph(epson);

  // HDDセット
  diskdrv_hddbind();
  // SASI/IDEどっち？
#if defined(SUPPORT_SCSI)
  if (sxsi_isscsi()) {
    pc98->system->timing.hddif |= PCHDD_SCSI;
    TRACEOUT(("supported SCSI"));
  }
#endif

  sound_changeclock();
  beep_changeclock();
  sound_reset();

  fddfile_reset2dmode();
  bios0x18_16(0x20, 0xe1);

  iocore_reset(&pc98->system->config); // サウンドでpicを呼ぶので…
  cbuscore_reset(&pc98->system->config);
  fmboard_reset(&pc98->system->config, pc98->system->timing.sound);

  MEMM_ARCH((epson) ? 1 : 0);
  iocore_build();
  iocore_bind();
  cbuscore_bind();
  fmboard_bind();

  fddmtr_initialize();
  calendar_initialize();
  vram_initialize();

  pal_change(1);

  bios_initialize();

  CS_BASE = 0xf0000;
  CPU_CS = 0xf000;
  CPU_IP = 0xfff0;

  CPU_CLEARPREFETCH();

  pc98->playing = TRUE;

  // キーボードリセット
  keystat_initialize();
}

void pccore_postevent(UINT32 event) { // yet!

  (void)event;
}

#if defined(CPUCORE_IA32)
int GetCpuTypeIndex() {
  if ((CPU_FEATURES_ALL & CPU_FEATURES_80386) != CPU_FEATURES_80386)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_80386_FAMILY &&
      pc98->system->config.cpu_model == CPU_80386_MODEL &&
      pc98->system->config.cpu_stepping == CPU_80386_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_80386 &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_80386 &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) == CPU_FEATURES_EX_80386 &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_80386) {
    return 1;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_I486SX) != CPU_FEATURES_I486SX)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_I486SX_FAMILY &&
      pc98->system->config.cpu_model == CPU_I486SX_MODEL &&
      pc98->system->config.cpu_stepping == CPU_I486SX_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_I486SX &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_I486SX &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) == CPU_FEATURES_EX_I486SX &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_I486SX) {
    return 2;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_I486DX) != CPU_FEATURES_I486DX)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_I486DX_FAMILY &&
      pc98->system->config.cpu_model == CPU_I486DX_MODEL &&
      pc98->system->config.cpu_stepping == CPU_I486DX_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_I486DX &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_I486DX &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) == CPU_FEATURES_EX_I486DX &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_I486DX) {
    return 3;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM) != CPU_FEATURES_PENTIUM)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM) {
    return 4;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_MMX_PENTIUM) != CPU_FEATURES_MMX_PENTIUM)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_MMX_PENTIUM_FAMILY &&
      pc98->system->config.cpu_model == CPU_MMX_PENTIUM_MODEL &&
      pc98->system->config.cpu_stepping == CPU_MMX_PENTIUM_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_MMX_PENTIUM &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_MMX_PENTIUM &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_MMX_PENTIUM &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_MMX_PENTIUM) {
    return 5;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM_PRO) != CPU_FEATURES_PENTIUM_PRO)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_PRO_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_PRO_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_PRO_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM_PRO &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM_PRO &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM_PRO &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM_PRO) {
    return 6;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM_II) != CPU_FEATURES_PENTIUM_II)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_II_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_II_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_II_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM_II &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM_II &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM_II &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM_II) {
    return 7;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM_III) != CPU_FEATURES_PENTIUM_III)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_III_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_III_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_III_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM_III &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM_III &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM_III &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM_III) {
    return 8;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM_M) != CPU_FEATURES_PENTIUM_M)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_M_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_M_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_M_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM_M &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM_M &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM_M &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM_M) {
    return 9;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_PENTIUM_4) != CPU_FEATURES_PENTIUM_4)
    goto AMDCPUCheck;
  if (pc98->system->config.cpu_family == CPU_PENTIUM_4_FAMILY &&
      pc98->system->config.cpu_model == CPU_PENTIUM_4_MODEL &&
      pc98->system->config.cpu_stepping == CPU_PENTIUM_4_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_PENTIUM_4 &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_PENTIUM_4 &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_PENTIUM_4 &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_PENTIUM_4) {
    return 10;
  }

AMDCPUCheck:
  if ((CPU_FEATURES_ALL & CPU_FEATURES_AMD_K6_2) != CPU_FEATURES_AMD_K6_2 ||
      (CPU_FEATURES_EX_ALL & CPU_FEATURES_EX_AMD_K6_2) !=
          CPU_FEATURES_EX_AMD_K6_2)
    goto NekoCPUCheck;
  if (pc98->system->config.cpu_family == CPU_AMD_K6_2_FAMILY &&
      pc98->system->config.cpu_model == CPU_AMD_K6_2_MODEL &&
      pc98->system->config.cpu_stepping == CPU_AMD_K6_2_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_AMD_K6_2 &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_AMD_K6_2 &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_AMD_K6_2 &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_AMD_K6_2) {
    return 15;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_AMD_K6_III) != CPU_FEATURES_AMD_K6_III ||
      (CPU_FEATURES_EX_ALL & CPU_FEATURES_EX_AMD_K6_III) !=
          CPU_FEATURES_EX_AMD_K6_III)
    goto NekoCPUCheck;
  if (pc98->system->config.cpu_family == CPU_AMD_K6_III_FAMILY &&
      pc98->system->config.cpu_model == CPU_AMD_K6_III_MODEL &&
      pc98->system->config.cpu_stepping == CPU_AMD_K6_III_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_AMD_K6_III &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_AMD_K6_III &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_AMD_K6_III &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_AMD_K6_III) {
    return 16;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_AMD_K7_ATHLON) !=
          CPU_FEATURES_AMD_K7_ATHLON ||
      (CPU_FEATURES_EX_ALL & CPU_FEATURES_EX_AMD_K7_ATHLON) !=
          CPU_FEATURES_EX_AMD_K7_ATHLON)
    goto NekoCPUCheck;
  if (pc98->system->config.cpu_family == CPU_AMD_K7_ATHLON_FAMILY &&
      pc98->system->config.cpu_model == CPU_AMD_K7_ATHLON_MODEL &&
      pc98->system->config.cpu_stepping == CPU_AMD_K7_ATHLON_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) == CPU_FEATURES_AMD_K7_ATHLON &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_AMD_K7_ATHLON &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_AMD_K7_ATHLON &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_AMD_K7_ATHLON) {
    return 17;
  }
  if ((CPU_FEATURES_ALL & CPU_FEATURES_AMD_K7_ATHLON_XP) !=
          CPU_FEATURES_AMD_K7_ATHLON_XP ||
      (CPU_FEATURES_EX_ALL & CPU_FEATURES_EX_AMD_K7_ATHLON_XP) !=
          CPU_FEATURES_EX_AMD_K7_ATHLON_XP)
    goto NekoCPUCheck;
  if (pc98->system->config.cpu_family == CPU_AMD_K7_ATHLON_XP_FAMILY &&
      pc98->system->config.cpu_model == CPU_AMD_K7_ATHLON_XP_MODEL &&
      pc98->system->config.cpu_stepping == CPU_AMD_K7_ATHLON_XP_STEPPING &&
      (pc98->system->config.cpu_feature & CPU_FEATURES_ALL) ==
          CPU_FEATURES_AMD_K7_ATHLON_XP &&
      (pc98->system->config.cpu_feature_ecx & CPU_FEATURES_ECX_ALL) ==
          CPU_FEATURES_ECX_AMD_K7_ATHLON_XP &&
      (pc98->system->config.cpu_feature_ex & CPU_FEATURES_EX_ALL) ==
          CPU_FEATURES_EX_AMD_K7_ATHLON_XP &&
      pc98->system->config.cpu_eflags_mask == CPU_EFLAGS_MASK_AMD_K7_ATHLON_XP) {
    return 18;
  }

NekoCPUCheck:
  if (pc98->system->config.cpu_family == 0 && pc98->system->config.cpu_model == 0 &&
      pc98->system->config.cpu_stepping == 0 && pc98->system->config.cpu_feature == 0 &&
      pc98->system->config.cpu_feature_ex == 0) {
    return 255;
  }
  return 0;
}
int SetCpuTypeIndex(UINT index) {
  switch (index) {
  case 1:
    pc98->system->config.cpu_family = CPU_80386_FAMILY;
    pc98->system->config.cpu_model = CPU_80386_MODEL;
    pc98->system->config.cpu_stepping = CPU_80386_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_80386;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_80386;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_80386;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_80386;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_80386);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_80386;
    break;
  case 2:
    pc98->system->config.cpu_family = CPU_I486SX_FAMILY;
    pc98->system->config.cpu_model = CPU_I486SX_MODEL;
    pc98->system->config.cpu_stepping = CPU_I486SX_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_I486SX;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_I486SX;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_I486SX;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_I486SX;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_I486SX);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_I486SX;
    break;
  case 3:
    pc98->system->config.cpu_family = CPU_I486DX_FAMILY;
    pc98->system->config.cpu_model = CPU_I486DX_MODEL;
    pc98->system->config.cpu_stepping = CPU_I486DX_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_I486DX;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_I486DX;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_I486DX;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_I486DX;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_I486DX);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_I486DX;
    break;
  case 4:
    pc98->system->config.cpu_family = CPU_PENTIUM_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM;
    break;
  case 5:
    pc98->system->config.cpu_family = CPU_MMX_PENTIUM_FAMILY;
    pc98->system->config.cpu_model = CPU_MMX_PENTIUM_MODEL;
    pc98->system->config.cpu_stepping = CPU_MMX_PENTIUM_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_MMX_PENTIUM;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_MMX_PENTIUM;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_MMX_PENTIUM;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_MMX_PENTIUM;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_MMX_PENTIUM);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_MMX_PENTIUM;
    break;
  case 6:
    pc98->system->config.cpu_family = CPU_PENTIUM_PRO_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_PRO_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_PRO_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM_PRO;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM_PRO;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM_PRO;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM_PRO;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_PRO);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM_PRO;
    break;
  case 7:
    pc98->system->config.cpu_family = CPU_PENTIUM_II_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_II_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_II_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM_II;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM_II;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM_II;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM_II;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_II);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM_II;
    break;
  case 8:
    pc98->system->config.cpu_family = CPU_PENTIUM_III_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_III_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_III_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM_III;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM_III;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM_III;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM_III;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_III);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM_III;
    break;
  case 9:
    pc98->system->config.cpu_family = CPU_PENTIUM_M_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_M_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_M_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM_M;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM_M;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM_M;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM_M;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_M);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM_M;
    break;
  case 10:
    pc98->system->config.cpu_family = CPU_PENTIUM_4_FAMILY;
    pc98->system->config.cpu_model = CPU_PENTIUM_4_MODEL;
    pc98->system->config.cpu_stepping = CPU_PENTIUM_4_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_PENTIUM_4;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_PENTIUM_4;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_PENTIUM_4;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_PENTIUM_4;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_INTEL);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_4);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_PENTIUM_4;
    break;
  case 15:
    pc98->system->config.cpu_family = CPU_AMD_K6_2_FAMILY;
    pc98->system->config.cpu_model = CPU_AMD_K6_2_MODEL;
    pc98->system->config.cpu_stepping = CPU_AMD_K6_2_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_AMD_K6_2;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_AMD_K6_2;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_AMD_K6_2;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_AMD_K6_2;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_2);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_AMD_K6_2;
    break;
  case 16:
    pc98->system->config.cpu_family = CPU_AMD_K6_III_FAMILY;
    pc98->system->config.cpu_model = CPU_AMD_K6_III_MODEL;
    pc98->system->config.cpu_stepping = CPU_AMD_K6_III_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_AMD_K6_III;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_AMD_K6_III;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_AMD_K6_III;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_AMD_K6_III;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_III);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_AMD_K6_III;
    break;
  case 17:
    pc98->system->config.cpu_family = CPU_AMD_K7_ATHLON_FAMILY;
    pc98->system->config.cpu_model = CPU_AMD_K7_ATHLON_MODEL;
    pc98->system->config.cpu_stepping = CPU_AMD_K7_ATHLON_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_AMD_K7_ATHLON;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_AMD_K7_ATHLON;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_AMD_K7_ATHLON;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_AMD_K7_ATHLON;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_AMD_K7_ATHLON;
    break;
  case 18:
    pc98->system->config.cpu_family = CPU_AMD_K7_ATHLON_XP_FAMILY;
    pc98->system->config.cpu_model = CPU_AMD_K7_ATHLON_XP_MODEL;
    pc98->system->config.cpu_stepping = CPU_AMD_K7_ATHLON_XP_STEPPING;
    pc98->system->config.cpu_feature = CPU_FEATURES_AMD_K7_ATHLON_XP;
    pc98->system->config.cpu_feature_ecx = CPU_FEATURES_ECX_AMD_K7_ATHLON_XP;
    pc98->system->config.cpu_feature_ex = CPU_FEATURES_EX_AMD_K7_ATHLON_XP;
    pc98->system->config.cpu_eflags_mask = CPU_EFLAGS_MASK_AMD_K7_ATHLON_XP;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_AMD);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON_XP);
    pc98->system->config.cpu_brandid = CPU_BRAND_ID_AMD_K7_ATHLON_XP;
    break;
  case 255: // 全機能使用可能
    pc98->system->config.cpu_family = 0;
    pc98->system->config.cpu_model = 0;
    pc98->system->config.cpu_stepping = 0;
    pc98->system->config.cpu_feature = 0;
    pc98->system->config.cpu_feature_ecx = 0;
    pc98->system->config.cpu_feature_ex = 0;
    pc98->system->config.cpu_eflags_mask = 0;
    strcpy(pc98->system->config.cpu_vendor, CPU_VENDOR_NEKOPRO);
    strcpy(pc98->system->config.cpu_brandstring, CPU_BRAND_STRING_NEKOPRO);
    pc98->system->config.cpu_brandid = 0;
    break;
  default:
    return 0;
  }
  return 0;
}
#endif
