#pragma once

// Hardware feature switches are private to the PC-98 device sources.
#define NP2_SIZE_VGA 1
#define RESOURCE_US 1
#define BIOS_IO_EMULATION 1
#define OSLANG_UTF8 1
#define SUPPORT_UTF8 1
#define SUPPORT_16BPP 1
#define SUPPORT_NORMALDISP 1
#define SUPPORT_FAST_MEMORYCHECK 1
#define SUPPORT_CRT15KHZ 1
#define SUPPORT_CRT31KHZ 1
#define SUPPORT_KAI_IMAGES 1
#define SUPPORT_LARGE_HDD 1
#define SUPPORT_PC9861K 1
#define SUPPORT_RS232C_FIFO 1
#define SUPPORT_EMU_SOUNDBIOS 1
#define SUPPORT_SCSI 1
#define SUPPORT_SMPU98 1
#define SUPPORT_V30EXT 1
#define SUPPORT_V30ORIGINAL 1
#define SUPPORT_VPCVHD 1
#define SUPPORT_BMS 1
#define SUPPORT_HRTIMER 1
#define SUPPORT_JOYSTICK 1
#define CPUCORE_IA32 1
#define IA32_PAGING_EACHSIZE 1
#define IA32_REBOOT_ON_PANIC 1
#define SUPPORT_PC9801_119 1
#define SUPPORT_PC9821 1
#define SUPPORT_IDEIO 1
#define SUPPORT_LARGE_MEMORY 1
#define SUPPORT_PEGC 1
#define SUPPORT_GAMEPORT 1
#define SUPPORT_IDEIO_48BIT 1
#define SUPPORT_FPU_SOFTFLOAT3 1
#define SUPPORT_PCI 1
#define USE_FPU 1
#define USE_MMX 1
#define USE_3DNOW 1
#define USE_SSE 1
#define USE_SSE2 1
#define USE_SSE3 1
#define USE_SSSE3 1
#define USE_SSE4_1 1
#define USE_SSE4_2 1
#define USE_SSE4A 1
#define USE_TSC 1
#define USE_FASTPAGING 1
#define USE_VME 1
#define VAEG_FIX 1
#define SUPPORT_STATSAVE 10

#ifdef _WIN32
	#define OSLINEBREAK_CRLF
#else
	#define OSLINEBREAK_LF
#endif

#include "compiler_base.h"
#include <common/milstr.h>
#include <trace.h>

#ifdef _MSC_VER
	#include <io.h>
	#pragma comment(lib, "winmm.lib")
#endif

#define msgbox(title, msg) ((void)0)
#define __ASSERT(s) ((void)0)
#define GETTICK() Pc98Ticks()
#include "Pc98Host.h"
#include "Pc98Hardware.h"
