// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64PeripheralInterface.h"

uint32_t N64PeripheralInterface::Read(uint32_t address, uint32_t& delay)
{
	if(address >= 0x05000000) {
		if(_io.IoBusy) {
			FinishWrite();
			delay += _scheduler.Cancel(N64Event::PiBusWrite) * 2;
		} else {
			delay += 500;
			_io.Latch = _cartridge.Read(address, false);
		}
		return _io.Latch;
	}

	uint32_t index = (address >> 2) & 15;
	switch(index) {
		case 0: return _io.Dram;
		case 1: return _io.Cart;
		case 2: return _io.ReadLength;
		case 3: return _io.WriteLength;
		case 4: return uint32_t(_io.DmaBusy) | (_io.IoBusy << 1) | (_io.Error << 2) | (_io.Interrupt << 3);
		case 13:
		case 14: return _io.Latch;
		case 15: return 0;
	}
	const auto& timing = _io.Timing[(index - 5) / 4];
	switch((index - 5) % 4) {
		case 0: return timing.Latency;
		case 1: return timing.Pulse;
		case 2: return timing.Page;
		default: return timing.Release;
	}
}

void N64PeripheralInterface::Write(uint32_t address, uint32_t data, const std::function<void(uint32_t, uint32_t)>& invalidateCode)
{
	if(address >= 0x05000000) {
		if(!_io.IoBusy) {
			_io.Latch = data;
			if(!_cartridge.IsViewer(address)) {
				_io.IoBusy = true;
				_scheduler.Schedule(N64Event::PiBusWrite, 400);
			}
			_cartridge.Write(address, data, _bus.Ram, _io.Dram, false);
		}
		return;
	}

	uint32_t index = (address >> 2) & 15;
	if(index != 4 && (_io.DmaBusy || _io.IoBusy)) {
		_io.Error = true;
		return;
	}
	switch(index) {
		case 0: _io.Dram = data & 0xFFFFFE; return;
		case 1: _io.Cart = data & ~1u; return;
		case 2:
			_io.ReadLength = (data & 0xFFFFFE) + 2;
			_io.DmaBusy = true;
			_scheduler.Schedule(N64Event::PiDmaRead, GetDuration(_io.ReadLength));
			CopyToCartridge();
			return;
		case 3: {
			uint32_t length = (data & 0xFFFFFF) + 1;
			uint32_t rounded = (length + 1) & ~1u;
			_io.DmaBusy = true;
			_scheduler.Schedule(N64Event::PiDmaWrite, GetDuration(rounded));
			if(invalidateCode) {
				invalidateCode(_io.Dram, rounded);
			}
			CopyToRam(length);
			return;
		}
		case 4:
			if(data & 1) {
				_io.DmaBusy = false;
				_io.Error = false;
				_scheduler.Cancel(N64Event::PiDmaRead);
				_scheduler.Cancel(N64Event::PiDmaWrite);
			}
			if(data & 2) {
				_io.Interrupt = false;
				_bus.Interrupts.Lower(N64InterruptController::Source::PI);
			}
			return;
	}

	if(index <= 12) {
		auto& timing = _io.Timing[(index - 5) / 4];
		switch((index - 5) % 4) {
			case 0: timing.Latency = data & 0xFF; break;
			case 1: timing.Pulse = data & 0xFF; break;
			case 2: timing.Page = data & 15; break;
			case 3: timing.Release = data & 3; break;
		}
	}
}

uint32_t N64PeripheralInterface::GetDuration(uint32_t length) const
{
	uint32_t region = _io.Cart >> 24;
	const auto& domain = _io.Timing[region == 5 || (region >= 8 && region <= 15) ? 1 : 0];
	uint32_t shift = domain.Page + 2;
	uint32_t pageSize = 1u << shift;
	uint32_t first = _io.Cart;
	uint32_t last = first + length - 2;
	uint32_t pages = (last >> shift) - (first >> shift) + 1;
	uint32_t buffers = 0;
	uint32_t partial = 0;
	if(pages == 1) {
		buffers = length == 128 ? 1 : 0;
		partial = buffers ? 0 : length;
	} else {
		// A partial page uses one cycle per byte. Full buffers cost 28 cycles.
		uint32_t start = first & (pageSize - 1);
		uint32_t end = (last + 2) & (pageSize - 1);
		if(start) {
			partial += pageSize - start;
		} else {
			buffers++;
		}
		if(end) {
			partial += end;
		} else {
			buffers++;
		}
		if((first >> shift) + 1 < (last >> shift)) {
			buffers += (pages - 2) * pageSize / 128;
		}
	}
	uint32_t cycles = (domain.Latency + 15) * pages + (domain.Pulse + domain.Release + 2) * length / 2;
	return (cycles + buffers * 28 + partial) * 3;
}

void N64PeripheralInterface::CopyToCartridge()
{
	for(uint32_t i = 0; i < _io.ReadLength; i += 2) {
		uint16_t data = static_cast<uint16_t>(_bus.Ram.Read<2>(_io.Dram + i));
		_cartridge.Write(_io.Cart + i, data, _bus.Ram, _io.Dram, true);
	}
}

void N64PeripheralInterface::CopyToRam(uint32_t length)
{
	uint32_t capacity = 128;
	bool first = true;
	while(length) {
		uint32_t misalignment = _io.Dram & 7;
		uint32_t rowBytes = 0x800 - (_io.Dram & 0x7FF);
		uint32_t count = std::min(length, std::min(capacity - misalignment, rowBytes));
		// The PI fetches halfwords but a short first block may end on a single byte.
		uint32_t written = count > misalignment ? count - misalignment : 0;
		if(!first || count >= 127 - misalignment) {
			written = (written + 1) & ~1u;
		}
		for(uint32_t i = 0; i < count; i += 2) {
			uint32_t data = _cartridge.Read(_io.Cart, true);
			_io.Cart += 2;
			if(i < written) {
				_bus.Ram.Write<1>(_io.Dram++, data >> 8);
			}
			if(i + 1 < written) {
				_bus.Ram.Write<1>(_io.Dram++, data);
			}
		}
		length -= count;
		_io.Dram = (_io.Dram + 7) & ~7u;
		_io.WriteLength = count <= 8 ? 127 - misalignment : 127;
		first = false;
		capacity = rowBytes < 8 ? 128 - misalignment : 128;
	}
}

void N64PeripheralInterface::FinishDma()
{
	_io.DmaBusy = false;
	_io.Interrupt = true;
	_bus.Interrupts.Raise(N64InterruptController::Source::PI);
}
