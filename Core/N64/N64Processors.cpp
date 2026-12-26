// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "N64Processors.h"
#include "Processors/N64Cpu.h"
#include "Processors/N64Rsp.h"

using MesenN64::N64Cpu;
using MesenN64::N64Rsp;

N64Processors::N64Processors(N64System& machine) : _cpu(std::make_unique<N64Cpu>(machine)), _rsp(std::make_unique<N64Rsp>(machine))
{
}
N64Processors::~N64Processors() = default;

void N64Processors::Reset(bool softReset)
{
	_cpu->Reset(softReset);
	_rsp->Reset();
}

int64_t N64Processors::ExecuteCpu()
{
	_cpu->Execute();
	int64_t clocks = _cpu->clock;
	_cpu->clock = 0;
	return clocks;
}

void N64Processors::AdvanceTimer(uint32_t clocks)
{
	auto& control = _cpu->scc;
	if(control.count < control.compare && control.count + clocks >= control.compare) {
		control.cause.interruptPending.bit(N64Cpu::Interrupt::Timer) = 1;
	}
	control.count += clocks;
}

void N64Processors::SetRcpInterrupt(bool asserted)
{
	_cpu->scc.cause.interruptPending.bit(N64Cpu::Interrupt::RCP) = asserted;
}

void N64Processors::RequestNmi()
{
	_cpu->scc.nmiPending = 1;
}

void N64Processors::InvalidateCode(uint32_t address, uint32_t length)
{
	if(_cpu->UseJit && length) {
		_cpu->recompiler.InvalidateRange(address, length);
	}
}

void N64Processors::AdvanceRsp(int64_t clocks)
{
	_rsp->clock -= clocks;
	_rsp->Run();
}

void N64Processors::CompleteRspDma()
{
	_rsp->CompleteDma();
}

uint64_t N64Processors::GetProgramCounter() const
{
	return _cpu->ipu.pc;
}

void N64Processors::RestoreRoundingMode()
{
	auto& env = _cpu->fenv;
	env.setRound(env.getRound());
}

uint64_t N64Processors::ReadDmem(uint32_t address) const
{
	return _rsp->dmem.Read<8>(address);
}
