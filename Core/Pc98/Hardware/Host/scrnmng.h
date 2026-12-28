#pragma once
#include <Pc98Hardware.h>
#include <embed/vramhdl.h>
#include <vram/scrndraw.h>

enum { RGB24_B = 2, RGB24_G = 1, RGB24_R = 0 };
typedef Pc98Surface SCRNSURF;

#ifdef __cplusplus
extern "C" {
#endif

void scrnmng_initialize(Pc98Devices* state);
void scrnmng_setwidth(int posx, int width);
void scrnmng_setheight(int posy, int height);
const SCRNSURF* scrnmng_surflock(void);
void scrnmng_surfunlock(const SCRNSURF* surf);
RGB16 scrnmng_makepal16(RGB32 pal32);

#define scrnmng_setextend(e)
#define scrnmng_isfullscreen() (0)
#define scrnmng_haveextend() (0)
#define scrnmng_getbpp() (16)
#define scrnmng_allflash()
#define scrnmng_palchanged()

#ifdef __cplusplus
}
#endif
