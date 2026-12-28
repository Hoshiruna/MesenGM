/*
 * Copyright (c) 2003-2004 NONAKA Kimihiro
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

#pragma once
// Internal header included after cpucore.h. The TLB caches host pointers and must
// be rebuilt on restore, never copied to a save state.
typedef void(MEMCALL* MEM8WRITE)(UINT32 address, REG8 value);
typedef REG8(MEMCALL* MEM8READ)(UINT32 address);
typedef void(MEMCALL* MEM16WRITE)(UINT32 address, REG16 value);
typedef REG16(MEMCALL* MEM16READ)(UINT32 address);
typedef void(MEMCALL* MEM32WRITE)(UINT32 address, UINT32 value);
typedef UINT32(MEMCALL* MEM32READ)(UINT32 address);
typedef struct
{
	MEM8READ rd8[0x22];
	MEM8WRITE wr8[0x22];
	MEM16READ rd16[0x22];
	MEM16WRITE wr16[0x22];
	MEM32READ rd32[0x22];
	MEM32WRITE wr32[0x22];
} MEMFN0;
#define MEMP_FASTMMIO_LOW_LIMIT      0x00100000UL
#define MEMP_FASTMMIO_MID_LIMIT      0x01000000UL
#define MEMP_FASTMMIO_LOW_SHIFT      12
#define MEMP_FASTMMIO_MID_SHIFT      16
#define MEMP_FASTMMIO_HIGH_SHIFT     20
#define MEMP_FASTMMIO_LOW_COUNT      (MEMP_FASTMMIO_LOW_LIMIT >> MEMP_FASTMMIO_LOW_SHIFT)
#define MEMP_FASTMMIO_MID_COUNT      ((MEMP_FASTMMIO_MID_LIMIT - MEMP_FASTMMIO_LOW_LIMIT) >> MEMP_FASTMMIO_MID_SHIFT)
#define MEMP_FASTMMIO_HIGH_COUNT     0x1000

enum
{
	Pc98TlbCount = 2,
	Pc98TlbEntries = 64
};
struct tlb_entry
{
	UINT32 tag;
	UINT32 paddr;
	UINT8* host_page;
	UINT32 fast_flags;
};
struct Pc98AddressSpace
{
	MEMFN0 map;
	unsigned int midBlocks[MEMP_FASTMMIO_MID_COUNT];
	unsigned int highBlocks[MEMP_FASTMMIO_HIGH_COUNT];
	struct
	{
		struct tlb_entry entry[Pc98TlbEntries];
	} pages[Pc98TlbCount];
	UINT32 readFlags[2];
	UINT32 writeFlags[2];
	UINT32 codeFlags[2];
	struct
	{
		UINT32 lpage;
		int ucrw;
		UINT8* host_page;
	} fetch;
};

typedef struct
{
	MEM8READ rd8;
	MEM8WRITE wr8;
	MEM16READ rd16;
	MEM16WRITE wr16;
	MEM32READ rd32;
	MEM32WRITE wr32;
} Pc98PageHandlers;

#ifdef __cplusplus
extern "C"
{
#endif
	extern const Pc98PageHandlers Pc98BiosPages[3];
	extern const Pc98PageHandlers Pc98UnmappedPage;
	void Pc98InitMapping(void);
#ifdef __cplusplus
}
#endif
