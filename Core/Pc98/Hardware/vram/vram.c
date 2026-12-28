#include	<compiler.h>
#include	<cpucore.h>
#include	<vram/vram.h>


#if defined(SUPPORT_PC9821)
#endif


void vram_initialize(void) {

	ZeroMemory(&pc98->video->vramop, sizeof(pc98->video->vramop));
	MEMM_VRAM(0);
}

