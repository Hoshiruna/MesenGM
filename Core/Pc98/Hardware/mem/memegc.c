#include	<compiler.h>
#include	<cpucore.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<mem/memegc.h>
#include	<vram/vram.h>


enum {
	EGCADDR_L		= 0,
	EGCADDR_H		= 1
};
#define	EGCADDR(a)	(a)




static const UINT planead[4] = {VRAM_B, VRAM_R, VRAM_G, VRAM_E};


static const UINT8 bytemask_u0[64] =	// dir:right by startbit + (len-1)*8
					{0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01,
					 0xc0, 0x60, 0x30, 0x18, 0x0c, 0x06, 0x03, 0x01,
					 0xe0, 0x70, 0x38, 0x1c, 0x0e, 0x07, 0x03, 0x01,
					 0xf0, 0x78, 0x3c, 0x1e, 0x0f, 0x07, 0x03, 0x01,
					 0xf8, 0x7c, 0x3e, 0x1f, 0x0f, 0x07, 0x03, 0x01,
					 0xfc, 0x7e, 0x3f, 0x1f, 0x0f, 0x07, 0x03, 0x01,
					 0xfe, 0x7f, 0x3f, 0x1f, 0x0f, 0x07, 0x03, 0x01,
					 0xff, 0x7f, 0x3f, 0x1f, 0x0f, 0x07, 0x03, 0x01};

static const UINT8 bytemask_u1[8] =		// dir:right by length
					{0x80, 0xc0, 0xe0, 0xf0, 0xf8, 0xfc, 0xfe, 0xff};

static const UINT8 bytemask_d0[64] =	// dir:left by startbit + (len-1)*8
					{0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,
					 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0x80,
					 0x07, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xc0, 0x80,
					 0x0f, 0x1e, 0x3c, 0x78, 0xf0, 0xe0, 0xc0, 0x80,
					 0x1f, 0x3e, 0x7c, 0xf8, 0xf0, 0xe0, 0xc0, 0x80,
					 0x3f, 0x7e, 0xfc, 0xf8, 0xf0, 0xe0, 0xc0, 0x80,
					 0x7f, 0xfe, 0xfc, 0xf8, 0xf0, 0xe0, 0xc0, 0x80,
					 0xff, 0xfe, 0xfc, 0xf8, 0xf0, 0xe0, 0xc0, 0x80};

static const UINT8 bytemask_d1[8] =		// dir:left by length
					{0x01, 0x03, 0x07, 0x0f, 0x1f, 0x3f, 0x7f, 0xff};


void egcshift(void) {

	UINT8	src8, dst8;

	pc98->io->egc.remain = LOW12(pc98->io->egc.leng) + 1;
	pc98->io->egc.func = (pc98->io->egc.sft >> 12) & 1;
	if (!pc98->io->egc.func) {
		pc98->io->egc.inptr = pc98->io->egc.buf;
		pc98->io->egc.outptr = pc98->io->egc.buf;
	}
	else {
		pc98->io->egc.inptr = pc98->io->egc.buf + 4096/8 + 3;
		pc98->io->egc.outptr = pc98->io->egc.buf + 4096/8 + 3;
	}
	pc98->io->egc.srcbit = pc98->io->egc.sft & 0x0f;
	pc98->io->egc.dstbit = (pc98->io->egc.sft >> 4) & 0x0f;

	src8 = pc98->io->egc.srcbit & 0x07;
	dst8 = pc98->io->egc.dstbit & 0x07;
	if (src8 < dst8) {

// dir:inc
// ****---4 -------8 --------
// ******-- -4------ --8----- --
// 1st -> data[0] >> (dst - src)
// 2nd -> (data[0] << (8 - (dst - src))) | (data[1] >> (dst - src))

// dir:dec
//          -------- 8------- 6-----**
//      --- -----8-- -----6-- ---*****
// 1st -> data[0] << (dst - src)
// 2nd -> (data[0] >> (8 - (dst - src))) | (data[1] << (dst - src))

		pc98->io->egc.func += 2;
		pc98->io->egc.sft8bitr = dst8 - src8;
		pc98->io->egc.sft8bitl = 8 - pc98->io->egc.sft8bitr;
	}
	else if (src8 > dst8) {

// dir:inc
// ****---4 -------8 --------
// **---4-- -----8-- ------
// 1st -> (data[0] << (src - dst)) | (data[1] >> (8 - (src - dst))
// 2nd -> (data[0] << (src - dst)) | (data[1] >> (8 - (src - dst))

// dir:dec
//          -------- 8------- 3--*****
//             ----- ---8---- ---3--**
// 1st -> (data[0] >> (dst - src)) | (data[-1] << (8 - (src - dst))
// 2nd -> (data[0] >> (dst - src)) | (data[-1] << (8 - (src - dst))

		pc98->io->egc.func += 4;
		pc98->io->egc.sft8bitl = src8 - dst8;
		pc98->io->egc.sft8bitr = 8 - pc98->io->egc.sft8bitl;
	}
	pc98->io->egc.stack = 0;
}


static void MEMCALL egcsftb_upn_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
			pc98->io->egc.dstbit = 0;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
			pc98->io->egc.dstbit = 0;
		}
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
	}
	pc98->io->planes.egc_src._b[0][ext] = pc98->io->egc.outptr[0];
	pc98->io->planes.egc_src._b[1][ext] = pc98->io->egc.outptr[4];
	pc98->io->planes.egc_src._b[2][ext] = pc98->io->egc.outptr[8];
	pc98->io->planes.egc_src._b[3][ext] = pc98->io->egc.outptr[12];
	pc98->io->egc.outptr++;
}

static void MEMCALL egcsftb_dnn_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
			pc98->io->egc.dstbit = 0;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
			pc98->io->egc.dstbit = 0;
		}
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
	}
	pc98->io->planes.egc_src._b[0][ext] = pc98->io->egc.outptr[0];
	pc98->io->planes.egc_src._b[1][ext] = pc98->io->egc.outptr[4];
	pc98->io->planes.egc_src._b[2][ext] = pc98->io->egc.outptr[8];
	pc98->io->planes.egc_src._b[3][ext] = pc98->io->egc.outptr[12];
	pc98->io->egc.outptr--;
}


// ****---4 -------8 --------
// ******-- -4------ --8----- --
// 1st -> data[0] >> (dst - src)
// 2nd -> (data[0] << (8 - (dst - src))) | (data[1] >> (dst - src))

static void MEMCALL egcsftb_upr_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
		}
		pc98->io->egc.dstbit = 0;
		pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[0] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[4] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[8] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[12] >> pc98->io->egc.sft8bitr);
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
		pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[0] << pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[1] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[4] << pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[5] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[8] << pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[9] >> pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[12] << pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[13] >> pc98->io->egc.sft8bitr);
		pc98->io->egc.outptr++;
	}
}


//          -------- 8------- 6-----**
//      --- -----8-- -----6-- ---*****
// 1st -> data[0] << (dst - src)
// 2nd -> (data[0] >> (8 - (dst - src))) | (data[-1] << (dst - src))

static void MEMCALL egcsftb_dnr_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
		}
		pc98->io->egc.dstbit = 0;
		pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[0] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[4] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[8] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[12] << pc98->io->egc.sft8bitr);
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
		pc98->io->egc.outptr--;
		pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[1] >> pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[0] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[5] >> pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[4] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[9] >> pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[8] << pc98->io->egc.sft8bitr);
		pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[13] >> pc98->io->egc.sft8bitl) |
							(pc98->io->egc.outptr[12] << pc98->io->egc.sft8bitr);
	}
}


// ****---4 -------8 --------
// **---4-- -----8-- ------
// 1st -> (data[0] << (src - dst)) | (data[1] >> (8 - (src - dst))
// 2nd -> (data[0] << (src - dst)) | (data[1] >> (8 - (src - dst))

static void MEMCALL egcsftb_upl_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
			pc98->io->egc.dstbit = 0;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
			pc98->io->egc.dstbit = 0;
		}
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_u1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
	}
	pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[0] << pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[1] >> pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[4] << pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[5] >> pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[8] << pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[9] >> pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[12] << pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[13] >> pc98->io->egc.sft8bitr);
	pc98->io->egc.outptr++;
}


//          -------- 8------- 3--*****
//             ----- ---8---- ---3--**
// 1st -> (data[0] >> (dst - src)) | (data[-1] << (8 - (src - dst))
// 2nd -> (data[0] >> (dst - src)) | (data[-1] << (8 - (src - dst))

static void MEMCALL egcsftb_dnl_sub(UINT ext) {

	if (pc98->io->egc.dstbit >= 8) {
		pc98->io->egc.dstbit -= 8;
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	if (pc98->io->egc.dstbit) {
		if ((pc98->io->egc.dstbit + pc98->io->egc.remain) >= 8) {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit + (7*8)];
			pc98->io->egc.remain -= (8 - pc98->io->egc.dstbit);
			pc98->io->egc.dstbit = 0;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d0[pc98->io->egc.dstbit +
														(pc98->io->egc.remain - 1) * 8];
			pc98->io->egc.remain = 0;
			pc98->io->egc.dstbit = 0;
		}
	}
	else {
		if (pc98->io->egc.remain >= 8) {
			pc98->io->egc.remain -= 8;
		}
		else {
			pc98->io->egc.srcmask._b[ext] = bytemask_d1[pc98->io->egc.remain - 1];
			pc98->io->egc.remain = 0;
		}
	}
	pc98->io->egc.outptr--;
	pc98->io->planes.egc_src._b[0][ext] = (pc98->io->egc.outptr[1] >> pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[0] << pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[1][ext] = (pc98->io->egc.outptr[5] >> pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[4] << pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[2][ext] = (pc98->io->egc.outptr[9] >> pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[8] << pc98->io->egc.sft8bitr);
	pc98->io->planes.egc_src._b[3][ext] = (pc98->io->egc.outptr[13] >> pc98->io->egc.sft8bitl) |
						(pc98->io->egc.outptr[12] << pc98->io->egc.sft8bitr);
}


static void MEMCALL egcsftb_upn0(UINT ext) {

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_upn_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_upn0(void) {

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_upn_sub(EGCADDR_L);
	if (pc98->io->egc.remain) {
		egcsftb_upn_sub(EGCADDR_H);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_H] = 0;
	}
	egcshift();
}

static void MEMCALL egcsftb_dnn0(UINT ext) {

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_dnn_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_dnn0(void) {

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_dnn_sub(EGCADDR_H);
	if (pc98->io->egc.remain) {
		egcsftb_dnn_sub(EGCADDR_L);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_L] = 0;
	}
	egcshift();
}


static void MEMCALL egcsftb_upr0(UINT ext) {		// dir:up srcbit < dstbit

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_upr_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_upr0(void) {			// dir:up srcbit < dstbit

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_upr_sub(EGCADDR_L);
	if (pc98->io->egc.remain) {
		egcsftb_upr_sub(EGCADDR_H);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_H] = 0;
	}
	egcshift();
}

static void MEMCALL egcsftb_dnr0(UINT ext) {		// dir:up srcbit < dstbit

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_dnr_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_dnr0(void) {			// dir:up srcbit < dstbit

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_dnr_sub(EGCADDR_H);
	if (pc98->io->egc.remain) {
		egcsftb_dnr_sub(EGCADDR_L);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_L] = 0;
	}
	egcshift();
}


static void MEMCALL egcsftb_upl0(UINT ext) {		// dir:up srcbit > dstbit

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_upl_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_upl0(void) {			// dir:up srcbit > dstbit

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_upl_sub(EGCADDR_L);
	if (pc98->io->egc.remain) {
		egcsftb_upl_sub(EGCADDR_H);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_H] = 0;
	}
	egcshift();
}

static void MEMCALL egcsftb_dnl0(UINT ext) {		// dir:up srcbit > dstbit

	if (pc98->io->egc.stack < (UINT)(8 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask._b[ext] = 0;
		return;
	}
	pc98->io->egc.stack -= (8 - pc98->io->egc.dstbit);
	egcsftb_dnl_sub(ext);
	if (!pc98->io->egc.remain) {
		egcshift();
	}
}

static void MEMCALL egcsftw_dnl0(void) {			// dir:up srcbit > dstbit

	if (pc98->io->egc.stack < (UINT)(16 - pc98->io->egc.dstbit)) {
		pc98->io->egc.srcmask.w = 0;
		return;
	}
	pc98->io->egc.stack -= (16 - pc98->io->egc.dstbit);
	egcsftb_dnl_sub(EGCADDR_H);
	if (pc98->io->egc.remain) {
		egcsftb_dnl_sub(EGCADDR_L);
		if (pc98->io->egc.remain) {
			return;
		}
	}
	else {
		pc98->io->egc.srcmask._b[EGCADDR_L] = 0;
	}
	egcshift();
}


typedef void (MEMCALL * EGCSFTB)(UINT ext);
typedef void (MEMCALL * EGCSFTW)(void);

static const EGCSFTB egcsftb[6] = {
		egcsftb_upn0,	egcsftb_dnn0,
		egcsftb_upr0,	egcsftb_dnr0,
		egcsftb_upl0,	egcsftb_dnl0};

static const EGCSFTW egcsftw[6] = {
		egcsftw_upn0,	egcsftw_dnn0,
		egcsftw_upr0,	egcsftw_dnr0,
		egcsftw_upl0,	egcsftw_dnl0};



// ---------------------------------------------------------------------------

static void MEMCALL shiftinput_byte(UINT ext) {

	if (pc98->io->egc.stack <= 16) {
		if (pc98->io->egc.srcbit >= 8) {
			pc98->io->egc.srcbit -= 8;
		}
		else {
			pc98->io->egc.stack += (8 - pc98->io->egc.srcbit);
			pc98->io->egc.srcbit = 0;
		}
		if (!(pc98->io->egc.sft & 0x1000)) {
			pc98->io->egc.inptr++;
		}
		else {
			pc98->io->egc.inptr--;
		}
	}
	pc98->io->egc.srcmask._b[ext] = 0xff;
	(*egcsftb[pc98->io->egc.func])(ext);
}

static void MEMCALL shiftinput_incw(void) {

	if (pc98->io->egc.stack <= 16) {
		pc98->io->egc.inptr += 2;
		if (pc98->io->egc.srcbit >= 8) {
			pc98->io->egc.outptr++;
		}
		pc98->io->egc.stack += (16 - pc98->io->egc.srcbit);
		pc98->io->egc.srcbit = 0;
	}
	pc98->io->egc.srcmask.w = 0xffff;
	(*egcsftw[pc98->io->egc.func])();
}

static void MEMCALL shiftinput_decw(void) {

	if (pc98->io->egc.stack <= 16) {
		pc98->io->egc.inptr -= 2;
		if (pc98->io->egc.srcbit >= 8) {
			pc98->io->egc.outptr--;
		}
		pc98->io->egc.stack += (16 - pc98->io->egc.srcbit);
		pc98->io->egc.srcbit = 0;
	}
	pc98->io->egc.srcmask.w = 0xffff;
	(*egcsftw[pc98->io->egc.func])();
}

#define	EGCOPE_SHIFTB											\
	do {														\
		if (pc98->io->egc.ope & 0x400) {									\
			pc98->io->egc.inptr[ 0] = (UINT8)value;						\
			pc98->io->egc.inptr[ 4] = (UINT8)value;						\
			pc98->io->egc.inptr[ 8] = (UINT8)value;						\
			pc98->io->egc.inptr[12] = (UINT8)value;						\
			shiftinput_byte(EGCADDR(ad & 1));					\
		}														\
	} while(0)

#define	EGCOPE_SHIFTW											\
	do {														\
		if (pc98->io->egc.ope & 0x400) {									\
			if (!(pc98->io->egc.sft & 0x1000)) {							\
				pc98->io->egc.inptr[ 0] = (UINT8)value;					\
				pc98->io->egc.inptr[ 1] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 4] = (UINT8)value;					\
				pc98->io->egc.inptr[ 5] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 8] = (UINT8)value;					\
				pc98->io->egc.inptr[ 9] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[12] = (UINT8)value;					\
				pc98->io->egc.inptr[13] = (UINT8)(value >> 8);			\
				shiftinput_incw();								\
			}													\
			else {												\
				pc98->io->egc.inptr[-1] = (UINT8)value;					\
				pc98->io->egc.inptr[ 0] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 3] = (UINT8)value;					\
				pc98->io->egc.inptr[ 4] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 7] = (UINT8)value;					\
				pc98->io->egc.inptr[ 8] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[11] = (UINT8)value;					\
				pc98->io->egc.inptr[12] = (UINT8)(value >> 8);			\
				shiftinput_decw();								\
			}													\
		}														\
	} while(0)

#define	EGCOPE_SHIFTW2											\
	do {														\
			if (!(pc98->io->egc.sft & 0x1000)) {							\
				pc98->io->egc.inptr[ 0] = (UINT8)value;					\
				pc98->io->egc.inptr[ 1] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 4] = (UINT8)value;					\
				pc98->io->egc.inptr[ 5] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 8] = (UINT8)value;					\
				pc98->io->egc.inptr[ 9] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[12] = (UINT8)value;					\
				pc98->io->egc.inptr[13] = (UINT8)(value >> 8);			\
				shiftinput_incw();								\
			}													\
			else {												\
				pc98->io->egc.inptr[-1] = (UINT8)value;					\
				pc98->io->egc.inptr[ 0] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 3] = (UINT8)value;					\
				pc98->io->egc.inptr[ 4] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[ 7] = (UINT8)value;					\
				pc98->io->egc.inptr[ 8] = (UINT8)(value >> 8);			\
				pc98->io->egc.inptr[11] = (UINT8)value;					\
				pc98->io->egc.inptr[12] = (UINT8)(value >> 8);			\
				shiftinput_decw();								\
			}													\
	} while(0)

// ----

static const UINT8 data_00[8] = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
static const UINT8 data_ff[8] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff};

static const EGCQUAD * MEMCALL ope_00(REG8 ope, UINT32 ad) {

	(void)ope;
	(void)ad;
	return((EGCQUAD *)data_00);
}

static const EGCQUAD * MEMCALL ope_0f(REG8 ope, UINT32 ad) {

	pc98->io->planes.egc_data.d[0] = ~pc98->io->planes.egc_src.d[0];
	pc98->io->planes.egc_data.d[1] = ~pc98->io->planes.egc_src.d[1];

	(void)ope;
	(void)ad;
	return(&pc98->io->planes.egc_data);
}

static const EGCQUAD * MEMCALL ope_c0(REG8 ope, UINT32 ad) {

	EGCQUAD	dst;

	dst.w[0] = *(UINT16 *)(&pc98->ram[ad + VRAM_B]);
	dst.w[1] = *(UINT16 *)(&pc98->ram[ad + VRAM_R]);
	dst.w[2] = *(UINT16 *)(&pc98->ram[ad + VRAM_G]);
	dst.w[3] = *(UINT16 *)(&pc98->ram[ad + VRAM_E]);
	pc98->io->planes.egc_data.d[0] = (pc98->io->planes.egc_src.d[0] & dst.d[0]);
	pc98->io->planes.egc_data.d[1] = (pc98->io->planes.egc_src.d[1] & dst.d[1]);

	(void)ope;
	(void)ad;
	return(&pc98->io->planes.egc_data);
}

static const EGCQUAD * MEMCALL ope_f0(REG8 ope, UINT32 ad) {

	(void)ope;
	(void)ad;
	return(&pc98->io->planes.egc_src);
}

static const EGCQUAD * MEMCALL ope_fc(REG8 ope, UINT32 ad) {

	EGCQUAD	dst;

	dst.w[0] = *(UINT16 *)(&pc98->ram[ad + VRAM_B]);
	dst.w[1] = *(UINT16 *)(&pc98->ram[ad + VRAM_R]);
	dst.w[2] = *(UINT16 *)(&pc98->ram[ad + VRAM_G]);
	dst.w[3] = *(UINT16 *)(&pc98->ram[ad + VRAM_E]);
	pc98->io->planes.egc_data.d[0] = pc98->io->planes.egc_src.d[0];
	pc98->io->planes.egc_data.d[0] |= ((~pc98->io->planes.egc_src.d[0]) & dst.d[0]);
	pc98->io->planes.egc_data.d[1] = pc98->io->planes.egc_src.d[1];
	pc98->io->planes.egc_data.d[1] |= ((~pc98->io->planes.egc_src.d[1]) & dst.d[1]);

	(void)ope;
	(void)ad;
	return(&pc98->io->planes.egc_data);
}

static const EGCQUAD * MEMCALL ope_ff(REG8 ope, UINT32 ad) {

	(void)ope;
	(void)ad;
	return((EGCQUAD *)data_ff);
}

static const EGCQUAD * MEMCALL ope_nd(REG8 ope, UINT32 ad) {

	EGCQUAD	pat;

	switch(pc98->io->egc.fgbg & 0x6000) {
		case 0x2000:
			pat.d[0] = pc98->io->egc.bgc.d[0];
			pat.d[1] = pc98->io->egc.bgc.d[1];
			break;

		case 0x4000:
			pat.d[0] = pc98->io->egc.fgc.d[0];
			pat.d[1] = pc98->io->egc.fgc.d[1];
			break;

		case 0x6000:
			pat.d[0] = pc98->io->egc.fgc.d[0];
			pat.d[1] = pc98->io->egc.bgc.d[1];
			break;


		default:
			if ((pc98->io->egc.ope & 0x0300) == 0x0100) {
				pat.d[0] = pc98->io->planes.egc_src.d[0];
				pat.d[1] = pc98->io->planes.egc_src.d[1];
			}
			else {
				pat.d[0] = pc98->io->egc.patreg.d[0];
				pat.d[1] = pc98->io->egc.patreg.d[1];
			}
			break;
	}

	pc98->io->planes.egc_data.d[0] = 0;
	pc98->io->planes.egc_data.d[1] = 0;
	if (ope & 0x80) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & pc98->io->planes.egc_src.d[0]);
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & pc98->io->planes.egc_src.d[1]);
	}
	if (ope & 0x40) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & pc98->io->planes.egc_src.d[0]);
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & pc98->io->planes.egc_src.d[1]);
	}
	if (ope & 0x08) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & (~pc98->io->planes.egc_src.d[0]));
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & (~pc98->io->planes.egc_src.d[1]));
	}
	if (ope & 0x04) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & (~pc98->io->planes.egc_src.d[0]));
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & (~pc98->io->planes.egc_src.d[1]));
	}
	(void)ad;
	return(&pc98->io->planes.egc_data);
}

static const EGCQUAD * MEMCALL ope_np(REG8 ope, UINT32 ad) {

	EGCQUAD	dst;

	dst.w[0] = *(UINT16 *)(&pc98->ram[ad + VRAM_B]);
	dst.w[1] = *(UINT16 *)(&pc98->ram[ad + VRAM_R]);
	dst.w[2] = *(UINT16 *)(&pc98->ram[ad + VRAM_G]);
	dst.w[3] = *(UINT16 *)(&pc98->ram[ad + VRAM_E]);

	pc98->io->planes.egc_data.d[0] = 0;
	pc98->io->planes.egc_data.d[1] = 0;
	if (ope & 0x80) {
		pc98->io->planes.egc_data.d[0] |= (pc98->io->planes.egc_src.d[0] & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= (pc98->io->planes.egc_src.d[1] & dst.d[1]);
	}
	if (ope & 0x20) {
		pc98->io->planes.egc_data.d[0] |= (pc98->io->planes.egc_src.d[0] & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= (pc98->io->planes.egc_src.d[1] & (~dst.d[1]));
	}
	if (ope & 0x08) {
		pc98->io->planes.egc_data.d[0] |= ((~pc98->io->planes.egc_src.d[0]) & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= ((~pc98->io->planes.egc_src.d[1]) & dst.d[1]);
	}
	if (ope & 0x02) {
		pc98->io->planes.egc_data.d[0] |= ((~pc98->io->planes.egc_src.d[0]) & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= ((~pc98->io->planes.egc_src.d[1]) & (~dst.d[1]));
	}
	return(&pc98->io->planes.egc_data);
}

static const EGCQUAD * MEMCALL ope_xx(REG8 ope, UINT32 ad) {

	EGCQUAD	pat;
	EGCQUAD	dst;

	switch(pc98->io->egc.fgbg & 0x6000) {
		case 0x2000:
			pat.d[0] = pc98->io->egc.bgc.d[0];
			pat.d[1] = pc98->io->egc.bgc.d[1];
			break;

		case 0x4000:
			pat.d[0] = pc98->io->egc.fgc.d[0];
			pat.d[1] = pc98->io->egc.fgc.d[1];
			break;

		case 0x6000:
			pat.d[0] = pc98->io->egc.fgc.d[0];
			pat.d[1] = pc98->io->egc.bgc.d[1];
			break;

		default:
			if ((pc98->io->egc.ope & 0x0300) == 0x0100) {
				pat.d[0] = pc98->io->planes.egc_src.d[0];
				pat.d[1] = pc98->io->planes.egc_src.d[1];
			}
			else {
				pat.d[0] = pc98->io->egc.patreg.d[0];
				pat.d[1] = pc98->io->egc.patreg.d[1];
			}
			break;
	}
	dst.w[0] = *(UINT16 *)(&pc98->ram[ad + VRAM_B]);
	dst.w[1] = *(UINT16 *)(&pc98->ram[ad + VRAM_R]);
	dst.w[2] = *(UINT16 *)(&pc98->ram[ad + VRAM_G]);
	dst.w[3] = *(UINT16 *)(&pc98->ram[ad + VRAM_E]);

	pc98->io->planes.egc_data.d[0] = 0;
	pc98->io->planes.egc_data.d[1] = 0;
	if (ope & 0x80) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & pc98->io->planes.egc_src.d[0] & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & pc98->io->planes.egc_src.d[1] & dst.d[1]);
	}
	if (ope & 0x40) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & pc98->io->planes.egc_src.d[0] & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & pc98->io->planes.egc_src.d[1] & dst.d[1]);
	}
	if (ope & 0x20) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & pc98->io->planes.egc_src.d[0] & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & pc98->io->planes.egc_src.d[1] & (~dst.d[1]));
	}
	if (ope & 0x10) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & pc98->io->planes.egc_src.d[0] & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & pc98->io->planes.egc_src.d[1] & (~dst.d[1]));
	}
	if (ope & 0x08) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & (~pc98->io->planes.egc_src.d[0]) & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & (~pc98->io->planes.egc_src.d[1]) & dst.d[1]);
	}
	if (ope & 0x04) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & (~pc98->io->planes.egc_src.d[0]) & dst.d[0]);
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & (~pc98->io->planes.egc_src.d[1]) & dst.d[1]);
	}
	if (ope & 0x02) {
		pc98->io->planes.egc_data.d[0] |= (pat.d[0] & (~pc98->io->planes.egc_src.d[0]) & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= (pat.d[1] & (~pc98->io->planes.egc_src.d[1]) & (~dst.d[1]));
	}
	if (ope & 0x01) {
		pc98->io->planes.egc_data.d[0] |= ((~pat.d[0]) & (~pc98->io->planes.egc_src.d[0]) & (~dst.d[0]));
		pc98->io->planes.egc_data.d[1] |= ((~pat.d[1]) & (~pc98->io->planes.egc_src.d[1]) & (~dst.d[1]));
	}
	return(&pc98->io->planes.egc_data);
}

typedef const EGCQUAD * (MEMCALL * OPEFN)(REG8 ope, UINT32 ad);

static const OPEFN opefn[256] = {
			ope_00, ope_xx, ope_xx, ope_np,
 			ope_xx, ope_nd, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_nd, ope_xx,
 			ope_np, ope_xx, ope_xx, ope_0f,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
			 ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
			 ope_xx, ope_xx, ope_xx, ope_xx,
			ope_np, ope_xx, ope_xx, ope_np,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_np, ope_xx, ope_xx, ope_np,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_nd, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_nd, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_nd, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_nd,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_nd, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_nd, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_nd, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_nd,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_c0, ope_xx, ope_xx, ope_np,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_np, ope_xx, ope_xx, ope_np,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_xx, ope_xx,
 			ope_xx, ope_xx, ope_xx, ope_xx,
			ope_f0, ope_xx, ope_xx, ope_np,
 			ope_xx, ope_nd, ope_xx, ope_xx,
			ope_xx, ope_xx, ope_nd, ope_xx,
 			ope_fc, ope_xx, ope_xx, ope_ff};


// ----

static const EGCQUAD * MEMCALL egc_opeb(UINT32 ad, REG8 value) {

	UINT	tmp;

	pc98->io->egc.mask2.w = pc98->io->egc.mask.w;
	switch(pc98->io->egc.ope & 0x1800) {
		case 0x0800:
			EGCOPE_SHIFTB;
			pc98->io->egc.mask2.w &= pc98->io->egc.srcmask.w;
			tmp = pc98->io->egc.ope & 0xff;
			return((*opefn[tmp])((REG8)tmp, ad & (~1)));

		case 0x1000:
			switch(pc98->io->egc.fgbg & 0x6000) {
				case 0x2000:
					return(&pc98->io->egc.bgc);

				case 0x4000:
					return(&pc98->io->egc.fgc);

				default:
					EGCOPE_SHIFTB;
					pc98->io->egc.mask2.w &= pc98->io->egc.srcmask.w;
					return(&pc98->io->planes.egc_src);
			}
			break;

		default:
			tmp = value & 0xff;
			tmp = tmp | (tmp << 8);
			pc98->io->planes.egc_data.w[0] = (UINT16)tmp;
			pc98->io->planes.egc_data.w[1] = (UINT16)tmp;
			pc98->io->planes.egc_data.w[2] = (UINT16)tmp;
			pc98->io->planes.egc_data.w[3] = (UINT16)tmp;
			return(&pc98->io->planes.egc_data);
	}
}

static const EGCQUAD * MEMCALL egc_opew(UINT32 ad, REG16 value) {

	UINT	tmp;

	pc98->io->egc.mask2.w = pc98->io->egc.mask.w;
	switch(pc98->io->egc.ope & 0x1800) {
		case 0x0800:
			EGCOPE_SHIFTW;
			pc98->io->egc.mask2.w &= pc98->io->egc.srcmask.w;
			tmp = pc98->io->egc.ope & 0xff;
			return((*opefn[tmp])((REG8)tmp, ad));

		case 0x1000:
	     EGCOPE_SHIFTW2;
            pc98->io->egc.mask2.w &= pc98->io->egc.srcmask.w;
			switch(pc98->io->egc.fgbg & 0x6000) {
				case 0x2000:
					return(&pc98->io->egc.bgc);
				case 0x4000:
					return(&pc98->io->egc.fgc);
				default:
					return(&pc98->io->egc.patreg);
			}
			break;

		default:
#if defined(BYTESEX_BIG)
			value = ((value >> 8) & 0xff) | ((value & 0xff) << 8);
#endif
			pc98->io->planes.egc_data.w[0] = (UINT16)value;
			pc98->io->planes.egc_data.w[1] = (UINT16)value;
			pc98->io->planes.egc_data.w[2] = (UINT16)value;
			pc98->io->planes.egc_data.w[3] = (UINT16)value;
			EGCOPE_SHIFTW2;
			pc98->io->egc.mask2.w &= pc98->io->egc.srcmask.w;
			return(&pc98->io->planes.egc_data);
	}
}


// ----

REG8 MEMCALL egc_readbyte(UINT32 addr) {

	UINT32	ad;
	UINT	ext;

	if (pc98->io->gdcs.access) {
		addr += VRAM_STEP;
	}
	ad = VRAMADDRMASKEX(addr);
	ext = EGCADDR(addr & 1);
	pc98->io->egc.lastvram._b[0][ext] = pc98->ram[ad + VRAM_B];
	pc98->io->egc.lastvram._b[1][ext] = pc98->ram[ad + VRAM_R];
	pc98->io->egc.lastvram._b[2][ext] = pc98->ram[ad + VRAM_G];
	pc98->io->egc.lastvram._b[3][ext] = pc98->ram[ad + VRAM_E];

	// shift input
	if (!(pc98->io->egc.ope & 0x400)) {
		pc98->io->egc.inptr[0] = pc98->io->egc.lastvram._b[0][ext];
		pc98->io->egc.inptr[4] = pc98->io->egc.lastvram._b[1][ext];
		pc98->io->egc.inptr[8] = pc98->io->egc.lastvram._b[2][ext];
		pc98->io->egc.inptr[12] = pc98->io->egc.lastvram._b[3][ext];
		shiftinput_byte(ext);
	}

	if ((pc98->io->egc.ope & 0x0300) == 0x0100) {
		pc98->io->egc.patreg._b[0][ext] = pc98->ram[ad + VRAM_B];
		pc98->io->egc.patreg._b[1][ext] = pc98->ram[ad + VRAM_R];
		pc98->io->egc.patreg._b[2][ext] = pc98->ram[ad + VRAM_G];
		pc98->io->egc.patreg._b[3][ext] = pc98->ram[ad + VRAM_E];
	}
	if (!(pc98->io->egc.ope & 0x2000)) {
		int pl = (pc98->io->egc.fgbg >> 8) & 3;
		if (!(pc98->io->egc.ope & 0x400)) {
			return(pc98->io->planes.egc_src._b[pl][ext]);
		}
		else {
			return(pc98->ram[ad + planead[pl]]);
		}
	}
	return(pc98->ram[addr]);
}


void MEMCALL egc_writebyte(UINT32 addr, REG8 value) {

	UINT		ext;
const EGCQUAD	*data;
	addr = LOW15(addr);
	ext = EGCADDR(addr & 1);
	if (!pc98->io->gdcs.access) {
		pc98->io->gdcs.grphdisp |= 1;
		pc98->video->vramupdate[addr] |= 0x01;
	}
	else {
		pc98->io->gdcs.grphdisp |= 2;
		pc98->video->vramupdate[addr] |= 0x02;
		addr += VRAM_STEP;
	}
	if ((pc98->io->egc.ope & 0x0300) == 0x0200) {
		pc98->io->egc.patreg._b[0][ext] = pc98->ram[addr + VRAM_B];
		pc98->io->egc.patreg._b[1][ext] = pc98->ram[addr + VRAM_R];
		pc98->io->egc.patreg._b[2][ext] = pc98->ram[addr + VRAM_G];
		pc98->io->egc.patreg._b[3][ext] = pc98->ram[addr + VRAM_E];
	}

	data = egc_opeb(addr, value);
	if (pc98->io->egc.mask2._b[ext]) {
		if (!(pc98->io->egc.access & 1)) {
			pc98->ram[addr + VRAM_B] &= ~pc98->io->egc.mask2._b[ext];
			pc98->ram[addr + VRAM_B] |= data->_b[0][ext] & pc98->io->egc.mask2._b[ext];
		}
		if (!(pc98->io->egc.access & 2)) {
			pc98->ram[addr + VRAM_R] &= ~pc98->io->egc.mask2._b[ext];
			pc98->ram[addr + VRAM_R] |= data->_b[1][ext] & pc98->io->egc.mask2._b[ext];
		}
		if (!(pc98->io->egc.access & 4)) {
			pc98->ram[addr + VRAM_G] &= ~pc98->io->egc.mask2._b[ext];
			pc98->ram[addr + VRAM_G] |= data->_b[2][ext] & pc98->io->egc.mask2._b[ext];
		}
		if (!(pc98->io->egc.access & 8)) {
			pc98->ram[addr + VRAM_E] &= ~pc98->io->egc.mask2._b[ext];
			pc98->ram[addr + VRAM_E] |= data->_b[3][ext] & pc98->io->egc.mask2._b[ext];
		}
	}
}

REG16 MEMCALL egc_readword(UINT32 addr) {
/*	
	UINT32	ad;
	int pl;

	__ASSERT(!(addr & 1));
	if (gdcs.access) {
		addr += VRAM_STEP;
	}
	ad = VRAMADDRMASKEX(addr);
	egc.lastvram.w[0] = *(UINT16 *)(&mem[ad + VRAM_B]);
	egc.lastvram.w[1] = *(UINT16 *)(&mem[ad + VRAM_R]);
	egc.lastvram.w[2] = *(UINT16 *)(&mem[ad + VRAM_G]);
	egc.lastvram.w[3] = *(UINT16 *)(&mem[ad + VRAM_E]);

	// shift input
	pl = (egc.fgbg >> 8) & 3;
	if (!(egc.ope & 0x400)) {
		if (!(egc.sft & 0x1000)) {
			if(!(egc.ope & 0x2000)){
					egc.inptr[ 4*pl+0] = egc.lastvram._b[pl][EGCADDR_L];
					egc.inptr[ 4*pl+1] = egc.lastvram._b[pl][EGCADDR_L];
			}else{
			egc.inptr[ 0] = egc.lastvram._b[0][EGCADDR_L];
			egc.inptr[ 1] = egc.lastvram._b[0][EGCADDR_H];
			egc.inptr[ 4] = egc.lastvram._b[1][EGCADDR_L];
			egc.inptr[ 5] = egc.lastvram._b[1][EGCADDR_H];
			egc.inptr[ 8] = egc.lastvram._b[2][EGCADDR_L];
			egc.inptr[ 9] = egc.lastvram._b[2][EGCADDR_H];
			egc.inptr[12] = egc.lastvram._b[3][EGCADDR_L];
			egc.inptr[13] = egc.lastvram._b[3][EGCADDR_H];
			
			shiftinput_incw();
			}
		}else {
			egc.inptr[-1] = egc.lastvram._b[0][EGCADDR_L];
			egc.inptr[ 0] = egc.lastvram._b[0][EGCADDR_H];
			egc.inptr[ 3] = egc.lastvram._b[1][EGCADDR_L];
			egc.inptr[ 4] = egc.lastvram._b[1][EGCADDR_H];
			egc.inptr[ 7] = egc.lastvram._b[2][EGCADDR_L];
			egc.inptr[ 8] = egc.lastvram._b[2][EGCADDR_H];
			egc.inptr[11] = egc.lastvram._b[3][EGCADDR_L];
			egc.inptr[12] = egc.lastvram._b[3][EGCADDR_H];
			shiftinput_decw();
		}
	}

	if ((egc.ope & 0x0300) == 0x0100) {
		egc.patreg.d[0] = egc.lastvram.d[0];
		egc.patreg.d[1] = egc.lastvram.d[1];
	}
	if (!(egc.ope & 0x2000)) {

//		if (!(egc.ope & 0x400)) {
//			return(LOADINTELWORD(egc_src._b[pl]));
//		}
//		else {
			UINT temp0,temp1,temp2,temp_1,temp_2;
			UINT16 tempx;
			UINT32 temp;
			if(ad > 3)temp_2 =mem[ad -3 + planead[pl]];
			if(ad > 2)temp_1 =mem[ad -2 + planead[pl]];
			if(ad > 1)temp0 = mem[ad -1 + planead[pl]];
			temp1 = mem[ad -0 + planead[pl]];
			temp2 = mem[ad +1 + planead[pl]];
			if( ((egc.sft & 0xf0)>>4) < (egc.sft & 0xf)){//sftcopy1?
				temp = (temp_2 << 24)|(temp_1<<16)|(temp0 <<8)|(temp1);
				temp = (temp << (egc.sft & 0x0f) ) >> ((egc.sft & 0xf0)>>4);
				temp = temp >> 8;
				tempx = (temp & 0xff00)>>8;
				tempx |= (temp & 0xff)<<8;
				return tempx;
			}else{							//sftcopy
				temp = (temp0 <<16)|(temp1 <<8)|temp2;
				temp = (temp << (egc.sft & 0x0f) ) >> ((egc.sft & 0xf0)>>4);
				tempx = (temp & 0xff00)>>8;
				tempx |= (temp & 0xff)<<8;
				return tempx;
			}
//		}
	}
	{
		int fg1,fg2,fg4,fg8;
		UINT16 temp3;
		if(!(egc.access & 1))fg1 = (egc.fg&1)|(egc.fg&1)<<1|(egc.fg&1)<<2|(egc.fg&1)<<3|(egc.fg&1)<<4|(egc.fg&1)<<5|(egc.fg&1)<<6|(egc.fg&1)<<7; 
		if(!(egc.access & 1))fg2 = (egc.fg&2)|(egc.fg&2)<<1|(egc.fg&2)<<2|(egc.fg&2)<<3|(egc.fg&2)<<4|(egc.fg&2)<<5|(egc.fg&2)<<6|(egc.fg&2)<<7; 
		if(!(egc.access & 1))fg4 = (egc.fg&4)|(egc.fg&4)<<1|(egc.fg&4)<<2|(egc.fg&4)<<3|(egc.fg&4)<<4|(egc.fg&4)<<5|(egc.fg&4)<<6|(egc.fg&4)<<7; 
		if(!(egc.access & 1))fg8 = (egc.fg&8)|(egc.fg&8)<<1|(egc.fg&8)<<2|(egc.fg&8)<<3|(egc.fg&8)<<4|(egc.fg&8)<<5|(egc.fg&8)<<6|(egc.fg&8)<<7; 
            temp3  = *(UINT16 *)(&mem[ad + VRAM_B]) ^ fg1;
            temp3 |= *(UINT16 *)(&mem[ad + VRAM_R]) ^ fg2;
            temp3 |= *(UINT16 *)(&mem[ad + VRAM_G]) ^ fg4;
            temp3 |= *(UINT16 *)(&mem[ad + VRAM_E]) ^ fg8;
	        return (~temp3);
	}
//	return(LOADINTELWORD(mem + addr));*/

	
	UINT32	ad;

	__ASSERT(!(addr & 1));
	if (pc98->io->gdcs.access) {
		addr += VRAM_STEP;
	}
	ad = VRAMADDRMASKEX(addr);
	pc98->io->egc.lastvram.w[0] = *(UINT16 *)(&pc98->ram[ad + VRAM_B]);
	pc98->io->egc.lastvram.w[1] = *(UINT16 *)(&pc98->ram[ad + VRAM_R]);
	pc98->io->egc.lastvram.w[2] = *(UINT16 *)(&pc98->ram[ad + VRAM_G]);
	pc98->io->egc.lastvram.w[3] = *(UINT16 *)(&pc98->ram[ad + VRAM_E]);

	// shift input
	if (!(pc98->io->egc.ope & 0x400)) {
		if (!(pc98->io->egc.sft & 0x1000)) {
			pc98->io->egc.inptr[ 0] = pc98->io->egc.lastvram._b[0][EGCADDR_L];
			pc98->io->egc.inptr[ 1] = pc98->io->egc.lastvram._b[0][EGCADDR_H];
			pc98->io->egc.inptr[ 4] = pc98->io->egc.lastvram._b[1][EGCADDR_L];
			pc98->io->egc.inptr[ 5] = pc98->io->egc.lastvram._b[1][EGCADDR_H];
			pc98->io->egc.inptr[ 8] = pc98->io->egc.lastvram._b[2][EGCADDR_L];
			pc98->io->egc.inptr[ 9] = pc98->io->egc.lastvram._b[2][EGCADDR_H];
			pc98->io->egc.inptr[12] = pc98->io->egc.lastvram._b[3][EGCADDR_L];
			pc98->io->egc.inptr[13] = pc98->io->egc.lastvram._b[3][EGCADDR_H];
			shiftinput_incw();
		}
		else {
			pc98->io->egc.inptr[-1] = pc98->io->egc.lastvram._b[0][EGCADDR_L];
			pc98->io->egc.inptr[ 0] = pc98->io->egc.lastvram._b[0][EGCADDR_H];
			pc98->io->egc.inptr[ 3] = pc98->io->egc.lastvram._b[1][EGCADDR_L];
			pc98->io->egc.inptr[ 4] = pc98->io->egc.lastvram._b[1][EGCADDR_H];
			pc98->io->egc.inptr[ 7] = pc98->io->egc.lastvram._b[2][EGCADDR_L];
			pc98->io->egc.inptr[ 8] = pc98->io->egc.lastvram._b[2][EGCADDR_H];
			pc98->io->egc.inptr[11] = pc98->io->egc.lastvram._b[3][EGCADDR_L];
			pc98->io->egc.inptr[12] = pc98->io->egc.lastvram._b[3][EGCADDR_H];
			shiftinput_decw();
		}
	}

	if ((pc98->io->egc.ope & 0x0300) == 0x0100) {
		pc98->io->egc.patreg.d[0] = pc98->io->egc.lastvram.d[0];
		pc98->io->egc.patreg.d[1] = pc98->io->egc.lastvram.d[1];
	}
	if (!(pc98->io->egc.ope & 0x2000)) {
		int pl = (pc98->io->egc.fgbg >> 8) & 3;
		if (!(pc98->io->egc.ope & 0x400)) {
			return(LOADINTELWORD(pc98->io->planes.egc_src._b[pl]));
		}
		else {
			return(LOADINTELWORD(pc98->ram + ad + planead[pl]));
		}
	}
	return(LOADINTELWORD(pc98->ram + addr));
	
}

void MEMCALL egc_writeword(UINT32 addr, REG16 value) {

const EGCQUAD	*data;

	__ASSERT(!(addr & 1));
	addr = LOW15(addr);
	if (!pc98->io->gdcs.access) {
		pc98->io->gdcs.grphdisp |= 1;
		*(UINT16 *)(pc98->video->vramupdate + addr) |= 0x0101;
	}
	else {
		pc98->io->gdcs.grphdisp |= 2;
		*(UINT16 *)(pc98->video->vramupdate + addr) |= 0x0202;
		addr += VRAM_STEP;
	}
	if ((pc98->io->egc.ope & 0x0300) == 0x0200) {
		pc98->io->egc.patreg.w[0] = *(UINT16 *)(&pc98->ram[addr + VRAM_B]);
		pc98->io->egc.patreg.w[1] = *(UINT16 *)(&pc98->ram[addr + VRAM_R]);
		pc98->io->egc.patreg.w[2] = *(UINT16 *)(&pc98->ram[addr + VRAM_G]);
		pc98->io->egc.patreg.w[3] = *(UINT16 *)(&pc98->ram[addr + VRAM_E]);
	}
	data = egc_opew(addr, value);
	if (pc98->io->egc.mask2.w) {
		if (!(pc98->io->egc.access & 1)) {
			*(UINT16 *)(&pc98->ram[addr + VRAM_B]) &= ~pc98->io->egc.mask2.w;
			*(UINT16 *)(&pc98->ram[addr + VRAM_B]) |= data->w[0] & pc98->io->egc.mask2.w;
		}
		if (!(pc98->io->egc.access & 2)) {
			*(UINT16 *)(&pc98->ram[addr + VRAM_R]) &= ~pc98->io->egc.mask2.w;
			*(UINT16 *)(&pc98->ram[addr + VRAM_R]) |= data->w[1] & pc98->io->egc.mask2.w;
		}
		if (!(pc98->io->egc.access & 4)) {
			*(UINT16 *)(&pc98->ram[addr + VRAM_G]) &= ~pc98->io->egc.mask2.w;
			*(UINT16 *)(&pc98->ram[addr + VRAM_G]) |= data->w[2] & pc98->io->egc.mask2.w;
		}
		if (!(pc98->io->egc.access & 8)) {
			*(UINT16 *)(&pc98->ram[addr + VRAM_E]) &= ~pc98->io->egc.mask2.w;
			*(UINT16 *)(&pc98->ram[addr + VRAM_E]) |= data->w[3] & pc98->io->egc.mask2.w;
		}
	}
}


// ----

REG8 MEMCALL memegc_rd8(UINT32 addr) {

	CPU_REMCLOCK -= MEMWAIT_GRCG;
	return(egc_readbyte(addr));
}

void MEMCALL memegc_wr8(UINT32 addr, REG8 value) {

	CPU_REMCLOCK -= MEMWAIT_GRCG;
	egc_writebyte(addr, value);
}

REG16 MEMCALL memegc_rd16(UINT32 addr) {

	CPU_REMCLOCK -= MEMWAIT_GRCG;
	if (!(addr & 1)) {
		return(egc_readword(addr));
	}
	else if (!(pc98->io->egc.sft & 0x1000)) {
		REG16 ret;
		ret = egc_readbyte(addr);
		ret |= egc_readbyte(addr+1) << 8;
		return(ret);
	}
	else {
		REG16 ret;
		ret = egc_readbyte(addr+1) << 8;
		ret |= egc_readbyte(addr);
		return(ret);
	}
}

void MEMCALL memegc_wr16(UINT32 addr, REG16 value) {

	CPU_REMCLOCK -= MEMWAIT_GRCG;
	if (!(addr & 1)) {
		egc_writeword(addr, value);
	}
	else if (!(pc98->io->egc.sft & 0x1000)) {
		egc_writebyte(addr, (REG8)value);
		egc_writebyte(addr+1, (REG8)(value >> 8));
	}
	else {
		egc_writebyte(addr+1, (REG8)(value >> 8));
		egc_writebyte(addr, (REG8)value);
	}
}

UINT32 MEMCALL memegc_rd32(UINT32 address){
	UINT32 r = (UINT32)memegc_rd16(address);
	r |= (UINT32)memegc_rd16(address+2) << 16;
	return r;
}

void MEMCALL memegc_wr32(UINT32 address, UINT32 value){
	memegc_wr16(address, (REG16)value);
	memegc_wr16(address+2, (REG16)(value >> 16));
}
