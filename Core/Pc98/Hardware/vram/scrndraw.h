#ifndef NP2_SCRNDRAW_H
#define NP2_SCRNDRAW_H

#ifndef SCRNCALL
#define	SCRNCALL
#endif

enum {
	SURFACE_WIDTH		= 1024,
	SURFACE_HEIGHT		= 800,
	SURFACE_SIZE		= (SURFACE_WIDTH * SURFACE_HEIGHT),

	START_PALORG		= 0x0a,
	START_PAL			= 0x10
};

#ifdef __cplusplus
extern "C" {
#endif

struct Pc98Display {
	UINT8 redrawpending;
	UINT8 renewal_line[SURFACE_HEIGHT];
	UINT8 text[SURFACE_SIZE];
	UINT8 graphics[2][SURFACE_SIZE];
};

void scrndraw_initialize(void);
void scrndraw_changepalette(void);
UINT8 scrndraw_draw(UINT8 update);
void scrndraw_redraw(void);
void scrndraw_updateallline(void);

#ifdef __cplusplus
}
#endif

#endif	/* NP2_SCRNDRAW_H */

