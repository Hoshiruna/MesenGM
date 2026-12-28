/*
 * Copyright (c) 2012 NONAKA Kimihiro
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <compiler.h>
#include <pccore.h>
#include <ia32/cpu.h>
#include "ia32/ia32.mcr"
#include "ia32/inst_table.h"

#include <ia32/instructions/fpu/fp.h>
#include "ia32/instructions/fpu/fpumem.h"

void CPUCALL
fpu_initialize(int initreg)
{
	static void (*const enabled[8])(void) = {SF_ESC0, SF_ESC1, SF_ESC2, SF_ESC3, SF_ESC4, SF_ESC5, SF_ESC6, SF_ESC7};
	static void (*const disabled[8])(void) = {NOFPU_ESC0, NOFPU_ESC1, NOFPU_ESC2, NOFPU_ESC3, NOFPU_ESC4, NOFPU_ESC5, NOFPU_ESC6, NOFPU_ESC7};
	const int present = (pc98->cpu->id.cpu_feature & CPU_FEATURE_FPU) != 0;
	for (int mode = 0; mode < 2; mode++) {
		pc98->cpu->extended[mode][0xae] = present ? SF_FPU_FXSAVERSTOR : NOFPU_FPU_FXSAVERSTOR;
		for (int i = 0; i < 8; i++) {
			pc98->cpu->primary[mode][0xd8 + i] = present ? enabled[i] : disabled[i];
		}
	}
	if (initreg) {
		softfloat_exceptionFlags = 0;
		if (present) SF_FPU_FINIT();
		else NOFPU_FPU_FINIT();
	}
}

void
fpu_statesave_load(void)
{
	// Convert older double-precision snapshots before resuming x87 operations.
	if (pc98->cpu->id.fpu_type == FPU_TYPE_DOSBOX2 || pc98->cpu->id.fpu_type == FPU_TYPE_DOSBOX) {
		for (int i = 0; i < 8; i++) {
			sw_float64_t value;
			memcpy(&value, &FPU_STAT.reg[i].d64, sizeof(value));
			FPU_STAT.reg[i].d = f64_to_extF80(value);
		}
		pc98->cpu->id.fpu_type = FPU_TYPE_SOFTFLOAT;
	}
	if (pc98->cpu->id.fpu_type == FPU_TYPE_SOFTFLOAT) {
		const UINT16 statusword = FPU_STATUSWORD;
		UINT8 result = 0;
		if (statusword & (1 << 0)) result |= softfloat_flag_invalid;
		if (statusword & (1 << 2)) result |= softfloat_flag_infinite;
		if (statusword & (1 << 3)) result |= softfloat_flag_overflow;
		if (statusword & (1 << 4)) result |= softfloat_flag_underflow;
		if (statusword & (1 << 5)) result |= softfloat_flag_inexact;
		softfloat_exceptionFlags = result;
		switch (FPU_STAT.round) {
		case ROUND_Nearest:
			softfloat_roundingMode = softfloat_round_near_even;
			break;
		case ROUND_Down:
			softfloat_roundingMode = softfloat_round_min;
			break;
		case ROUND_Up:
			softfloat_roundingMode = softfloat_round_max;
			break;
		case ROUND_Chop:
			softfloat_roundingMode = softfloat_round_minMag;
			break;
		default:
			break;
		}
	}
}

char *
fpu_reg2str(void)
{
	return NULL;
}

/*
 * FPU memory access function
 */
#if defined(USE_FPU)
static INLINE void
fpu_set_dataptr(UINT16 seg, UINT32 address)
{
	FPU_DATAPTR_SEG = CPU_REGS_SREG(seg);
	FPU_DATAPTR_OFFSET = address;
}

UINT8 MEMCALL
fpu_memoryread_b(UINT32 address)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	return cpu_vmemoryread_b(seg, address);
}

UINT16 MEMCALL
fpu_memoryread_w(UINT32 address)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	return cpu_vmemoryread_w(seg, address);
}

UINT32 MEMCALL
fpu_memoryread_d(UINT32 address)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	return cpu_vmemoryread_d(seg, address);
}

UINT64 MEMCALL
fpu_memoryread_q(UINT32 address)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	return cpu_vmemoryread_q(seg, address);
}

REG80 MEMCALL
fpu_memoryread_f(UINT32 address)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	return cpu_vmemoryread_f(seg, address);
}

float MEMCALL
fpu_memoryread_f32(UINT32 address)
{
	UINT16 seg;
	union {
		float f;
		UINT32 l;
	} val;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	val.l = cpu_vmemoryread_d(seg, address);
	return val.f;
}

double MEMCALL
fpu_memoryread_f64(UINT32 address)
{
	UINT16 seg;
	union {
		double f;
		UINT64 q;
	} val;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	val.q = cpu_vmemoryread_q(seg, address);
	return val.f;
}

void MEMCALL
fpu_memorywrite_b(UINT32 address, UINT8 value)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_b(seg, address, value);
}

void MEMCALL
fpu_memorywrite_w(UINT32 address, UINT16 value)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_w(seg, address, value);
}

void MEMCALL
fpu_memorywrite_d(UINT32 address, UINT32 value)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_d(seg, address, value);
}

void MEMCALL
fpu_memorywrite_q(UINT32 address, UINT64 value)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_q(seg, address, value);
}

void MEMCALL
fpu_memorywrite_f(UINT32 address, REG80 *value)
{
	UINT16 seg;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_f(seg, address, value);
}

void MEMCALL
fpu_memorywrite_f32(UINT32 address, float value)
{
	UINT16 seg;
	union {
		float f;
		UINT32 l;
	} val;

	val.f = value;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_d(seg, address, val.l);
}

void MEMCALL
fpu_memorywrite_f64(UINT32 address, double value)
{
	UINT16 seg;
	union {
		double f;
		UINT64 q;
	} val;

	val.f = value;

	seg = CPU_INST_SEGREG_INDEX;
	fpu_set_dataptr(seg, address);
	cpu_vmemorywrite_q(seg, address, val.q);
}
#endif

void
FPU_FWAIT(void)
{
#if defined(USE_FPU)
	// FPUなしなら何もしない
	if(!(pc98->cpu->id.cpu_feature & CPU_FEATURE_FPU)){
		return;
	}
	// タスクスイッチまたはMPでNM(デバイス使用不可例外)を発生させる
	if ((CPU_CR0 & (CPU_CR0_MP|CPU_CR0_TS))==(CPU_CR0_MP|CPU_CR0_TS)) {
		EXCEPTION(NM_EXCEPTION, 0);
	}
	
	// Check exception
	if((FPU_STATUSWORD & ~FPU_CTRLWORD) & 0x3F){
		EXCEPTION(MF_EXCEPTION, 0);
	}
#endif
}
