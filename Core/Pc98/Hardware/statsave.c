/**
 * @file	statsave.c
 * @brief	Implementation of State save
 */

#include <compiler.h>
#include <pccore.h>
#include <io/iocore.h>

#include "mousemng.h"
#include <cbus/cbuscore.h>
#include <cbus/cbuspnp.h>
#include <cbus/ideio.h>
#include <cbus/mpu98ii.h>
#include <cbus/pc9861k.h>
#include <cbus/sasiio.h>
#include <cbus/scsiio.h>
#include <commng.h>
#include <common/strres.h>
#include <cpucore.h>
#include <dosio.h>
#include <io/gdc_sub.h>
#include <scrnmng.h>
#include <statsave.h>
#include <timemng.h>


#if defined(SUPPORT_SMPU98)
#include <cbus/smpu98.h>
#endif
#include <bios/bios.h>
#include <cbus/amd98.h>
#include <cbus/board14.h>
#include <cbus/boardws.h>
#include <sound/fmboard.h>
#include <sound/sound.h>
#include <vram/maketext.h>
#include <vram/palettes.h>
#include <vram/vram.h>


#include <diskimage/fddfile.h>
#include <fdd/fdd_mtr.h>
#include <fdd/sxsi.h>
#include <font/font.h>
#include <generic/hostdrv.h>
#include <generic/keydisp.h>
#include <sound/beep.h>

#include <calendar.h>
#include <io/bmsio.h>
#include <keystat.h>

#if defined(CPUCORE_IA32)
#include <ia32/instructions/fpu/fp.h>
#endif
#if defined(BIOS_IO_EMULATION)
#include <bios/bios.h>
#endif

#if defined(MACOS)
#define CRCONST str_cr
#else
#define CRCONST str_lf
#endif

typedef struct {
  char name[16];
  char vername[28];
  UINT32 ver;
} NP2FHDR;

typedef struct {
  char index[10];
  UINT16 ver;
  UINT32 size;
} NP2FENT;

/**
 * @brief handle
 */
struct TagStatFlagHandle {
  NP2FENT hdr;
  UINT pos;
  OEMCHAR *err;
  int errlen;
};
typedef struct TagStatFlagHandle _STFLAGH; /* define */

enum {
  STATFLAG_BIN = 0,
  STATFLAG_TERM,
  STATFLAG_COM,
  STATFLAG_DMA,
  STATFLAG_EGC,
  STATFLAG_EPSON,
  STATFLAG_EVT,
  STATFLAG_EXT,
  STATFLAG_REPEAT,
  STATFLAG_FM,
  STATFLAG_GIJ,
  STATFLAG_MEM,
#if defined(SUPPORT_BMS)
  STATFLAG_BMS,
#endif
  STATFLAG_BEEP_RING,
  STATFLAG_HDRVNT,
  STATFLAG_NPDISP,
  STATFLAG_GA1280A,
  STATFLAG_HDRV9X,
  STATFLAG_MASK = 0x3fff,

  STATFLAG_BWD_COMPATIBLE =
      0x4000, // このフラグが立っているとき、古いバージョンのステートセーブと互換性がある（足りないデータは0で埋められるので注意する）いまのところSTATFLAG_BINのみサポート
  STATFLAG_FWD_COMPATIBLE =
      0x8000, // このフラグが立っているとき、新しいバージョンのステートセーブと互換性がある（足りないデータは無かったことになるので注意する）いまのところSTATFLAG_BINのみサポート
};

typedef struct {
  UINT32 id;
  void *proc;
} PROCTBL;

typedef struct {
  UINT32 id;
  NEVENTID num;
} ENUMTBL;

#define PROCID(a, b, c, d) (((d) << 24) + ((c) << 16) + ((b) << 8) + (a))
#define PROC2NUM(a, b) proc2num(&(a), (b), sizeof(b) / sizeof(PROCTBL))
#define NUM2PROC(a, b) num2proc(&(a), (b), sizeof(b) / sizeof(PROCTBL))

void cdchange_timeoutproc(NEVENTITEM item);
#include "statsave.tbl"


// ----

#include <Pc98StateStream.h>

enum { SFFILEH_WRITE = 0x0001, SFFILEH_BLOCK = 0x0002, SFFILEH_ERROR = 0x0004 };

typedef struct {
  _STFLAGH sfh;
  UINT stat;
  Pc98StateStream *fh;
  UINT secpos;
  NP2FHDR f;
} _SFFILEH, *SFFILEH;

static SFFILEH statflag_open(Pc98StateStream *fh) {
  SFFILEH ret = (SFFILEH)_MALLOC(sizeof(_SFFILEH), "Pc98State");
  if (!ret) {
    return NULL;
  }
  ZeroMemory(ret, sizeof(_SFFILEH));
  if (state_read(fh, &ret->f, sizeof(NP2FHDR)) != sizeof(NP2FHDR) ||
      memcmp(&ret->f, &np2flagdef, sizeof(np2flagdef))) {
    _MFREE(ret);
    return NULL;
  }
  ret->fh = fh;
  ret->secpos = sizeof(NP2FHDR);
  return ret;
}

static int statflag_closesection(SFFILEH sffh) {

  UINT leng;
  UINT8 zero[16];

  if (sffh == NULL) {
    goto sfcs_err1;
  }
  if (sffh->stat == (SFFILEH_BLOCK | SFFILEH_WRITE)) {
    leng = (0 - sffh->sfh.hdr.size) & 15;
    if (leng) {
      ZeroMemory(zero, sizeof(zero));
      if (state_write(sffh->fh, zero, leng) != leng) {
        goto sfcs_err2;
      }
    }
    if ((state_seek(sffh->fh, (long)sffh->secpos) !=
         (long)sffh->secpos) ||
        (state_write(sffh->fh, &sffh->sfh.hdr, sizeof(sffh->sfh.hdr)) !=
         sizeof(sffh->sfh.hdr))) {
      goto sfcs_err2;
    }
  }
  if (sffh->stat & SFFILEH_BLOCK) {
    sffh->stat &= ~SFFILEH_BLOCK;
    sffh->secpos += sizeof(sffh->sfh.hdr) + ((sffh->sfh.hdr.size + 15) & (~15));
    if (state_seek(sffh->fh, (long)sffh->secpos) !=
        (long)sffh->secpos) {
      goto sfcs_err2;
    }
  }
  return (STATFLAG_SUCCESS);

sfcs_err2:
  sffh->stat = SFFILEH_ERROR;

sfcs_err1:
  return (STATFLAG_FAILURE);
}

static int statflag_readsection(SFFILEH sffh) {

  int ret;

  ret = statflag_closesection(sffh);
  if (ret != STATFLAG_SUCCESS) {
    return (ret);
  }
  if ((sffh->stat == 0) &&
      (state_read(sffh->fh, &sffh->sfh.hdr, sizeof(sffh->sfh.hdr)) ==
       sizeof(sffh->sfh.hdr))) {
    if (sffh->sfh.hdr.size > state_remaining(sffh->fh)) return STATFLAG_FAILURE;
    sffh->stat = SFFILEH_BLOCK;
    sffh->sfh.pos = 0;
    return (STATFLAG_SUCCESS);
  }
  sffh->stat = SFFILEH_ERROR;
  return (STATFLAG_FAILURE);
}

int statflag_read(STFLAGH sfh, void *buf, UINT size) {

  if ((sfh == NULL) || (buf == NULL) || (sfh->pos > sfh->hdr.size || size > sfh->hdr.size - sfh->pos)) {
    goto sfr_err;
  }
  if (size) {
    if (state_read(((SFFILEH)sfh)->fh, buf, size) != size) {
      goto sfr_err;
    }
    sfh->pos += size;
  }
  return (STATFLAG_SUCCESS);

sfr_err:
  return (STATFLAG_FAILURE);
}

static SFFILEH statflag_create(Pc98StateStream *fh) {
  SFFILEH ret = (SFFILEH)_MALLOC(sizeof(_SFFILEH), "Pc98State");
  if (!ret) {
    return NULL;
  }
  if (state_write(fh, &np2flagdef, sizeof(NP2FHDR)) != sizeof(NP2FHDR)) {
    _MFREE(ret);
    return NULL;
  }
  ZeroMemory(ret, sizeof(_SFFILEH));
  ret->stat = SFFILEH_WRITE;
  ret->fh = fh;
  ret->secpos = sizeof(NP2FHDR);
  return ret;
}

static int statflag_createsection(SFFILEH sffh, const SFENTRY *tbl) {

  int ret;

  ret = statflag_closesection(sffh);
  if (ret != STATFLAG_SUCCESS) {
    return (ret);
  }
  if (sffh->stat != SFFILEH_WRITE) {
    sffh->stat = SFFILEH_ERROR;
    return (STATFLAG_FAILURE);
  }
  CopyMemory(sffh->sfh.hdr.index, tbl->index, sizeof(sffh->sfh.hdr.index));
  sffh->sfh.hdr.ver = tbl->ver;
  sffh->sfh.hdr.size = 0;
  return (STATFLAG_SUCCESS);
}

int statflag_write(STFLAGH sfh, const void *buf, UINT size) {

  SFFILEH sffh;

  if (sfh == NULL) {
    goto sfw_err1;
  }
  sffh = (SFFILEH)sfh;
  if (!(sffh->stat & SFFILEH_WRITE)) {
    goto sfw_err2;
  }
  if (!(sffh->stat & SFFILEH_BLOCK)) {
    sffh->stat |= SFFILEH_BLOCK;
    sfh->pos = 0;
    if (state_write(sffh->fh, &sfh->hdr, sizeof(sfh->hdr)) != sizeof(sfh->hdr)) {
      goto sfw_err2;
    }
  }
  if (size) {
    if ((buf == NULL) || (state_write(sffh->fh, buf, size) != size)) {
      goto sfw_err2;
    }
    sfh->pos += size;
    if (sfh->hdr.size < sfh->pos) {
      sfh->hdr.size = sfh->pos;
    }
  }
  return (STATFLAG_SUCCESS);

sfw_err2:
  sffh->stat = SFFILEH_ERROR;

sfw_err1:
  return (STATFLAG_FAILURE);
}

static void statflag_close(SFFILEH sffh) {

  if (sffh) {
    statflag_closesection(sffh);
    _MFREE(sffh);
  }
}

void statflag_seterr(STFLAGH sfh, const OEMCHAR *str) {

  if ((sfh) && (sfh->errlen)) {
    milstr_ncat(sfh->err, str, sfh->errlen);
    milstr_ncat(sfh->err, CRCONST, sfh->errlen);
  }
}

// ---- function

// 関数ポインタを intに変更。
static BRESULT proc2num(void *func, const PROCTBL *tbl, int size) {

  int i;

  for (i = 0; i < size; i++) {
    if (*(INTPTR *)func == (INTPTR)tbl->proc) {
      *(INTPTR *)func = (INTPTR)tbl->id;
      return (SUCCESS);
    }
    tbl++;
  }
  return (FAILURE);
}

static BRESULT num2proc(void *func, const PROCTBL *tbl, int size) {

  int i;

  for (i = 0; i < size; i++) {
    if (*(INTPTR *)func == (INTPTR)tbl->id) {
      *(INTPTR *)func = (INTPTR)tbl->proc;
      return (SUCCESS);
    }
    tbl++;
  }
  return (FAILURE);
}

// ---- common

static int flagsave_common(STFLAGH sfh, const SFENTRY *tbl) {

  // Only a format in progress owns the track buffer. Never save cached sectors.
  if (tbl->arg1 == pc98->floppy->d88trk.buf && !pc98->floppy->formating) {
    static const UINT8 emptyTrack[sizeof(pc98->floppy->d88trk.buf)] = {0};
    return statflag_write(sfh, emptyTrack, sizeof(emptyTrack));
  }
  return (statflag_write(sfh, tbl->arg1, tbl->arg2));
}

static int flagload_common(STFLAGH sfh, const SFENTRY *tbl) {

  memset(tbl->arg1, 0, tbl->arg2);
  return (statflag_read(sfh, tbl->arg1, MIN(tbl->arg2, sfh->hdr.size)));
}

// ---- memory

static int flagsave_mem(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = statflag_write(sfh, pc98->ram, 0x110000);
  ret |= statflag_write(sfh, pc98->ram + VRAM1_B, 0x18000);
  ret |= statflag_write(sfh, pc98->ram + VRAM1_E, 0x8000);
  (void)tbl;
  return (ret);
}

static int flagload_mem(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = statflag_read(sfh, pc98->ram, 0x110000);
  ret |= statflag_read(sfh, pc98->ram + VRAM1_B, 0x18000);
  ret |= statflag_read(sfh, pc98->ram + VRAM1_E, 0x8000);
  (void)tbl;
  return (ret);
}

// ---- dma

static int flagsave_dma(STFLAGH sfh, const SFENTRY *tbl) {

  int i;
  _DMAC dmabak;

  dmabak = pc98->io->dmac;
  // Only the first four channels have callback IDs in the old state format.
  for (i = 4; i < NELEMENTS(dmabak.dmach); i++) {
    memset(&dmabak.dmach[i].proc, 0, sizeof(DMAPROC));
  }
  for (i = 0; i < 4; i++) {
    if ((PROC2NUM(dmabak.dmach[i].proc.outproc, dmaproc)) ||
        (PROC2NUM(dmabak.dmach[i].proc.inproc, dmaproc)) ||
        (PROC2NUM(dmabak.dmach[i].proc.extproc, dmaproc))) {
      return (STATFLAG_FAILURE);
    }
  }
  (void)tbl;
  return (statflag_write(sfh, &dmabak, sizeof(dmabak)));
}

static int flagload_dma(STFLAGH sfh, const SFENTRY *tbl) {
  _DMAC saved;
  (void)tbl;
  if (statflag_read(sfh, &saved, sizeof(saved)) != STATFLAG_SUCCESS ||
      saved.devices > NELEMENTS(saved.device) || (saved.lh != 0 && saved.lh != 1)) {
    return STATFLAG_FAILURE;
  }
  for (UINT i = 0; i < saved.devices; i++) {
    if (saved.device[i].channel >= NELEMENTS(saved.dmach) || saved.device[i].device > DMADEV_CT1741) {
      return STATFLAG_FAILURE;
    }
  }
  // Device assignments determine all three callbacks for each channel.
  pc98->io->dmac = saved;
  dmac_procset();
  return STATFLAG_SUCCESS;
}

// ---- egc

// Keep the original pointer-sized offsets. The shifter moves in either
// direction and reads up to 13 bytes ahead or one byte behind the cursor.
static BOOL egc_valid_offset(intptr_t offset) {
  return offset >= 1 - (intptr_t)sizeof(pc98->io->egc.padding_b) &&
         offset <= (intptr_t)(sizeof(pc98->io->egc.buf) + sizeof(pc98->io->egc.padding_a)) - 14;
}

static int flagsave_egc(STFLAGH sfh, const SFENTRY *tbl) {
  const _EGC *egc = &pc98->io->egc;
  _EGC saved = *egc;
  intptr_t input = (intptr_t)egc->inptr - (intptr_t)egc->buf;
  intptr_t output = (intptr_t)egc->outptr - (intptr_t)egc->buf;
  (void)tbl;
  if (!egc_valid_offset(input) || !egc_valid_offset(output)) {
    return STATFLAG_FAILURE;
  }
  memcpy(&saved.inptr, &input, sizeof(input));
  memcpy(&saved.outptr, &output, sizeof(output));
  return statflag_write(sfh, &saved, sizeof(saved));
}

static int flagload_egc(STFLAGH sfh, const SFENTRY *tbl) {
  _EGC saved;
  intptr_t input, output;
  _EGC *egc = &pc98->io->egc;
  (void)tbl;
  if (statflag_read(sfh, &saved, sizeof(saved)) != STATFLAG_SUCCESS) {
    return STATFLAG_FAILURE;
  }
  memcpy(&input, &saved.inptr, sizeof(input));
  memcpy(&output, &saved.outptr, sizeof(output));
  if (!egc_valid_offset(input) || !egc_valid_offset(output) ||
      (UINT)saved.func >= 6 || saved.srcbit > 15 || saved.dstbit > 15 ||
      saved.sft8bitl > 8 || saved.sft8bitr > 8 || saved.remain > 4096) {
    return STATFLAG_FAILURE;
  }
  saved.inptr = (UINT8 *)((intptr_t)egc->buf + input);
  saved.outptr = (UINT8 *)((intptr_t)egc->buf + output);
  *egc = saved;
  return STATFLAG_SUCCESS;
}

// ---- epson

static int flagsave_epson(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  if (!(pc98->system->timing.model & PCMODEL_EPSON)) {
    return (STATFLAG_SUCCESS);
  }
  ret = statflag_write(sfh, &pc98->io->epsonio, sizeof(pc98->io->epsonio));
  ret |= statflag_write(sfh, pc98->ram + 0x1c0000, 0x8000);
  ret |= statflag_write(sfh, pc98->ram + 0x1e8000, 0x18000);
  (void)tbl;
  return (ret);
}

static int flagload_epson(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = statflag_read(sfh, &pc98->io->epsonio, sizeof(pc98->io->epsonio));
  ret |= statflag_read(sfh, pc98->ram + 0x1c0000, 0x8000);
  ret |= statflag_read(sfh, pc98->ram + 0x1e8000, 0x18000);
  (void)tbl;
  return (ret);
}

// ---- event

typedef struct {
  UINT readyevents;
  UINT waitevents;
} NEVTSAVE;

typedef struct {
  UINT32 id;
  SINT32 clock;
  UINT32 flag;
  NEVENTCB proc;
} NEVTITEM;

static int nevent_write(STFLAGH sfh, NEVENTID num) {

  NEVTITEM nit;
  UINT i;

  ZeroMemory(&nit, sizeof(nit));
  for (i = 0; i < NELEMENTS(evtnum); i++) {
    if (evtnum[i].num == num) {
      nit.id = evtnum[i].id;
      break;
    }
  }
  nit.clock = pc98->events.item[num].clock;
  nit.flag = pc98->events.item[num].flag;
  nit.proc = pc98->events.item[num].proc;
  if (!nit.id || PROC2NUM(nit.proc, evtproc)) {
    return STATFLAG_FAILURE;
  }
  return (statflag_write(sfh, &nit, sizeof(nit)));
}

static int flagsave_evt(STFLAGH sfh, const SFENTRY *tbl) {

  NEVTSAVE nevt;
  int ret;
  UINT i;

  nevt.readyevents = pc98->events.readyevents;
  nevt.waitevents = pc98->events.waitevents;

  ret = statflag_write(sfh, &nevt, sizeof(nevt));
  for (i = 0; i < nevt.readyevents; i++) {
    ret |= nevent_write(sfh, pc98->events.level[i]);
  }
  for (i = 0; i < nevt.waitevents; i++) {
    ret |= nevent_write(sfh, pc98->events.waitevent[i]);
  }
  (void)tbl;
  return (ret);
}

static int nevent_read(STFLAGH sfh, NEVENTID *tbl, UINT *pos) {

  int ret;
  NEVTITEM nit;
  UINT i;
  NEVENTID num;

  ret = statflag_read(sfh, &nit, sizeof(nit));
  if (ret != STATFLAG_SUCCESS || *pos >= NEVENT_MAXEVENTS) {
    return STATFLAG_FAILURE;
  }

  for (i = 0; i < NELEMENTS(evtnum); i++) {
    if (nit.id == evtnum[i].id) {
      break;
    }
  }
  if (i < NELEMENTS(evtnum)) {
    num = evtnum[i].num;
    for (i = 0; i < *pos; i++) {
      if (tbl[i] == num) {
        return STATFLAG_FAILURE;
      }
    }
    // Old snapshots can contain timers without a registered callback ID.
    // Never copy the encoded value into a live function pointer.
    if (NUM2PROC(nit.proc, evtproc)) {
      return STATFLAG_WARNING;
    }
    pc98->events.item[num].clock = nit.clock;
    pc98->events.item[num].flag = nit.flag;
    pc98->events.item[num].proc = nit.proc;
    tbl[(*pos)++] = num;
  } else {
    ret |= STATFLAG_WARNING;
  }
  return (ret);
}

static int flagload_evt(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;
  NEVTSAVE nevt;
  UINT i;

  ret = statflag_read(sfh, &nevt, sizeof(nevt));
  if (ret != STATFLAG_SUCCESS || nevt.readyevents > NEVENT_MAXEVENTS ||
      nevt.waitevents > NEVENT_MAXEVENTS) {
    return STATFLAG_FAILURE;
  }

  // Preserve only the live device bindings installed during reset.
  pc98->events.readyevents = 0;
  pc98->events.waitevents = 0;
  for (i = 0; i < NEVENT_MAXEVENTS; i++) {
    pc98->events.item[i].clock = 0;
    pc98->events.item[i].flag = 0;
    pc98->events.item[i].proc = NULL;
  }

  for (i = 0; i < nevt.readyevents; i++) {
    ret |= nevent_read(sfh, pc98->events.level, &pc98->events.readyevents);
  }
  for (i = 0; i < nevt.waitevents; i++) {
    ret |= nevent_read(sfh, pc98->events.waitevent, &pc98->events.waitevents);
  }
  (void)tbl;
  return (ret);
}

// ---- extmem

static int flagsave_ext(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = STATFLAG_SUCCESS;
  if (CPU_EXTMEM) {
    ret = statflag_write(sfh, CPU_EXTMEM, CPU_EXTMEMSIZE);
  }
  (void)tbl;
  return (ret);
}

static int flagload_ext(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = STATFLAG_SUCCESS;
  if (CPU_EXTMEM) {
    ret = statflag_read(sfh, CPU_EXTMEM, CPU_EXTMEMSIZE);
  }
  (void)tbl;
  return (ret);
}

// ---- gaiji

static int flagsave_gij(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;
  int i;
  int j;
  const UINT8 *fnt;

  ret = STATFLAG_SUCCESS;
  for (i = 0; i < 2; i++) {
    fnt = fontrom + ((0x56 + (i << 7)) << 4);
    for (j = 0; j < 0x80; j++) {
      ret |= statflag_write(sfh, fnt, 32);
      fnt += 0x1000;
    }
  }
  (void)tbl;
  return (ret);
}

static int flagload_gij(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;
  int i;
  int j;
  UINT8 *fnt;

  ret = 0;
  for (i = 0; i < 2; i++) {
    fnt = fontrom + ((0x56 + (i << 7)) << 4);
    for (j = 0; j < 0x80; j++) {
      ret |= statflag_read(sfh, fnt, 32);
      fnt += 0x1000;
    }
  }
  (void)tbl;
  return (ret);
}

// ---- FM

#if !defined(DISABLE_SOUND)

/**
 * chip flags
 */
enum {
  FLAG_MG = 0x0001,
  FLAG_OPNA1 = 0x0002,
  FLAG_OPNA2 = 0x0004,
  FLAG_AMD98 = 0x0040,
  FLAG_PCM86 = 0x0080,
  FLAG_CS4231 = 0x0100,
  FLAG_OPL3 = 0x0200,
  FLAG_SB16 = 0x0400
};

/**
 * Gets flags
 * @param[in] nSoundID The sound ID
 * @return The flags
 */
static UINT GetSoundFlags(SOUNDID nSoundID) {
  switch (nSoundID) {
  case SOUNDID_PC_9801_14:
    return FLAG_MG;

  case SOUNDID_PC_9801_26K:
  case SOUNDID_LITTLEORCHESTRAL:
    return FLAG_OPNA1;

  case SOUNDID_PC_9801_86:
    return FLAG_OPNA1 | FLAG_PCM86;

  case SOUNDID_PC_9801_86_26K:
    return FLAG_OPNA1 | FLAG_OPNA2 | FLAG_PCM86;

  case SOUNDID_PC_9801_118:
    return FLAG_OPNA1 | FLAG_OPL3 | FLAG_CS4231;

  case SOUNDID_PC_9801_86_WSS:
    return FLAG_OPNA1 | FLAG_PCM86 | FLAG_CS4231;

  case SOUNDID_PC_9801_86_118:
    return FLAG_OPNA1 | FLAG_OPNA2 | FLAG_OPL3 | FLAG_PCM86 | FLAG_CS4231;

  case SOUNDID_MATE_X_PCM:
    return FLAG_OPNA1 | FLAG_CS4231;

  case SOUNDID_PC_9801_86_ADPCM:
    return FLAG_OPNA1 | FLAG_PCM86;

  case SOUNDID_WAVESTAR:
    return FLAG_OPNA1 | FLAG_PCM86 | FLAG_CS4231;

  case SOUNDID_SPEAKBOARD:
    return FLAG_OPNA1;

  case SOUNDID_SPARKBOARD:
    return FLAG_OPNA1 | FLAG_OPNA2;

  case SOUNDID_AMD98:
    return FLAG_AMD98;

  case SOUNDID_SOUNDORCHESTRA:
  case SOUNDID_SOUNDORCHESTRAV:
    return FLAG_OPNA1 | FLAG_OPL3;

  case SOUNDID_MULTIMEDIAORCHESTRA:
    return FLAG_OPNA1 | FLAG_OPL3;


  default:
    return 0;
  }
}

static int flagsave_fm(STFLAGH sfh, const SFENTRY *tbl) {
  int ret;
  UINT nSaveFlags;
  UINT i;
  SOUNDID invalidSoundID = SOUNDID_INVALID;
  UINT32 datalen;

  ret = statflag_write(sfh, &invalidSoundID, sizeof(invalidSoundID));
  ret = statflag_write(sfh, &pc98->sound->boardId, sizeof(pc98->sound->boardId));

  nSaveFlags = GetSoundFlags(pc98->sound->boardId);
  if (nSaveFlags & FLAG_MG) {
    datalen = sizeof(pc98->music->g_musicgen);
    ret |= statflag_write(sfh, &datalen, sizeof(datalen));
    ret |= statflag_write(sfh, &pc98->music->g_musicgen, sizeof(pc98->music->g_musicgen));
  }
  for (i = 0; i < NELEMENTS(pc98->sound->opna); i++) {
    if (nSaveFlags & (FLAG_OPNA1 << i)) {
      ret |= opna_sfsave(&pc98->sound->opna[i], sfh, tbl);
    }
  }
  if (nSaveFlags & FLAG_PCM86) {
    datalen = sizeof(pc98->sound->pcm86);
    ret |= statflag_write(sfh, &datalen, sizeof(datalen));
    ret |= statflag_write(sfh, &pc98->sound->pcm86, sizeof(pc98->sound->pcm86));
  }
  if (nSaveFlags & FLAG_CS4231) {
    datalen = sizeof(pc98->sound->cs4231);
    ret |= statflag_write(sfh, &datalen, sizeof(datalen));
    ret |= statflag_write(sfh, &pc98->sound->cs4231, sizeof(pc98->sound->cs4231));
  }
  if (nSaveFlags & FLAG_AMD98) {
    ret |= amd98_sfsave(sfh, tbl);
  }
  if (nSaveFlags & FLAG_OPL3) {
    for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++) {
      ret |= opl3_sfsave(&pc98->sound->opl3[i], sfh, tbl);
    }
  }
  return ret;
}

static int flagload_fm(STFLAGH sfh, const SFENTRY *tbl) {
  int ret;
  SOUNDID nSoundID;
  UINT nSaveFlags;
  UINT i;
  UINT32 datalen;

  ret = statflag_read(sfh, &nSoundID, sizeof(nSoundID));
  if (nSoundID == SOUNDID_INVALID) {
    // new statsave
    // 新方式ステートセーブ：原則として構造体サイズを書くように変更。復元時に足りない部分は0で埋められる。メンバ順を入れ替えず追記していけば工夫により互換性維持が可能。
    ret = statflag_read(sfh, &nSoundID, sizeof(nSoundID));
    if (pc98->sound->boardId != nSoundID) {
      fmboard_reset(&pc98->system->config, nSoundID);
    }
    pc98->system->timing.sound = nSoundID;

    nSaveFlags = GetSoundFlags(pc98->sound->boardId);
    if (nSaveFlags & FLAG_MG) {
      ret |= statflag_read(sfh, &datalen, sizeof(datalen));
      if (datalen > sizeof(pc98->music->g_musicgen))
        return STATFLAG_FAILURE; // 旧バージョンで読めないようにしておく（コメントアウトすると読めるようになるが、ちゃんと考えて設計しないと危険）
      ret |= statflag_read(sfh, &pc98->music->g_musicgen, MIN(datalen, sizeof(pc98->music->g_musicgen)));
      if (datalen > sizeof(pc98->music->g_musicgen)) {
        sfh->pos += datalen - sizeof(pc98->music->g_musicgen);
      } else {
        memset((UINT8 *)(&pc98->music->g_musicgen) + datalen, 0,
               sizeof(pc98->music->g_musicgen) - datalen); // ない部分は0埋め
      }
      board14_allkeymake();
    }
    for (i = 0; i < NELEMENTS(pc98->sound->opna); i++) {
      if (nSaveFlags & (FLAG_OPNA1 << i)) {
        ret |= opna_sfload(&pc98->sound->opna[i], sfh, tbl);
      }
    }
    if (nSaveFlags & FLAG_PCM86) {
      ret |= statflag_read(sfh, &datalen, sizeof(datalen));
      if (datalen > sizeof(pc98->sound->pcm86))
        return STATFLAG_FAILURE; // 旧バージョンで読めないようにしておく（コメントアウトすると読めるようになるが、ちゃんと考えて設計しないと危険）
      ret |= statflag_read(sfh, &pc98->sound->pcm86, MIN(datalen, sizeof(pc98->sound->pcm86)));
      if (datalen > sizeof(pc98->sound->pcm86)) {
        sfh->pos += datalen - sizeof(pc98->sound->pcm86);
      } else {
        memset((UINT8 *)(&pc98->sound->pcm86) + datalen, 0,
               sizeof(pc98->sound->pcm86) - datalen); // ない部分は0埋め
      }
    }
    if (nSaveFlags & FLAG_CS4231) {
      ret |= statflag_read(sfh, &datalen, sizeof(datalen));
      if (datalen > sizeof(pc98->sound->cs4231))
        return STATFLAG_FAILURE; // 旧バージョンで読めないようにしておく（コメントアウトすると読めるようになるが、ちゃんと考えて設計しないと危険）
      ret |= statflag_read(sfh, &pc98->sound->cs4231, MIN(datalen, sizeof(pc98->sound->cs4231)));
      if (datalen > sizeof(pc98->sound->cs4231)) {
        sfh->pos += datalen - sizeof(pc98->sound->cs4231);
      } else {
        memset((UINT8 *)(&pc98->sound->cs4231) + datalen, 0,
               sizeof(pc98->sound->cs4231) - datalen); // ない部分は0埋め
      }
    }
    if (nSaveFlags & FLAG_AMD98) {
      ret |= amd98_sfload(sfh, tbl);
    }
    if (nSaveFlags & FLAG_OPL3) {
      for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++) {
        ret |= opl3_sfload(&pc98->sound->opl3[i], sfh, tbl);
      }
    }
  } else {
    // old statsave
    nSaveFlags = GetSoundFlags(pc98->sound->boardId);
    if (nSaveFlags & FLAG_MG) {
      ret |= statflag_read(sfh, &pc98->music->g_musicgen, sizeof(MUSICGEN_OLD));
      if (sizeof(MUSICGEN_OLD) < sizeof(pc98->music->g_musicgen)) {
        memset((UINT8 *)(&pc98->music->g_musicgen) + sizeof(MUSICGEN_OLD), 0,
               sizeof(pc98->music->g_musicgen) - sizeof(MUSICGEN_OLD)); // ない部分は0埋め
      }
      board14_allkeymake();
    }
    for (i = 0; i < NELEMENTS(pc98->sound->opna); i++) {
      if (nSaveFlags & (FLAG_OPNA1 << i)) {
        ret |= opna_sfload(&pc98->sound->opna[i], sfh, tbl);
      }
    }
    if (nSaveFlags & FLAG_PCM86) {
      ret |= statflag_read(sfh, &pc98->sound->pcm86, sizeof(_PCM86_OLD));
      if (sizeof(_PCM86_OLD) < sizeof(pc98->sound->pcm86)) {
        memset((UINT8 *)(&pc98->sound->pcm86) + sizeof(_PCM86_OLD), 0,
               sizeof(pc98->sound->pcm86) - sizeof(_PCM86_OLD)); // ない部分は0埋め
      }
      pc98->sound->pcm86.lastclock = pc98->sound->pcm86.obsolate.lastclock_obsolate;
      pc98->sound->pcm86.stepclock = pc98->sound->pcm86.obsolate.stepclock_obsolate;
    }
    if (nSaveFlags & FLAG_CS4231) {
      ret |= statflag_read(sfh, &pc98->sound->cs4231, sizeof(_CS4231_OLD));
      if (sizeof(_CS4231_OLD) < sizeof(pc98->sound->cs4231)) {
        memset((UINT8 *)(&pc98->sound->cs4231) + sizeof(_CS4231_OLD), 0,
               sizeof(pc98->sound->cs4231) - sizeof(_CS4231_OLD)); // ない部分は0埋め
      }
    }
    if (nSaveFlags & FLAG_AMD98) {
      ret |= amd98_sfload(sfh, tbl);
    }
    if (nSaveFlags & FLAG_OPL3) {
      for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++) {
        ret |= opl3_sfload(&pc98->sound->opl3[i], sfh, tbl);
      }
    }
  }

  // 復元。 これ移動すること！
  pcm86gen_update();
  if (nSaveFlags & FLAG_PCM86) {
    fmboard_extenable((REG8)(pc98->sound->pcm86.soundflags & 1));
  }
  if (nSaveFlags & FLAG_CS4231) {
    fmboard_extenable((REG8)(pc98->sound->cs4231.extfunc & 1));
  }
  return (ret);
}
#endif

// ---- com

static int flagsave_com(STFLAGH sfh, const SFENTRY *tbl) {

  UINT device;
  COMMNG cm;
  int ret;
  COMFLAG flag;

  device = (UINT)(INTPTR)tbl->arg1;
  switch (device) {
  case 0:
    cm = pc98->mpuPort;
    break;

  case 1:
    cm = pc98->serialPort;
    break;

#if defined(SUPPORT_SMPU98)
  case 2:
    cm = pc98->smpuPorts[0];
    break;

  case 3:
    cm = pc98->smpuPorts[1];
    break;
#endif

  default:
    cm = NULL;
    break;
  }
  ret = STATFLAG_SUCCESS;
  if (cm) {
    flag = (COMFLAG)cm->msg(cm, COMMSG_GETFLAG, 0);
    if (flag) {
      ret |= statflag_write(sfh, flag, flag->size);
      _MFREE(flag);
    }
  }
  return (ret);
}

static int flagload_com(STFLAGH sfh, const SFENTRY *tbl) {

  UINT device;
  COMMNG cm;
  int ret;
  _COMFLAG fhdr;
  COMFLAG flag;

  ret = statflag_read(sfh, &fhdr, sizeof(fhdr));
  if (ret != STATFLAG_SUCCESS) {
    goto flcom_err1;
  }
  if (fhdr.size < sizeof(fhdr) || fhdr.size > sfh->hdr.size) {
    return STATFLAG_FAILURE;
  }
  flag = (COMFLAG)_MALLOC(fhdr.size, "com stat flag");
  if (flag == NULL) {
    goto flcom_err1;
  }
  CopyMemory(flag, &fhdr, sizeof(fhdr));
  ret |= statflag_read(sfh, flag + 1, fhdr.size - sizeof(fhdr));
  if (ret != STATFLAG_SUCCESS) {
    goto flcom_err2;
  }

  device = (UINT)(INTPTR)tbl->arg1;
  switch (device) {
  case 0:
    commng_destroy(pc98->mpuPort);
    cm = commng_create(COMCREATE_MPU98II, FALSE);
    pc98->mpuPort = cm;
    break;

  case 1:
    commng_destroy(pc98->serialPort);
    cm = commng_create(COMCREATE_SERIAL, FALSE);
    pc98->serialPort = cm;
    break;

#if defined(SUPPORT_SMPU98)
  case 2:
    commng_destroy(pc98->smpuPorts[0]);
    cm = commng_create(COMCREATE_SMPU98_A, FALSE);
    pc98->smpuPorts[0] = cm;
    break;

  case 3:
    commng_destroy(pc98->smpuPorts[1]);
    cm = commng_create(COMCREATE_SMPU98_B, FALSE);
    pc98->smpuPorts[1] = cm;
    break;
#endif

  default:
    cm = NULL;
    break;
  }
  if (cm) {
    cm->msg(cm, COMMSG_SETFLAG, (INTPTR)flag);
  }

flcom_err2:
  _MFREE(flag);

flcom_err1:
  return (ret);
}

// ---- bms

#if defined(SUPPORT_BMS)

static int flagsave_bms(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = STATFLAG_SUCCESS;
  if (pc98->bms->bmsiowork.bmsmem) {
    ret = statflag_write(sfh, pc98->bms->bmsiowork.bmsmem, pc98->bms->bmsiowork.bmsmemsize);
  }
  (void)tbl;
  return (ret);
}

static int flagload_bms(STFLAGH sfh, const SFENTRY *tbl) {

  int ret;

  ret = STATFLAG_SUCCESS;
  if (pc98->bms->bmsiowork.bmsmem) {
    ret = statflag_read(sfh, pc98->bms->bmsiowork.bmsmem, pc98->bms->bmsiowork.bmsmemsize);
  }
  (void)tbl;
  return (ret);
}

#endif

// ----

static int flagcheck_versize(STFLAGH sfh, const SFENTRY *tbl) {

  if ((sfh->hdr.ver == tbl->ver) &&
      ((sfh->hdr.size == tbl->arg2) ||
       ((tbl->type & STATFLAG_BWD_COMPATIBLE) && sfh->hdr.size < tbl->arg2) ||
       ((tbl->type & STATFLAG_FWD_COMPATIBLE) && sfh->hdr.size > tbl->arg2))) {
    return (STATFLAG_SUCCESS);
  }
  return (STATFLAG_FAILURE);
}

static int flagcheck_veronly(STFLAGH sfh, const SFENTRY *tbl) {

  if (sfh->hdr.ver == tbl->ver) {
    return (STATFLAG_SUCCESS);
  }
  return (STATFLAG_FAILURE);
}

// ----

int Pc98SaveDevices(Pc98StateStream *stream) {
#include <Pc98Sections.inc>
  SFFILEH sffh;
  int ret;
  const SFENTRY *tbl;
  const SFENTRY *tblterm;

  pc98->system->timing.sound = pc98->sound->boardId;

  sffh = statflag_create(stream);
  if (sffh == NULL) {
    return (STATFLAG_FAILURE);
  }

  ret = STATFLAG_SUCCESS;
  tbl = sections;
  tblterm = tbl + NELEMENTS(sections);
  while (tbl < tblterm) {
    ret |= statflag_createsection(sffh, tbl);
    switch (tbl->type & STATFLAG_MASK) {
    case STATFLAG_BIN:
    case STATFLAG_TERM:
      ret |= flagsave_common(&sffh->sfh, tbl);
      break;

    case STATFLAG_COM:
      ret |= flagsave_com(&sffh->sfh, tbl);
      break;

    case STATFLAG_DMA:
      ret |= flagsave_dma(&sffh->sfh, tbl);
      break;

    case STATFLAG_EGC:
      ret |= flagsave_egc(&sffh->sfh, tbl);
      break;

    case STATFLAG_EPSON:
      ret |= flagsave_epson(&sffh->sfh, tbl);
      break;

    case STATFLAG_EVT:
      ret |= flagsave_evt(&sffh->sfh, tbl);
      break;

    case STATFLAG_EXT:
      ret |= flagsave_ext(&sffh->sfh, tbl);
      break;

    case STATFLAG_REPEAT:
      ret |= Pc98SaveRepeat(&sffh->sfh);
      break;

#if !defined(DISABLE_SOUND)
    case STATFLAG_FM:
      ret |= flagsave_fm(&sffh->sfh, tbl);
      break;
#endif

    case STATFLAG_GIJ:
      ret |= flagsave_gij(&sffh->sfh, tbl);
      break;


    case STATFLAG_MEM:
      ret |= flagsave_mem(&sffh->sfh, tbl);
      break;

#if defined(SUPPORT_BMS)
    case STATFLAG_BMS:
      ret |= flagsave_bms(&sffh->sfh, tbl);
      break;
#endif

    case STATFLAG_BEEP_RING:
      ret |= Pc98SaveBeep(&sffh->sfh);
      break;
    }
    tbl++;
  }
  statflag_close(sffh);
  return (ret);
}

int Pc98CheckDevices(Pc98StateStream *stream) {
#include <Pc98Sections.inc>

  SFFILEH sffh;
  int ret;
  BOOL done;
  const SFENTRY *tbl;
  const SFENTRY *next = sections;
  const SFENTRY *tblterm = sections + NELEMENTS(sections);
  BOOL haveCpu = FALSE;
  BOOL haveMemory = FALSE;
  BOOL haveExtended = (CPU_EXTMEMSIZE == 0);
  BOOL haveEvents = FALSE;

  sffh = statflag_open(stream);
  if (sffh == NULL) {
    return (STATFLAG_FAILURE);
  }

  done = FALSE;
  ret = STATFLAG_SUCCESS;
  while ((!done) && (ret != STATFLAG_FAILURE)) {
    if (statflag_readsection(sffh) != STATFLAG_SUCCESS) {
      ret = STATFLAG_FAILURE;
      break;
    }
    // The writer walks the table once. Permit missing optional sections,
    // but reject duplicates and out-of-order chunks before changing hardware.
    tbl = next;
    while (tbl < tblterm) {
      if (!memcmp(sffh->sfh.hdr.index, tbl->index,
                  sizeof(sffh->sfh.hdr.index))) {
        break;
      }
      tbl++;
    }
    if (tbl < tblterm) {
      if (next == sections && tbl != sections) {
        ret = STATFLAG_FAILURE;
        break;
      }
      next = tbl + 1;
      if (tbl == sections + 1) haveCpu = TRUE; // CPU286
      switch (tbl->type & STATFLAG_MASK) {
      case STATFLAG_MEM:
        haveMemory = TRUE;
        ret |= flagcheck_versize(&sffh->sfh, tbl);
        break;
      case STATFLAG_BIN:
        ret |= flagcheck_versize(&sffh->sfh, tbl);
        break;

      case STATFLAG_TERM:
        if (!haveCpu || !haveMemory || !haveExtended || !haveEvents || sffh->sfh.hdr.size || state_remaining(stream)) {
          ret = STATFLAG_FAILURE;
        }
        done = TRUE;
        break;

      case STATFLAG_EVT:
        haveEvents = TRUE;
        ret |= flagcheck_veronly(&sffh->sfh, tbl);
        break;

      case STATFLAG_EXT:
        haveExtended = sffh->sfh.hdr.size == CPU_EXTMEMSIZE;
        ret |= flagcheck_veronly(&sffh->sfh, tbl);
        break;

      case STATFLAG_COM:
      case STATFLAG_DMA:
      case STATFLAG_EGC:
      case STATFLAG_EPSON:
      case STATFLAG_GIJ:
      case STATFLAG_REPEAT:
      case STATFLAG_BEEP_RING:
#if defined(SUPPORT_BMS)
      case STATFLAG_BMS:
#endif
#if !defined(DISABLE_SOUND)
      case STATFLAG_FM:
#endif
        ret |= flagcheck_veronly(&sffh->sfh, tbl);
        break;

      default:
        ret |= STATFLAG_WARNING;
        break;
      }
    } else {
      ret |= STATFLAG_WARNING;
    }
  }
  statflag_close(sffh);
  return (ret);
}

int Pc98LoadDevices(Pc98StateStream *stream) {
#include <Pc98Sections.inc>
  Pc98EventQueue restoredEvents;
  SINT32 restoredBase = 0;
  SINT32 restoredRemaining = 0;
  BOOL haveEvents = FALSE;
  SFFILEH sffh;
  int ret;
  BOOL done;
  const SFENTRY *tbl;
  const SFENTRY *tblterm;
  UINT i;

  sffh = statflag_open(stream);
  if (sffh == NULL) {
    return (STATFLAG_FAILURE);
  }

  // PCCORE read!
  ret = statflag_readsection(sffh);
  if ((ret != STATFLAG_SUCCESS) || (memcmp(sffh->sfh.hdr.index, sections[0].index,
                                           sizeof(sffh->sfh.hdr.index)))) {
    statflag_close(sffh);
    return (STATFLAG_FAILURE);
  }

  pc98->playing = FALSE;
  rs232c_midipanic();
  mpu98ii_midipanic();
#if defined(SUPPORT_SMPU98)
  smpu98_midipanic();
#endif
  pc9861k_midipanic();
  /* The host retains the mounted media across state loads. */

  ret |= flagload_common(&sffh->sfh, sections);

  CPU_RESET();
  if (ret < 0 || pc98->system->timing.extmem > 120 ||
      ((UINT32)pc98->system->timing.extmem << 20) != CPU_EXTMEMSIZE ||
      pc98->system->timing.realclock < 6400 || !pc98->system->timing.multiple ||
      pc98->system->timing.multiple > 100) {
    statflag_close(sffh);
    return STATFLAG_FAILURE;
  }
  CPU_SETEXTSIZE((UINT32)pc98->system->timing.extmem);
  nevent_allreset();
  pc98->floppy->formating = FALSE;
  pc98->floppy->fddlasterror = pc98->floppy->fddbioscmd = 0;
  pc98->floppy->d88trk.fdd = NULL;
  pc98->floppy->d88trk.write = FALSE;
  pc98->keyboard->keyrepeat_index = 0;
  pc98->mouseX = pc98->mouseY = 0;
  pc98->buttons = 0xa0;
  pc98->joystick = 0xff;

  sound_changeclock();
  beep_changeclock();
  sound_reset();

  iocore_reset(&pc98->system->config); // サウンドでpicを呼ぶので…
  cbuscore_reset(&pc98->system->config);
  fmboard_reset(&pc98->system->config, pc98->system->timing.sound);

  done = FALSE;
  while ((!done) && (ret != STATFLAG_FAILURE)) {
    if (statflag_readsection(sffh) != STATFLAG_SUCCESS) {
      ret = STATFLAG_FAILURE;
      break;
    }
    tbl = sections + 1;
    tblterm = sections + NELEMENTS(sections);
    while (tbl < tblterm) {
      if (!memcmp(sffh->sfh.hdr.index, tbl->index,
                  sizeof(sffh->sfh.hdr.index))) {
        break;
      }
      tbl++;
    }
    if (tbl < tblterm) {
      switch (tbl->type & STATFLAG_MASK) {
      case STATFLAG_BIN:
        ret |= flagload_common(&sffh->sfh, tbl);
        break;

      case STATFLAG_TERM:
        done = TRUE;
        break;

      case STATFLAG_COM:
        ret |= flagload_com(&sffh->sfh, tbl);
        break;

      case STATFLAG_DMA:
        ret |= flagload_dma(&sffh->sfh, tbl);
        break;

      case STATFLAG_EGC:
        ret |= flagload_egc(&sffh->sfh, tbl);
        break;

      case STATFLAG_EPSON:
        ret |= flagload_epson(&sffh->sfh, tbl);
        break;

      case STATFLAG_EVT:
        ret |= flagload_evt(&sffh->sfh, tbl);
        // Restoring sound and serial devices can reschedule timers.
        restoredEvents = pc98->events;
        restoredBase = CPU_BASECLOCK;
        restoredRemaining = CPU_REMCLOCK;
        haveEvents = TRUE;
        break;

      case STATFLAG_EXT:
        ret |= flagload_ext(&sffh->sfh, tbl);
        break;

      case STATFLAG_REPEAT:
        ret |= Pc98LoadRepeat(&sffh->sfh);
        break;

#if !defined(DISABLE_SOUND)
      case STATFLAG_FM:
        ret |= flagload_fm(&sffh->sfh, tbl);
        break;
#endif

      case STATFLAG_GIJ:
        ret |= flagload_gij(&sffh->sfh, tbl);
        break;


      case STATFLAG_MEM:
        ret |= flagload_mem(&sffh->sfh, tbl);
        break;

#if defined(SUPPORT_BMS)
      case STATFLAG_BMS:
        ret |= flagload_bms(&sffh->sfh, tbl);
        break;
#endif

      case STATFLAG_BEEP_RING:
        ret |= Pc98LoadBeep(&sffh->sfh);
        break;

      default:
        ret |= STATFLAG_WARNING;
        break;
      }
    } else {
      ret |= STATFLAG_WARNING;
    }
  }
  statflag_close(sffh);

  // ステートセーブ互換性維持用
  if (pc98->system->timing.maxmultiple == 0)
    pc98->system->timing.maxmultiple = pc98->system->timing.multiple;

#if defined(CPUCORE_IA32)
  // FPUロード
  fpu_statesave_load();
#endif


  if (ret < 0 || !haveEvents || pc98->floppy->formatpos > sizeof(pc98->floppy->d88trk.buf) ||
      pc98->io->fdc.us >= MAX_FDDFILE || pc98->io->fdc.hd > 1 ||
      pc98->io->serial.rs232c_buf_rpos >= NELEMENTS(pc98->io->serial.rs232c_buf) ||
      pc98->io->serial.rs232c_buf_wpos >= NELEMENTS(pc98->io->serial.rs232c_buf) ||
      (UINT)pc98->io->serial.rs232c_fifo_writebuf_rpos >= NELEMENTS(pc98->io->serial.rs232c_fifo_writebuf) ||
      (UINT)pc98->io->serial.rs232c_fifo_writebuf_wpos >= NELEMENTS(pc98->io->serial.rs232c_fifo_writebuf) ||
      pc98->io->keybrd.buffers > KB_BUF || pc98->io->keybrd.ctrls > KB_CTR ||
      pc98->io->keybrd.bufpos >= KB_BUF || pc98->io->keybrd.ctrpos >= KB_CTR ||
      pc98->beep->generator.events > BEEPEVENT_MAX ||
      pc98->beep->generator.beep_data_curr_loc >= BEEPDATACOUNT ||
      pc98->beep->generator.beep_data_load_loc >= BEEPDATACOUNT ||
      pc98->io->uPD4990.pos >= UPD4990_REGLEN * 8 ||
      (pc98->io->uPD4990HRT.hrtimerdiv && pc98->io->uPD4990HRT.hrtimerdiv != 16 &&
       pc98->io->uPD4990HRT.hrtimerdiv != 32 && pc98->io->uPD4990HRT.hrtimerdiv != 64)) {
    return STATFLAG_FAILURE;
  }

  // Binding reattaches device handles and may arm default timers.
  // I/O作り直し
  MEMM_ARCH((pc98->system->timing.model & PCMODEL_EPSON) ? 1 : 0);
  iocore_build();
  // Older PCI sections held host addresses. Rebuild callbacks in iocore_bind.
  for (i = 0; i < PCI_DEVICES_MAX; i++) {
    pc98->io->pcidev.devices[i].reserved = 0;
    pc98->io->pciWrite[i] = NULL;
  }
  iocore_bind();
  cbuscore_bind();
  fmboard_bind();

  // DA/UAと要素番号の対応関係を初期化
  for (i = 0; i < 4; i++) {
    pc98->diskUnits[i] = i;
  }
#if defined(SUPPORT_IDEIO)
  if (pc98->system->timing.hddif & PCHDD_IDE) {
    int i, idx, ncidx;
    // 未接続のものを無視して接続順にDA/UAを割り当てる
    ncidx = idx = 0;
    for (i = 0; i < 4; i++) {
      if (sxsi_getdevtype(i) == SXSIDEV_HDD) {
        pc98->diskUnits[idx] = i;
        idx++;
      } else {
        ncidx = i;
      }
    }
    for (; idx < 4; idx++) {
      pc98->diskUnits[idx] =
          ncidx; // XXX: 余ったDA/UAはとりあえず未接続の番号に設定
    }
  }
#endif

#if defined(CPUCORE_IA32)
#if defined(USE_CPU_EIPMASK)
  CPU_EIPMASK = CPU_STATSAVE.cpu_inst_default.op_32 ? 0xffffffff : 0xffff;
#endif
  fpu_initialize(0);
#endif


  // OPNAボリューム再設定
  if (pc98->sound->boardId == SOUNDID_WAVESTAR) {
    opngen_setvol(pc98->system->config.vol_fm * boardws_getfmvolume() / 15 *
                  pc98->system->config.vol_master / 100);
    psggen_setvol(pc98->system->config.vol_ssg * boardws_getfmvolume() / 15 *
                  pc98->system->config.vol_master / 100);
    rhythm_setvol(pc98->system->config.vol_rhythm * boardws_getfmvolume() / 15 *
                  pc98->system->config.vol_master / 100);
  } else {
    opngen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
    psggen_setvol(pc98->system->config.vol_ssg * pc98->system->config.vol_master / 100);
    rhythm_setvol(pc98->system->config.vol_rhythm * pc98->system->config.vol_master / 100);
    oplgen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
  }
  for (i = 0; i < NELEMENTS(pc98->sound->opna); i++) {
    rhythm_update(&pc98->sound->opna[i].rhythm);
  }

  pc98->io->gdcs.textdisp |= GDCSCRN_EXT;
  pc98->io->gdcs.textdisp |= GDCSCRN_ALLDRAW2;
  pc98->io->gdcs.grphdisp |= GDCSCRN_EXT;
  pc98->io->gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
  pc98->io->gdcs.palchange = GDCSCRN_REDRAW;
  pc98->text->tramflag.renewal = 1;
  pc98->io->cgwindow.writable |= 0x80;
#if defined(CPUSTRUC_FONTPTR)
  FONTPTR_LOW = fontrom + pc98->io->cgwindow.low;
  FONTPTR_HIGH = fontrom + pc98->io->cgwindow.high;
#endif
  MEMM_VRAM(pc98->video->vramop.operate);
  pc98->playing = TRUE;


  pit_setrs232cspeed((pc98->io->pit.ch + 2)->value);
#if defined(SUPPORT_RS232C_FIFO)
  rs232c_vfast_setrs232cspeed(pc98->io->rs232cfifo.vfast);
#endif


#if defined(CPUCORE_IA32)
  tlb_flush_all(); // TLBクリア
  for (i = 0; i < NEVENT_MAXEVENTS; i++) {
    restoredEvents.item[i].userData = pc98->events.item[i].userData;
  }
  pc98->events = restoredEvents;
  pc98->motor->busy = nevent_iswork(NEVENT_FDBIOSBUSY);
  CPU_BASECLOCK = restoredBase;
  CPU_REMCLOCK = restoredRemaining;
  Pc98RestoreRtc();
#endif

  return (ret);
}
