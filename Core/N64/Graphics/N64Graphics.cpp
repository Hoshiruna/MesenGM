// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64Graphics.h"
#include "N64/N64System.h"
#include "N64/N64Video.h"

using Source = N64InterruptController::Source;

void N64Graphics::Reset(bool pal)
{
	ResetGpu();
	_command = {};
	_span = {};
	_words = 0;
	_vi = {};
	_clock = DpClock = 0;
	_pal = pal;
	_line = 0;
	_field = FrameReady = false;
}

void N64Graphics::AdvanceRdp()
{
	while(DpClock < 0) {
		DpClock += N64System::MasterClockRate;
		_command.clock = static_cast<uint32_t>(_command.clock + N64System::MasterClockRate / 3) & 0xFFFFFF;
	}
}

uint32_t N64Graphics::ReadDp(uint32_t address, int64_t clock) const
{
	const auto& c = _command;
	switch((address >> 2) & 7) {
		case 0: return c.start;
		case 1: return c.end;
		case 2: return c.current;
		case 3: return uint32_t(c.source) | ((c.freeze || c.crashed) << 1) | (c.flush << 2) | (c.startGclk << 3) |
			(c.pipeBusy << 5) | (c.bufferBusy << 6) | 0x80 | (c.startValid << 10);
		case 4: return static_cast<uint32_t>(c.clock - (DpClock - clock) / 3) & 0xFFFFFF;
		case 5: return c.bufferBusy;
		case 6: return c.pipeBusy;
		default: return 0;
	}
}

void N64Graphics::WriteDp(uint32_t address, uint32_t data, int64_t clock)
{
	auto& c = _command;
	switch((address >> 2) & 7) {
		case 0:
			if(!c.startValid) {
				c.start = data & 0xFFFFF8;
			}
			c.startValid = true;
			break;
		case 1:
			c.end = data & 0xFFFFF8;
			if(c.startValid) {
				c.current = c.start;
				c.startValid = false;
			}
			Flush();
			break;
		case 3:
			if(data & 1) {
				c.source = false;
			}
			if(data & 2) {
				c.source = true;
			}
			if(data & 4) {
				c.freeze = false;
				Flush();
			}
			if(data & 8) {
				c.freeze = true;
			}
			if(data & 16) {
				c.flush = false;
			}
			if(data & 32) {
				c.flush = true;
			}
			if((data & 128) && !c.crashed) {
				c.pipeBusy = false;
			}
			if((data & 256) && !c.crashed) {
				c.bufferBusy = false;
			}
			if(data & 512) {
				c.clock = static_cast<uint32_t>((DpClock - clock) / 3) & 0xFFFFFF;
			}
			break;
	}
}

uint32_t N64Graphics::ReadSpan(uint32_t address) const
{
	uint32_t index = (address & 0xFFFFF) >> 2;
	return index < _span.size() ? _span[index] : 0;
}

void N64Graphics::WriteSpan(uint32_t address, uint32_t data)
{
	constexpr uint32_t masks[] = { 3, 1, 127, 0xFFFFFFFF };
	uint32_t index = (address & 0xFFFFF) >> 2;
	if(index < _span.size()) {
		_span[index] = data & masks[index];
	}
}

void N64Graphics::Flush()
{
	auto& c = _command;
	if(c.freeze || c.crashed) {
		return;
	}
	c.bufferBusy = c.pipeBusy = c.startGclk = true;
	// Keep only an unfinished packet across DPC_END writes. The largest
	// textured, shaded triangle with Z occupies 22 pairs of 32-bit words.
	constexpr uint32_t trianglePairs[] = { 4, 6, 12, 14, 12, 14, 20, 22 };
	while(c.current < c.end && !c.crashed) {
		uint64_t pair = c.source ? _processors.ReadDmem(c.current) : _bus.Ram.Read<8>(c.current);
		c.current += 8;
		_packet[_words++] = static_cast<uint32_t>(pair >> 32);
		_packet[_words++] = static_cast<uint32_t>(pair);
		uint32_t op = (_packet[0] >> 24) & 63;
		uint32_t pairs = op >= 8 && op < 16 ? trianglePairs[op - 8] : (op == 0x24 || op == 0x25 ? 2 : 1);
		if(_words != pairs * 2) {
			continue;
		}
		Submit(op);
		_words = 0;
		if(op == 0x29 && !c.crashed) {
			c.bufferBusy = c.pipeBusy = c.startGclk = false;
			_bus.Interrupts.Raise(Source::DP);
			_processors.SetRcpInterrupt(_bus.Interrupts.IsAsserted());
		}
	}
	if(_words) {
		c.start = c.current;
	}
}

uint32_t N64Graphics::ReadVi(uint32_t address) const
{
	uint32_t index = (address >> 2) & 15;
	if(index == 4) {
		return (_line << 1) | (_field && (_vi[0] & 64));
	}
	return index < _vi.size() ? _vi[index] : 0;
}

void N64Graphics::WriteVi(uint32_t address, uint32_t data)
{
	constexpr uint32_t masks[] = { 0xFFFF, 0xFFFFFF, 0xFFF, 0x3FF, 0, 0x3FFFFFFF, 0x3FF, 0x1F0FFF, 0xFFF0FFF, 0x3FF03FF, 0x3FF03FF, 0x3FF03FF, 0xFFF0FFF, 0xFFF0FFF };
	uint32_t index = (address >> 2) & 15;
	if(index >= _vi.size()) {
		return;
	}
	_vi[index] = data & masks[index];
	SetRegister(index, data);
	if(index == 4) {
		_bus.Interrupts.Lower(Source::VI);
	}
}

void N64Graphics::AdvanceVi(int64_t clocks)
{
	_clock -= clocks;
	const uint32_t lines = _pal ? 312 : 262;
	const uint32_t duration = N64System::MasterClockRate / (_pal ? 50 : 60) / lines;
	while(_clock < 0) {
		if(++_line >= lines + _field) {
			_line = 0;
			_field = !_field && (_vi[0] & 64);
			if(_gpu) {
				Scanout();
			}
			FrameReady = true;
		}
		if((_line << 1) == _vi[3]) {
			_bus.Interrupts.Raise(Source::VI);
		}
		_clock += duration;
	}
}

void N64Graphics::Present(N64Video& video)
{
	if(_gpu) {
		return Readback(video);
	}
	_pixels.assign(N64Video::Width * video.Height, 0);
	const uint32_t depth = _vi[0] & 3;
	const bool interlaced = (_vi[0] & 64) && depth >= 2;
	const int32_t x0 = _pal ? 128 : 108, y0 = _pal ? 44 : 34;
	const int32_t left = _vi[9] >> 16, top = _vi[10] >> 16;
	const int32_t right = _vi[9] & 1023, bottom = _vi[10] & 1023;
	// The VI suppresses pixels near the horizontal blanking interval.
	const int32_t start = std::max(x0, left) + 8;
	const int32_t stop = right < x0 + 640 ? right - 7 : x0 + 640;
	const int32_t limit = y0 + static_cast<int32_t>(video.Height);
	for(int32_t y = std::max(y0, top); depth >= 2 && y < (bottom < top ? limit : std::min(limit, bottom)); y++) {
		if(interlaced && (y & 1) == _field) {
			continue;
		}
		uint32_t sy = ((_vi[13] >> 16) + (_vi[13] & 4095) * (y - top)) >> 11;
		for(int32_t x = start; x < stop; x++) {
			uint32_t sx = ((_vi[12] >> 16) + (_vi[12] & 4095) * (x - left)) >> 10;
			uint32_t offset = sy * _vi[2] + sx;
			_pixels[(y - y0) * 640 + x - x0] = static_cast<uint32_t>(depth == 2 ? (1u << 24) | (_bus.Ram.Read<2>(_vi[1] + offset * 2) >> 1) : _bus.Ram.Read<4>(_vi[1] + offset * 4) >> 8);
		}
	}
	video.Update(_pixels.data(), interlaced, !_field);
}
