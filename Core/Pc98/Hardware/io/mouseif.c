#include <compiler.h>
#include <cpucore.h>
#include <io/iocore.h>
#include <keystat.h>
#include <mousemng.h>
#include <pccore.h>

// マウス ver0.28
// 一部のゲームでマウスデータを切り捨てるので正常な動かなくなる事がある
// それを救う為に 均等に移動データが伝わるようにしなければならない


// 絶対座標モードと相対座標移動量の食い違い問題を抑制するために、このフラグが0より大きいときはマウス移動量を0にする

void mouseif_sync(void) {

  // 前回の分を補正
  pc98->io->mouseif.x += pc98->io->mouseif.rx;
  pc98->io->mouseif.y += pc98->io->mouseif.ry;

  // 今回の移動量を取得
  pc98->io->mouseif.b = mousemng_getstat(&pc98->io->mouseif.sx, &pc98->io->mouseif.sy, 1);
  if (pc98->system->config.KEY_MODE == 3) {
    pc98->io->mouseif.b &= keystat_getmouse(&pc98->io->mouseif.sx, &pc98->io->mouseif.sy);
  }
  if (pc98->io->pointer.mouseif_absflag > 0) {
    // マウスカーソルブレ回避のために移動量を0にする
    if ((pc98->io->mouseif.sx || pc98->io->mouseif.sy)) {
      // 全く動かないと反応しないことがあるので、1pxぶれさせる
      int absx = pc98->io->mouseif.sx >= 0 ? pc98->io->mouseif.sx : -pc98->io->mouseif.sx;
      int absy = pc98->io->mouseif.sy >= 0 ? pc98->io->mouseif.sy : -pc98->io->mouseif.sy;
      int delta = MAX(absx, absy);
      if (delta > 0) {
        pc98->io->mouseif.sx /= delta;
        pc98->io->mouseif.sy /= delta;
      }
    } else {
      pc98->io->mouseif.sx = 0;
      pc98->io->mouseif.sy = 0;
    }
  }
  pc98->io->mouseif.rx = pc98->io->mouseif.sx;
  pc98->io->mouseif.ry = pc98->io->mouseif.sy;

#if defined(VAEG_FIX)
  pc98->io->mouseif.lastc = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
#else
  pc98->io->mouseif.lastc = CPU_CLOCK + CPU_BASECLOCK + CPU_REMCLOCK;
#endif

  // XXX: 何故かマウスイベントが消えることがあるので復活させる･･･ np21w ver.0.86
  // rev.79
  if (!(pc98->io->mouseif.upd8255.portc & 0x10)) {
    if (!nevent_iswork(NEVENT_MOUSE)) {
      nevent_set(NEVENT_MOUSE, pc98->io->mouseif.intrclock << pc98->io->mouseif.timing, mouseint,
                 NEVENT_ABSOLUTE);
    }
  }
}

static void calc_mousexy(void) {

#if defined(VAEG_EXT)
  static UINT32 rapidlastc;
#endif

  UINT32 clk;
  SINT32 diff;

#if defined(VAEG_FIX)
  clk = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
#else
  clk = CPU_CLOCK + CPU_BASECLOCK + CPU_REMCLOCK;
#endif
  diff = clk - pc98->io->mouseif.lastc;
  if (diff >= 2000) {
    SINT32 dx;
    SINT32 dy;
#if !defined(VAEG_EXT)
    pc98->io->mouseif.rapid ^= 0xa0;
#endif
    diff /= 1000;
    dx = pc98->io->mouseif.sx;
    if (dx > 0) {
      dx = dx * diff / pc98->io->mouseif.moveclock;
      if (dx > pc98->io->mouseif.rx) {
        dx = pc98->io->mouseif.rx;
      }
    } else if (dx < 0) {
      dx *= -1;
      dx = dx * diff / pc98->io->mouseif.moveclock;
      dx *= -1;
      if (dx < pc98->io->mouseif.rx) {
        dx = pc98->io->mouseif.rx;
      }
    }
    pc98->io->mouseif.x += dx;
    pc98->io->mouseif.rx -= dx;

    dy = pc98->io->mouseif.sy;
    if (dy > 0) {
      dy = dy * diff / pc98->io->mouseif.moveclock;
      if (dy > pc98->io->mouseif.ry) {
        dy = pc98->io->mouseif.ry;
      }
    } else if (dy < 0) {
      dy *= -1;
      dy = dy * diff / pc98->io->mouseif.moveclock;
      dy *= -1;
      if (dy < pc98->io->mouseif.ry) {
        dy = pc98->io->mouseif.ry;
      }
    }
    pc98->io->mouseif.y += dy;
    pc98->io->mouseif.ry -= dy;
    pc98->io->mouseif.lastc += diff * 1000;
  }

#if defined(VAEG_EXT)
  diff = clock - rapidlastc;
  if (diff > 200000 || diff < 0) {
    pc98->io->mouseif.rapid ^= 0xa0;
    rapidlastc = clock;
  }
#endif
}

void mouseint(NEVENTITEM item) {

  if (item->flag & NEVENT_SETEVENT) {
    if (!(pc98->io->mouseif.upd8255.portc & 0x10)) {
      pic_setirq(0x0d);
      nevent_set(NEVENT_MOUSE, pc98->io->mouseif.intrclock << pc98->io->mouseif.timing, mouseint,
                 NEVENT_RELATIVE);
    }
  }
}

static void setportc(REG8 value) {

  if ((value & 0x80) && (!(pc98->io->mouseif.upd8255.portc & 0x80))) {
    calc_mousexy();
    pc98->io->mouseif.latch_x = pc98->io->mouseif.x;
    pc98->io->mouseif.x = 0;
    pc98->io->mouseif.latch_y = pc98->io->mouseif.y;
    pc98->io->mouseif.y = 0;
    pc98->io->pointer.mouseif_limitcounter =
        4; // XXX:
           // カウンタがオーバーフローしてマウスカーソルが暴走するのを回避。ただし、オーバーフロー前提の物があるのでオーバーフローしっぱなしならそのままの値を渡す。
    if (pc98->io->mouseif.latch_x > 127) {
      pc98->io->mouseif.latch_x = 127;
    } else if (pc98->io->mouseif.latch_x < -128) {
      pc98->io->mouseif.latch_x = -128;
    }
    if (pc98->io->mouseif.latch_y > 127) {
      pc98->io->mouseif.latch_y = 127;
    } else if (pc98->io->mouseif.latch_y < -128) {
      pc98->io->mouseif.latch_y = -128;
    }
  }
  if ((value ^ pc98->io->mouseif.upd8255.portc) & 0x10) {
    if (!(value & 0x10)) {
      if (!nevent_iswork(NEVENT_MOUSE)) {
        // 割り込みを入れとく → 割り込みはやめとく ver0.86 rev51
        // pic_setirq(0x0d);
        nevent_set(NEVENT_MOUSE, pc98->io->mouseif.intrclock << pc98->io->mouseif.timing, mouseint,
                   NEVENT_ABSOLUTE);
      }
    }
  }
  pc98->io->mouseif.upd8255.portc = (UINT8)value;
}

// ---- I/O

static void IOOUTCALL mouseif_o7fd9(UINT port, REG8 dat) {

  pc98->io->mouseif.upd8255.porta = dat;
  (void)port;
}

static void IOOUTCALL mouseif_o7fdb(UINT port, REG8 dat) {

  pc98->io->mouseif.upd8255.portb = dat;
  (void)port;
}

static void IOOUTCALL mouseif_o7fdd(UINT port, REG8 dat) {

  setportc(dat);
  (void)port;
}

static void IOOUTCALL mouseif_o7fdf(UINT port, REG8 dat) {

  REG8 portc;
  UINT sft;

  portc = 0;
  if (dat & uPD8255_CTRL) {
    pc98->io->mouseif.upd8255.mode = (UINT8)dat;
#if 0
		pic_resetirq(0x0d);
		nevent_set(NEVENT_MOUSE, pc98->io->mouseif.intrclock << pc98->io->mouseif.timing,
												mouseint, NEVENT_ABSOLUTE);
#endif
  } else {
    sft = (dat >> 1) & 7;
    portc = pc98->io->mouseif.upd8255.portc;
    portc &= (~(1 << sft));
    portc |= (dat & 1) << sft;
  }
  setportc(portc);
  (void)port;
}

static REG8 IOINPCALL mouseif_i7fd9(UINT port) {

  SINT16 x;
  SINT16 y;
  REG8 ret;
  REG8 portc;

  if (pc98->io->mouseif.upd8255.mode & uPD8255_PORTA) {
    calc_mousexy();
    ret = pc98->io->mouseif.b;
    if (pc98->system->config.MOUSERAPID) {
      ret |= pc98->io->mouseif.rapid;
    }
    ret &= 0xf0;
#if 1
    ret |= 0x40; // for shizuku
#else
    ret |= 0x50;
#endif
    portc = pc98->io->mouseif.upd8255.portc;
    if (portc & 0x80) {
      x = pc98->io->mouseif.latch_x;
      y = pc98->io->mouseif.latch_y;
    } else {
      x = pc98->io->mouseif.x;
      y = pc98->io->mouseif.y;
    }
    if (pc98->io->pointer.mouseif_absflag > 0) {
      pc98->io->pointer.mouseif_absflag--;
    }
    if (portc & 0x40) {
      x = y;
    }
    if (pc98->io->pointer.mouseif_limitcounter > 0) {
      if (pc98->system->config.slowmous) {
        if (x < -16)
          x = -16;
        if (x > +15)
          x = +15;
      } else {
        if (x < -128)
          x = -128;
        if (x > +127)
          x = +127;
      }
      pc98->io->pointer.mouseif_limitcounter--;
    }
    if (!(portc & 0x20)) {
      ret |= x & 0x0f;
    } else {
      ret |= (x >> 4) & 0x0f;
    }
    return (ret);
  } else {
    return (pc98->io->mouseif.upd8255.porta);
  }
  (void)port;
}

static REG8 IOINPCALL mouseif_i7fdb(UINT port) {

  if (pc98->io->mouseif.upd8255.mode & uPD8255_PORTB) {
    return (0x40);
  } else {
    return (pc98->io->mouseif.upd8255.portb);
  }
  (void)port;
}

static REG8 IOINPCALL mouseif_i7fdd(UINT port) {

  REG8 mode;
  REG8 ret;

  mode = pc98->io->mouseif.upd8255.mode;
  ret = pc98->io->mouseif.upd8255.portc;
  if (mode & uPD8255_PORTCH) {
    ret &= 0x1f;
  }
  if (mode & uPD8255_PORTCL) {
    ret &= 0xf0;
    ret |= 0x08;
    ret |= (pc98->system->timing.dipsw[2] >> 5) & 0x04;
    ret |= ((~pc98->system->timing.dipsw[0]) >> 4) & 0x03;
  }
  (void)port;
  return (ret);
}

static void IOOUTCALL mouseif_obfdb(UINT port, REG8 dat) {

  pc98->io->mouseif.timing = dat & 3;
  (void)port;
}

// ---- I/F

void mouseif_reset(const NP2CFG *pConfig) {

  ZeroMemory(&pc98->io->mouseif, sizeof(pc98->io->mouseif));
  pc98->io->mouseif.upd8255.porta = 0x00;
  pc98->io->mouseif.upd8255.portb = 0x00;
  pc98->io->mouseif.upd8255.portc = 0xf0; // ver0.82
  pc98->io->mouseif.upd8255.mode = 0x93;
  mouseif_changeclock();
  pc98->io->mouseif.latch_x = -1;
  pc98->io->mouseif.latch_y = -1;

  // mouseif.timing = 2;
  (void)pConfig;
}

void mouseif_bind(void) {

  iocore_attachout(0x7fd9, mouseif_o7fd9);
  iocore_attachout(0x7fdb, mouseif_o7fdb);
  iocore_attachout(0x7fdd, mouseif_o7fdd);
  iocore_attachout(0x7fdf, mouseif_o7fdf);
  iocore_attachinp(0x7fd9, mouseif_i7fd9);
  iocore_attachinp(0x7fdb, mouseif_i7fdb);
  iocore_attachinp(0x7fdd, mouseif_i7fdd);
  iocore_attachout(0xbfdb, mouseif_obfdb);
}

void mouseif_changeclock(void) {

  pc98->io->mouseif.intrclock = pc98->system->timing.realclock / 120;
  pc98->io->mouseif.moveclock = pc98->system->timing.realclock / 56400;
}
