// PC-98 calendar and 64 Hz timer, derived from NP2kai io/upd4990.c. See ../Licenses.
#include "compiler.h"
#include <timemng.h>
#include <cpucore.h>
#include <cpumem.h>
#include <pccore.h>
#include <io/iocore.h>
#include <calendar.h>

namespace
{
	class Pc98Rtc
	{
	private:
		_UPD4990& _serial;
		_UPD4990HRT& _timer;

		void Strobe()
		{
			const auto command = _serial.parallel == 7 ? _serial.serial & 15 : _serial.parallel;
			switch(command) {
				case 0:
				case 2: _serial.regsft = 0; break;
				case 1:
					_serial.regsft = 1;
					_serial.pos = UPD4990_REGLEN * 8 - 1;
					_serial.cdat = _serial.reg[UPD4990_REGLEN - 1] & 1;
					break;
				case 3:
					_serial.regsft = 0;
					memset(_serial.reg, 0, sizeof(_serial.reg));
					calendar_get(_serial.reg + UPD4990_REGLEN - 6);
					_serial.cdat = _serial.reg[UPD4990_REGLEN - 1] & 1;
					_serial.reg[UPD4990_REGLEN - 7] = 1;
					break;
			}
		}

		void Schedule(NEVENTPOSITION position)
		{
			nevent_set(NEVENT_HRTIMER, pc98->system->timing.baseclock * pc98->system->timing.multiple / 64, upd4990_hrtimer_proc, position);
		}

	public:
		Pc98Rtc() : _serial(pc98->io->uPD4990), _timer(pc98->io->uPD4990HRT) {}

		void Reset()
		{
			_serial = {};
			_timer = {};
			_timer.hrtimerclock32 = pc98->system->timing.baseclock / 32;
			_timer.hrtimerdiv = 32;
			_timer.hrtimerclock = _timer.hrtimerclock32;
		}

		void WriteSerial(REG8 value)
		{
			const auto changed = value ^ _serial.last;
			_serial.last = static_cast<UINT8>(value);
			if(value & 8) {
				if(changed & 8) {
					Strobe();
				}
			} else if(value & 16) {
				if(changed & 16) {
					if(_serial.parallel == 7) {
						_serial.serial >>= 1;
					}
					if(_serial.regsft && _serial.pos) {
						_serial.pos--;
					}
					_serial.cdat = (_serial.reg[_serial.pos / 8] >> (7 - (_serial.pos & 7))) & 1;
				}
			} else {
				_serial.parallel = value & 7;
				if(_serial.parallel == 7) {
					_serial.serial = (_serial.serial & 15) | ((value >> 1) & 16);
				}
				auto& data = _serial.reg[_serial.pos / 8];
				const auto mask = 0x80 >> (_serial.pos & 7);
				data = static_cast<UINT8>((value & 32) ? data | mask : data & ~mask);
			}
		}

		void SetRate(REG8 value)
		{
			static constexpr UINT rates[] = { 64, 32, 0, 16 };
			const auto rate = rates[value & 3];
			if(rate == _timer.hrtimerdiv) {
				return;
			}
			_timer.hrtimerdiv = rate;
			_timer.hrtimerclock = rate ? pc98->system->timing.baseclock / rate : 0;
			_timer.clockcounter = 0;
			if(!rate) {
				nevent_reset(NEVENT_HRTIMER);
			} else {
				Arm();
			}
		}

		REG8 ReadRate()
		{
			pic_resetirq(15);
			switch(_timer.hrtimerdiv) {
				case 64: return 0x80;
				case 0: return 0x82;
				case 16: return 0x83;
				default: return 0x81;
			}
		}

		void Arm()
		{
			// Binding ports after loading a state must preserve a restored deadline.
			if(_timer.hrtimerdiv && !nevent_iswork(NEVENT_HRTIMER)) {
				Schedule(NEVENT_ABSOLUTE);
			}
		}

		void Tick()
		{
			if(!_timer.hrtimerdiv) {
				return;
			}
			if(++_timer.clockcounter >= 64 / _timer.hrtimerdiv) {
				_timer.clockcounter = 0;
				pic_setirq(15);
			}
			if(_timer.hrtimerclock32 && ++_timer.clockcounter32 >= 2) {
				_timer.clockcounter32 = 0;
				// The BIOS counter occupies three bytes. Preserve the adjacent byte at 04F4.
				UINT32 time = LOADINTELDWORD(pc98->ram + 0x04F1);
				UINT32 ticks = (time & 0xFFFFFF) + 1;
				if((ticks & 0x3FFFFF) >= 24 * 60 * 60 * 32) {
					ticks = (ticks & ~0x3FFFFFU) + 0x400000;
				}
				time = (time & 0xFF000000) | (ticks & 0xFFFFFF);
				STOREINTELDWORD(pc98->ram + 0x04F1, time);
			}
			Schedule(NEVENT_RELATIVE);
		}
	};

	void IOOUTCALL WriteSerial(UINT, REG8 data)
	{
		Pc98Rtc().WriteSerial(data);
	}
	void IOOUTCALL WriteLatch(UINT, REG8 data)
	{
		pc98->io->uPD4990HRT.latch = static_cast<UINT8>(data);
	}
	REG8 IOINPCALL ReadLatch(UINT)
	{
		return pc98->io->uPD4990HRT.latch;
	}
	void IOOUTCALL WriteRate(UINT, REG8 data)
	{
		Pc98Rtc().SetRate(data);
	}
	REG8 IOINPCALL ReadRate(UINT)
	{
		return Pc98Rtc().ReadRate();
	}
}

void upd4990_hrtimer_proc(NEVENTITEM)
{
	Pc98Rtc().Tick();
}

void uPD4990_reset(const NP2CFG*)
{
	Pc98Rtc().Reset();
}

void uPD4990_bind()
{
	static const IOOUT ports[] = { WriteSerial };
	iocore_attachsysoutex(0x0020, 0x0CF1, ports, 1);
	iocore_attachout(0x0022, WriteLatch);
	iocore_attachinp(0x0022, ReadLatch);
	iocore_attachout(0x0128, WriteRate);
	iocore_attachinp(0x0128, ReadRate);
	Pc98Rtc().Arm();
}

void Pc98RestoreRtc()
{
	if(!pc98->io->uPD4990HRT.hrtimerdiv) {
		nevent_reset(NEVENT_HRTIMER);
	} else {
		Pc98Rtc().Arm();
	}
}
