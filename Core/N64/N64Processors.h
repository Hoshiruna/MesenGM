// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <memory>
#include <cstdint>

class N64System;
namespace MesenN64
{
	class N64Cpu;
	class N64Rsp;
}

class N64Processors final
{
private:
	std::unique_ptr<MesenN64::N64Cpu> _cpu;
	std::unique_ptr<MesenN64::N64Rsp> _rsp;

public:
	explicit N64Processors(N64System& machine);
	~N64Processors();

	void Reset(bool softReset);
	int64_t ExecuteCpu();
	void AdvanceTimer(uint32_t clocks);
	void SetRcpInterrupt(bool asserted);
	void RequestNmi();
	void InvalidateCode(uint32_t address, uint32_t length);
	void AdvanceRsp(int64_t clocks);
	void CompleteRspDma();
	uint64_t ReadDmem(uint32_t address) const;
	uint64_t GetProgramCounter() const;
	void RestoreRoundingMode();

	// Used by the memory bus and instruction-level tests.
	MesenN64::N64Cpu& GetCpu() { return *_cpu; }
	MesenN64::N64Rsp& GetRsp() { return *_rsp; }
};
