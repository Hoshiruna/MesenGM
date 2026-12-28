// GDC timing and layer composition derived from NP2kai pccore.c. See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <vram/vram.h>
#include <vram/dispsync.h>
#include <vram/makegrex.h>
#include <vram/makegrph.h>
#include <vram/maketext.h>
#include <vram/maketgrp.h>
#include <vram/palettes.h>
#include <vram/scrndraw.h>

namespace
{
	class Pc98Video final
	{
		_GDC& _gdc;
		_GDCS& _screen;
		TRAM_T& _text;
		PCSTAT& _status;

		void UpdateCursor()
		{
			const UINT period = (LOADINTELWORD(_gdc.m.para + GDC_CSRFORM + 1) >> 5) & 0x3e;
			if(++_text.timing >= (period ? period : 64)) {
				_text.timing = 0;
				_text.count++;
				_text.renewal |= ((_text.count ^ 2) & 2) | 1;
			}
		}

		void UpdateMode()
		{
			if((_screen.textdisp | _screen.grphdisp) & GDCSCRN_EXT) {
				if(dispsync_renewalvertical()) {
					_screen.textdisp |= GDCSCRN_ALLDRAW2;
					_screen.grphdisp |= GDCSCRN_ALLDRAW2;
				}
			}
			if(_screen.textdisp & GDCSCRN_EXT) {
				_screen.textdisp &= ~GDCSCRN_EXT;
				dispsync_renewalhorizontal();
				_text.renewal |= 1;
				if(dispsync_renewalmode()) {
					_status.screenupdate |= 2;
				}
			}
			if(_screen.palchange) {
				_screen.palchange = 0;
				pal_change(0);
				_status.screenupdate |= 1;
			}
			if(_screen.grphdisp & GDCSCRN_EXT) {
				_screen.grphdisp &= ~GDCSCRN_EXT;
				if(((_gdc.clock & 0x80) && _gdc.clock != 0x83) || _gdc.clock == 3) {
					_gdc.clock ^= 0x80;
					_screen.grphdisp |= GDCSCRN_ALLDRAW2;
				}
			}
		}

		void DrawGraphics()
		{
			const int page = _screen.disp ? 1 : 0;
			UINT dirty = GDCSCRN_MAKE << page;
			if((_gdc.mode1 & 2) && (_screen.textdisp & GDCSCRN_ENABLE)) {
				if(!(_screen.grphdisp & dirty) && !(_screen.textdisp & GDCSCRN_MAKE)) {
					return;
				}
				auto draw = _gdc.mode1 & 4 ? maketextgrph40 : maketextgrph;
				draw(page, _screen.textdisp & GDCSCRN_ALLDRAW, _screen.grphdisp & (GDCSCRN_ALLDRAW << page));
			} else {
				const bool extended = !(_gdc.mode1 & 2) && (_gdc.analog & 2);
				if(extended && (_gdc.analog & 4)) {
					dirty = GDCSCRN_MAKE | (GDCSCRN_MAKE << 1);
				}
				if(!(_screen.grphdisp & dirty)) {
					return;
				}
				auto draw = extended ? makegrphex : makegrph;
				draw(page, _screen.grphdisp & dirty & GDCSCRN_ALLDRAW2);
			}
			_screen.grphdisp &= ~dirty;
			_status.screenupdate |= 1;
		}

		void DrawText()
		{
			if(_text.renewal) {
				_screen.textdisp |= maketext_curblink();
			}
			if((pc98->io->cgwindow.writable & 0x80) && _text.gaiji) {
				_screen.textdisp |= GDCSCRN_ALLDRAW;
			}
			pc98->io->cgwindow.writable &= ~0x80;
			if(_screen.textdisp & GDCSCRN_MAKE) {
				auto draw = _gdc.mode1 & 4 ? maketext40 : maketext;
				draw(_screen.textdisp & GDCSCRN_ALLDRAW);
				_screen.textdisp &= ~GDCSCRN_MAKE;
				_status.screenupdate |= 1;
			}
		}

	public:
		explicit Pc98Video(Pc98Devices& devices) : _gdc(devices.io->gdc), _screen(devices.io->gdcs), _text(devices.text->tramflag), _status(devices.system->status) {}
		void Draw()
		{
			UpdateCursor();
			if(_screen.textdisp & GDCSCRN_EXT) {
				gdc_updateclock();
			}
			if(!_status.drawframe) {
				return;
			}
			UpdateMode();
			if(_screen.grphdisp & GDCSCRN_ENABLE) {
				DrawGraphics();
			}
			if(_screen.textdisp & GDCSCRN_ENABLE) {
				DrawText();
			}
			if(_status.screenupdate) {
				_status.screenupdate = scrndraw_draw(_status.screenupdate & 2);
				pc98->system->drawcount++;
			}
		}
	};
}

void screendisp(NEVENTITEM)
{
	gdc_work(GDCWORK_SLAVE);
	pc98->io->gdc.vsync = 0;
	pc98->system->status.screendispflag = 0;
	if(!pc98->system->config.DISPSYNC) {
		Pc98Video(*pc98).Draw();
	}
	auto& master = pc98->io->pic.pi[0];
	if(master.irr & PIC_CRTV) {
		master.irr &= ~PIC_CRTV;
		pc98->io->gdc.vsyncint = 1;
	}
}

void screenvsync(NEVENTITEM)
{
	const auto& config = pc98->system->config;
	MEMWAIT_TRAM = config.wait[1];
	MEMWAIT_VRAM = config.wait[3];
	MEMWAIT_GRCG = config.wait[5];
	gdc_work(GDCWORK_MASTER);
	auto& gdc = pc98->io->gdc;
	gdc.vsync = 0x20;
	if(gdc.vsyncint) {
		gdc.vsyncint = 0;
		pic_setirq(2);
	}
	// Latch the deadline before drawing. A mode change can modify vsyncclock.
	nevent_set(NEVENT_FLAMES, gdc.vsyncclock, screendisp, NEVENT_RELATIVE);
	if(config.DISPSYNC) {
		Pc98Video(*pc98).Draw();
	}
}

void Pc98CopyVideo(Pc98Frame* frame)
{
	frame->width = pc98->surface.width;
	frame->height = pc98->surface.height;
	for(UINT y = 0; y < frame->height; y++) {
		memcpy(frame->pixels + y * frame->width, pc98->pixels + y * Pc98Pitch, frame->width * sizeof(UINT16));
	}
}
