#include "compiler.h"
#include "Pc98Hardware.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <font/font.h>
#include <vram/palettes.h>
#include <scrnmng.h>
#include <joymng.h>
#include <mousemng.h>

// Hardware callbacks have no instance parameter. Bind them for the lifetime of the active machine.
Pc98Devices* pc98;

void scrnmng_initialize(Pc98Devices* state)
{
	pc98 = state;
	if(!pc98) {
		return;
	}
	pc98->buttons = 0xA0;
	pc98->joystick = 0xff;
	pc98->surface.ptr = (UINT8*)pc98->pixels;
	pc98->surface.bpp = 16;
	pc98->surface.xalign = 2;
	pc98->surface.yalign = Pc98Pitch * 2;
	scrnmng_setwidth(0, 640);
	scrnmng_setheight(0, 400);
}

void scrnmng_setwidth(int x, int width)
{
	(void)x;
	pc98->surface.width = MAX(1, MIN(width, Pc98Pitch));
}

void scrnmng_setheight(int y, int height)
{
	(void)y;
	pc98->surface.height = MAX(1, MIN(height, Pc98Rows));
}

const SCRNSURF* scrnmng_surflock(void)
{
	return &pc98->surface;
}
void scrnmng_surfunlock(const SCRNSURF* surf)
{
	(void)surf;
}

RGB16 scrnmng_makepal16(RGB32 color)
{
	return (RGB16)(((color.p.r & 0xf8) << 8) | ((color.p.g & 0xfc) << 3) | (color.p.b >> 3));
}

REG8 joymng_getstat(void)
{
	return pc98->joystick;
}
REG8 joymng_available(void)
{
	return 1;
}

BYTE mousemng_getstat(SINT16* x, SINT16* y, int clear)
{
	*x = pc98->mouseX;
	*y = pc98->mouseY;
	if(clear) {
		pc98->mouseX = pc98->mouseY = 0;
	}
	return pc98->buttons;
}

uint8_t* Pc98Font(void)
{
	return fontrom;
}

uint8_t* Pc98Palette(uint32_t* length)
{
	*length = sizeof(pc98->palette->rgb32);
	return (uint8_t*)pc98->palette->rgb32;
}
