// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64AudioInterface.h"
#include "N64/N64System.h"

void N64AudioInterface::Reset(bool pal)
{
	_fifo = {};
	_count = 0;
	_enabled = false;
	_carry = false;
	_clock = 0;
	_videoClock = pal ? 49'656'530 : 48'681'812;
	_frequency = 44100;
	_period = N64System::MasterClockRate / _frequency;
	_precision = 16;
	if(_sink) {
		_sink->SetSampleRate(_frequency);
	}
}

uint32_t N64AudioInterface::Read(uint32_t address) const
{
	if((address & 0x1C) != 12) {
		return _fifo[0].Length;
	}
	return 0x01100000u | (_enabled ? 0x02000000u : 0) | (_count ? 0x40000000u : 0) | (_count > 1 ? 0x80000001u : 0);
}

void N64AudioInterface::Write(uint32_t address, uint32_t value)
{
	switch(address & 0x1C) {
		case 0:
			if(_count < 2) {
				_fifo[_count].Address = value & 0xFFFFF8;
			}
			break;
		case 4:
			if(_count < 2) {
				if(!_count) {
					_bus.Interrupts.Raise(N64InterruptController::Source::AI);
				}
				_fifo[_count++].Length = value & 0x3FFF8;
			}
			break;
		case 8: _enabled = (value & 1) != 0; break;
		case 12: _bus.Interrupts.Lower(N64InterruptController::Source::AI); break;
		case 16: {
			uint32_t rate = _videoClock / ((value & 0x3FFF) + 1);
			if(rate && rate != _frequency) {
				_frequency = rate;
				_period = N64System::MasterClockRate / rate;
				if(_sink) {
					_sink->SetSampleRate(rate);
				}
			}
			break;
		}
		case 20: _precision = (value & 15) + 1; break;
	}
}

void N64AudioInterface::OutputSample()
{
	uint32_t sample = 0;
	if(_count) {
		auto& current = _fifo[0];
		if(_enabled && current.Length) {
			// A carry out of the low 13 address bits applies to the next sample,
			// even when that sample comes from the next FIFO entry.
			if(_carry) {
				current.Address = (current.Address + 0x2000) & 0xFFFFFF;
			}
			sample = static_cast<uint32_t>(_bus.Ram.Read<4>(current.Address));
			uint32_t offset = (current.Address + 4) & 0x1FFF;
			_carry = offset == 0;
			current.Address = (current.Address & ~0x1FFFu) | offset;
			current.Length -= 4;
		}
		if(!current.Length && --_count) {
			current = _fifo[1];
			_bus.Interrupts.Raise(N64InterruptController::Source::AI);
		}
	}
	if(_sink) {
		_sink->PushSample(static_cast<int16_t>(sample >> 16), static_cast<int16_t>(sample));
	}
}
