// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "../N64Video.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class N64Bus;
class N64Processors;

class N64Graphics final
{
public:
	N64Graphics(N64Bus& bus, N64Processors& processors);
	~N64Graphics();
	bool InitializeGpu(uint32_t scale = 1);
	N64ViOptions ViOptions;
	void Reset(bool pal);
	void AdvanceVi(int64_t clocks);
	void AdvanceRdp();
	void Present(N64Video& video);
	uint32_t ReadVi(uint32_t address) const;
	void WriteVi(uint32_t address, uint32_t data);
	uint32_t ReadDp(uint32_t address, int64_t clock) const;
	void WriteDp(uint32_t address, uint32_t data, int64_t clock);
	uint32_t ReadSpan(uint32_t address) const;
	void WriteSpan(uint32_t address, uint32_t data);
	bool FrameReady = false;
	int64_t DpClock = 0;

private:
	struct Backend;
	std::unique_ptr<Backend> _gpu;
	N64Bus& _bus;
	N64Processors& _processors;
	struct Command
	{
		uint32_t start = 0, end = 0, current = 0, clock = 0;
		bool source = false, freeze = false, crashed = false, flush = false, startValid = false, startGclk = false;
		bool bufferBusy = false, pipeBusy = false;
	} _command;
	std::array<uint32_t, 4> _span = {};
	std::array<uint32_t, 44> _packet = {};
	uint32_t _words = 0;
	std::array<uint32_t, 14> _vi = {};
	int64_t _clock = 0;
	bool _pal = false;
	bool _field = false;
	uint32_t _line = 0;
	std::vector<uint32_t> _pixels;

	void Flush();
	void Submit(uint32_t opcode);
	void ResetGpu();
	void SetRegister(uint32_t index, uint32_t data);
	void Scanout();
	void Readback(N64Video& video);
};
