// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64SerialInterface.h"

namespace
{
	constexpr uint32_t DmaBusy = 1;
	constexpr uint32_t IoBusy = 2;
	constexpr uint32_t Interrupt = 0x1000;
	constexpr uint32_t TransferState = 0xFF0;
}

uint32_t N64SerialInterface::Read(uint32_t address)
{
	if(address >= 0x1FC00000) {
		if(_io.Status & IoBusy) {
			_io.Status &= ~IoBusy;
			_scheduler.Cancel(N64Event::SiBusWrite);
			return _io.Latch;
		}
		return _pif.Read(address);
	}
	switch(address & 0x1C) {
		case 0: return _io.Dram;
		case 4: return _io.ReadAddress;
		case 16: return _io.WriteAddress;
		case 24: return _io.Status;
		default: return 0;
	}
}

void N64SerialInterface::Write(uint32_t address, uint32_t data)
{
	if(address >= 0x1FC00000) {
		if(!(_io.Status & IoBusy)) {
			_io.Status = (_io.Status & ~TransferState) | DmaBusy | IoBusy | 0x9B0;
			_io.Latch = data;
			_scheduler.Schedule(N64Event::SiBusWrite, 2150 * 3);
			_pif.Write(address, data);
		}
		return;
	}

	switch(address & 0x1C) {
		case 0: _io.Dram = data & 0xFFFFF8; break;
		case 4:
			_io.ReadAddress = data & ~1u;
			_io.Status = (_io.Status & ~TransferState) | DmaBusy | 0x140;
			_scheduler.Schedule(N64Event::SiDmaRead, _pif.GetReadDelay());
			break;
		case 16:
			_io.WriteAddress = data & ~1u;
			_io.Status = (_io.Status & ~TransferState) | DmaBusy | 0x410;
			_scheduler.Schedule(N64Event::SiDmaWrite, 4065 * 3);
			break;
		case 24:
			_io.Status &= ~Interrupt;
			_bus.Interrupts.Lower(N64InterruptController::Source::SI);
			break;
	}
}

void N64SerialInterface::Complete(N64Event event)
{
	switch(event) {
		case N64Event::SiDmaRead: _pif.ReadDma(_io.ReadAddress, _bus.Ram, _io.Dram); break;
		case N64Event::SiDmaWrite: _pif.WriteDma(_io.WriteAddress, _bus.Ram, _io.Dram); break;
		case N64Event::SiBusWrite: _io.Status &= ~IoBusy; break;
		default: return;
	}
	_io.Status = (_io.Status & ~(DmaBusy | TransferState)) | Interrupt;
	_bus.Interrupts.Raise(N64InterruptController::Source::SI);
}
