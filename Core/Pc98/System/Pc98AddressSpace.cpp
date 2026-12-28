// Physical memory and video banking derived from NP2kai i386c/cpumem.c.
// See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <Pc98AddressSpace.h>
#include <vram/vram.h>
#include <mem/memvram.h>
#include <mem/memegc.h>
#include <mem/memvga.h>

namespace
{
	void MapPage(UINT32 address, const Pc98PageHandlers& handlers)
	{
		const auto page = address >> 15;
		auto& map = pc98->memory->map;
		map.rd8[page] = handlers.rd8;
		map.rd16[page] = handlers.rd16;
		map.rd32[page] = handlers.rd32;
		map.wr8[page] = handlers.wr8;
		map.wr16[page] = handlers.wr16;
		map.wr32[page] = handlers.wr32;
	}

	const Pc98PageHandlers& PlaneHandlers(UINT mode)
	{
		static const Pc98PageHandlers ordinary[] = {
			{ memvram0_rd8, memvram0_wr8, memvram0_rd16, memvram0_wr16, memvram0_rd32, memvram0_wr32 },
			{ memvram1_rd8, memvram1_wr8, memvram1_rd16, memvram1_wr16, memvram1_rd32, memvram1_wr32 }
		};
		static const Pc98PageHandlers tile[] = {
			{ memtcr0_rd8, memtdw0_wr8, memtcr0_rd16, memtdw0_wr16, memtcr0_rd32, memtdw0_wr32 },
			{ memtcr1_rd8, memtdw1_wr8, memtcr1_rd16, memtdw1_wr16, memtcr1_rd32, memtdw1_wr32 }
		};
		static const Pc98PageHandlers masked[] = {
			{ memvram0_rd8, memrmw0_wr8, memvram0_rd16, memrmw0_wr16, memvram0_rd32, memrmw0_wr32 },
			{ memvram1_rd8, memrmw1_wr8, memvram1_rd16, memrmw1_wr16, memvram1_rd32, memrmw1_wr32 }
		};
		static const Pc98PageHandlers egc = { memegc_rd8, memegc_wr8, memegc_rd16, memegc_wr16, memegc_rd32, memegc_wr32 };
		const UINT bank = mode & 1;
		if(!(mode & 8)) {
			return ordinary[bank];
		}
		if(mode & 2) {
			return egc;
		}
		return mode & 4 ? masked[bank] : tile[bank];
	}
}

void MEMCALL memm_arch(UINT type)
{
	const bool epson = (type & 1) != 0;
	MapPage(0xe8000, Pc98BiosPages[epson ? 2 : 0]);
	MapPage(0xf0000, Pc98BiosPages[epson ? 2 : 0]);
	MapPage(0xf8000, Pc98BiosPages[epson ? 2 : 1]);
}

void MEMCALL memm_vram(UINT mode)
{
	if(mode & 0x20) {
		// PEGC exposes two bank windows and a register page.
		static const Pc98PageHandlers bank0 = { memvga0_rd8, memvga0_wr8, memvga0_rd16, memvga0_wr16, memvga0_rd32, memvga0_wr32 };
		static const Pc98PageHandlers bank1 = { memvga1_rd8, memvga1_wr8, memvga1_rd16, memvga1_wr16, memvga1_rd32, memvga1_wr32 };
		static const Pc98PageHandlers registers = { memvgaio_rd8, memvgaio_wr8, memvgaio_rd16, memvgaio_wr16, memvgaio_rd32, memvgaio_wr32 };
		MapPage(0xa8000, bank0);
		MapPage(0xb0000, bank1);
		MapPage(0xb8000, Pc98UnmappedPage);
		MapPage(0xe0000, registers);
		return;
	}
	const auto& plane = PlaneHandlers(mode);
	MapPage(0xa8000, plane);
	MapPage(0xb0000, plane);
	MapPage(0xb8000, plane);
	MapPage(0xe0000, (mode & (1u << VOPBIT_ANALOG)) ? plane : Pc98UnmappedPage);
}
