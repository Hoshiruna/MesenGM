#include "pch.h"
#include <array>
#include <cassert>
#include "Genesis/GenesisVdp.h"
#include "Genesis/GenesisM68K.h"
#include "Genesis/GenesisConsole.h"
#include "Genesis/GenesisPsg.h"
#include "Genesis/GenesisZ80.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

// Yamaha YM7101 VDP — native Mesen2 port.
// Algorithm ported from ares/md/vdp/*.cpp, adapted to Mesen2's explicit
// clock-advance model. The console advances each scanline to the CPU's
// current time before the CPU observes or changes VDP state.

namespace
{
	constexpr uint8_t H32VIncrement = 0x85;
	constexpr uint8_t H40VIncrement = 0xA5;
	constexpr uint32_t SlotsPerBlock = 8;

	template<bool Wide>
	struct ScanlineSlots
	{
		static constexpr uint32_t Active = (Wide ? 20 : 16) * SlotsPerBlock;
		static constexpr uint32_t SpriteGap = Wide ? 25 : 19;
		static constexpr uint32_t Hscroll = Wide ? 37 : 30;
		static constexpr uint32_t Total = Active + Hscroll + 13;
	};

	//H40 normally uses four 4-clock EDCLK periods per slot. During sync,
	//the clock follows a repeating pattern of fifteen 5s and two 4s.
	constexpr auto H40SlotEndClocks = [] {
		std::array<uint16_t, ScanlineSlots<true>::Total> ends {};
		uint16_t clock = 0;
		uint32_t edclkPhase = 0;
		for(uint32_t slot = 0; slot < ends.size(); slot++) {
			uint32_t hcounter = slot < 0xB6 ? slot : slot + (0xE4 - 0xB6);
			if(hcounter >= 0xE6 && hcounter <= 0xF6) {
				for(uint32_t period = 0; period < 4; period++) {
					clock += edclkPhase < 15 ? 5 : 4;
					edclkPhase = (edclkPhase + 1) % 17;
				}
			} else {
				clock += 16;
			}
			ends[slot] = clock;
		}
		return ends;
	}();
	static_assert(H40SlotEndClocks.back() == GenesisMasterClocksPerScanline);
}

GenesisVdp::GenesisVdp(Emulator* emu, GenesisConsole* console)
	: _emu(emu), _console(console)
{
	for(auto& buffer : _framebuffers) {
		buffer.resize(MaxWidth * MaxHeight, 0);
	}
	DmaRead = [](uint32_t) -> uint16_t { return 0xFFFF; };
	_region = ConsoleRegion::Ntsc;
}

void GenesisVdp::Power()
{
	memset(_vram, 0, sizeof(_vram));
	memset(_vsram, 0, sizeof(_vsram));
	memset(_cram, 0, sizeof(_cram));
	_vramMode = 0;
	_vramRefreshing = false;
	_cramBusActive = false;
	_cramBusData = 0;
	_command = {};
	_io = {};
	_latch = {};
	_state = {};
	_scanlineStartClock.reset();
	_irq = {};
	_testAddress = 0;
	_frameCount = 0;
	_frameOverscan = false;
	_sealedFrame.reset();
	InvalidateDebugSnapshot();
	_fifo.Power();
	_prefetch.Power();
	_dma.Power();
	_layers.Power();
	_window.Power();
	_layerA.Power();
	_layerB.Power();
	_sprite.Power();
	_dac.Power();
	UpdateScreenParams();
}

void GenesisVdp::Reset()
{
	_command = {};
	_io = {};
	_latch = {};
	_state = {};
	_scanlineStartClock.reset();
	_irq = {};
	_testAddress = 0;
	_frameOverscan = false;
	_sealedFrame.reset();
	InvalidateDebugSnapshot();
	_fifo.Power();
	_prefetch.Power();
	_dma.Power();
	_layers.Power();
	_window.Power();
	_layerA.Power();
	_layerB.Power();
	_sprite.Power();
	_dac.Power();
	UpdateScreenParams();
}

void GenesisVdp::UpdateScreenParams()
{
	//Treat any non-PAL region as NTSC. The MD VDP only distinguishes NTSC
	//vs PAL for timing; NtscJapan differs from Ntsc only in the version
	//register's export flag (handled in ReadM68KIO via _console->GetRegion()).
	if(_region != ConsoleRegion::Pal && V28()) {
		_state.topline = 0x1E5;
		_state.bottomline = 0x0EA;
	}
	if(_region != ConsoleRegion::Pal && V30()) {
		_state.topline = 0x000;
		_state.bottomline = 0x1FF;
	}
	if(_region == ConsoleRegion::Pal && V28()) {
		_state.topline = 0x1CA;
		_state.bottomline = 0x102;
	}
	if(_region == ConsoleRegion::Pal && V30()) {
		_state.topline = 0x1D2;
		_state.bottomline = 0x10A;
	}
}

//--- Scanline execution ---

void GenesisVdp::BeginScanline(uint64_t masterClock)
{
	_scanlineStartClock = masterClock;
	_scanlineSlot = 0;
	_latch.displayWidth = _io.displayWidth;
	_latch.clockSelect = _io.clockSelect;
	_state.edclkPos = 0;
	if(_debugCaptureFrame && _state.vcounter < GenesisScreenHeightV30) {
		_debugFrames[_debugWriteIndex].Lines[_state.vcounter].Count = 0;
	}

	_debugInScanline = true;
	_dac.pixels = GetLineBuffer();
	_dac.active = _dac.pixels;
	_state.hcounter = 0;
	Vedge();
	_sprite.Begin();
	_scanlineIsTop = _state.vcounter == _state.topline;
}

void GenesisVdp::AdvanceScanline(uint64_t masterClock)
{
	if(!_scanlineStartClock || masterClock <= *_scanlineStartClock) {
		return;
	}
	uint32_t elapsed = (uint32_t)std::min<uint64_t>(masterClock - *_scanlineStartClock, GenesisMasterClocksPerScanline);
	if(H40()) {
		AdvanceScanlineSlots<true>(elapsed);
	} else {
		AdvanceScanlineSlots<false>(elapsed);
	}
}

template<bool Wide>
void GenesisVdp::AdvanceScanlineSlots(uint32_t elapsed)
{
	using Timing = ScanlineSlots<Wide>;
	while(_scanlineSlot < Timing::Total) {
		uint32_t slotEndClock = (_scanlineSlot + 1) * (Wide ? 16 : 20);
		if constexpr(Wide) {
			if(_latch.clockSelect) {
				slotEndClock = H40SlotEndClocks[_scanlineSlot];
			}
		}
		if(slotEndClock > elapsed) {
			break;
		}
		if(_scanlineSlot < Timing::Active) {
			StepActiveSlot<Wide>(_scanlineSlot);
		} else {
			StepBlankingSlot<Wide>(_scanlineSlot - Timing::Active);
		}
		_scanlineSlot++;
	}
}

void GenesisVdp::EndScanline()
{
	_debugInScanline = false;
	_scanlineStartClock.reset();

	if(_state.vcounter == _state.bottomline) {
		_latch.overscan = _io.overscan;
		_frameCount++;
		UpdateScreenParams();
	}
}

//--- Timing helpers ---

void GenesisVdp::Htick()
{
	//ares uses n8 hcounter (8-bit) which wraps 0xFF→0x00 naturally.
	//Mesen2 uses uint32_t, so mask with 0xFF to mimic the n8 wrap behavior.
	//Without this, hcounter goes 0xFF→0x100→0x101→...→0x1D2 and never returns
	//to 0x00, breaking Vedge()/Hblank()/Vtick() timing and causing off-screen
	//pixel positions in Direct Color DMA.
	_state.hcounter = (_state.hcounter + 1) & 0xFF;
	if(H40()) {
		if(_state.hcounter == 0x06) {
			Hblank(0);
		} else if(_state.hcounter == H40VIncrement) {
			Vtick();
		} else if(_state.hcounter == 0xB3) {
			Hblank(1);
		} else if(_state.hcounter == 0xB6) {
			_state.hcounter = 0xE4;
		}
	} else {
		if(_state.hcounter == 0x05) {
			Hblank(0);
		} else if(_state.hcounter == H32VIncrement) {
			Vtick();
		} else if(_state.hcounter == 0x93) {
			Hblank(1);
		} else if(_state.hcounter == 0x94) {
			_state.hcounter = 0xE9;
		}
	}
	if(_state.hcounter == 1 && _state.fieldTogglePending) {
		_state.field ^= 1;
		_state.fieldTogglePending = false;
	}
	IrqPoll();
	_emu->ProcessPpuCycle<CpuType::GenesisM68K>();
}

void GenesisVdp::Vtick()
{
	if(_state.vblank) {
		_irq.hblank.counter = _irq.hblank.frequency;
	} else if(_irq.hblank.counter-- == 0) {
		_irq.hblank.counter = _irq.hblank.frequency;
		_irq.hblank.pending = 1;
		_irq.delay = H40() ? 3 : 2;
	}
	_state.vcounter = NextVCounter();
	VblankCheck();
}

uint16_t GenesisVdp::NextVCounter() const
{
	return (_state.vcounter == _state.bottomline ? _state.topline : _state.vcounter + 1) & 0x1FF;
}

void GenesisVdp::Hblank(bool line)
{
	_state.hblank = line;
}

void GenesisVdp::Vblank(bool line)
{
	uint8_t newTransitioned = _state.vblank ^ (line ? 1 : 0);
	_irq.vblank.transitioned |= newTransitioned;
	if(newTransitioned && line) {
		//VBlank latches the mode. The first H=$01 afterward clocks ODD.
		bool wasInterlaced = (_latch.interlaceMode & 1) != 0;
		_latch.interlaceMode = _io.interlaceMode;
		bool isInterlaced = (_latch.interlaceMode & 1) != 0;
		if(!wasInterlaced || !isInterlaced) {
			_state.field = 0;
		}
		_state.fieldTogglePending = isInterlaced;
	}
	if(_state.vblank > (line ? 1 : 0)) {
		_state.topline = _state.vcounter;
	}
	_state.vblank = line ? 1 : 0;
}

void GenesisVdp::Vedge()
{
	_console->GetZ80()->SetIrq(_irq.vblank.transitioned && _state.vblank);
	if(!_irq.vblank.transitioned) {
		return;
	}
	_irq.vblank.transitioned = 0;
	if(_state.vblank) {
		_irq.vblank.pending = 1;
		_irq.delay = H40() ? 3 : 2;
	}
}

void GenesisVdp::VblankCheck()
{
	if(V28()) {
		if(_state.vcounter == 0x0E0) {
			Vblank(1);
		}
		if(_state.vcounter == 0x1FF) {
			Vblank(0);
		}
	}
	if(V30()) {
		if(_state.vcounter == 0x0F0) {
			Vblank(1);
		}
		if(_state.vcounter == 0x1FF) {
			Vblank(0);
		}
	}
}

void GenesisVdp::IrqPoll()
{
	if(_irq.delay) {
		_irq.delay--;
	}
	//The first tick samples the write. Count only complete slots after that
	//edge toward the interrupt enable delay (three in H40, two in H32).
	if(_irq.hblank.enableDelay && --_irq.hblank.enableDelay == 0) {
		_irq.hblank.sampledEnable = _irq.hblank.enable;
	}
	if(_irq.vblank.enableDelay && --_irq.vblank.enableDelay == 0) {
		_irq.vblank.sampledEnable = _irq.vblank.enable;
	}
}

void GenesisVdp::Slot()
{
	_state.rambusy = 0;
	if(!(_state.rambusy = _fifo.Run(*this))) {
		_state.rambusy = _prefetch.Run(*this);
	}
}

//--- Tick + slot helpers ---

template<bool H40>
void GenesisVdp::TickAndSlot()
{
	//Match ares tick() order exactly (main.cpp lines 28-74):
	//  dma.run → fullslotStep → htick → cram.bus dot → displayEnable latch
	//       → fifo.tick → dma.fetch → vram.refreshing=0 → preload--
	//       → rambusy=1
	//Then Mesen2-specific Slot() (fifo.run / prefetch.run).
	_dma.Run(*this);
	Htick();
	//Cram bus dot BEFORE _fifo.Tick — ares checks latency > 1 (pre-tick value).
	if(_cramBusActive) {
		_dac.Dot(*this, _state.hcounter * 2 + 1, _cramBusData);
		if((_latch.displayEnable && !_state.vblank) || _fifo.slots[0].empty() || _fifo.slots[0].target != 3) {
			_cramBusActive = false;
		} else {
			if(_fifo.slots[0].latency > 1 || _vramRefreshing) {
				_cramBusData = _cram[_io.backgroundColor];
			}
			_dac.Dot(*this, _state.hcounter * 2 + 2, _cramBusData);
		}
	}
	FinishBusTick();
}

void GenesisVdp::FinishBusTick()
{
	if(_latch.displayEnable > _io.displayEnable || _fifo.empty()) {
		_latch.displayEnable = _io.displayEnable;
	}
	_fifo.Tick();
	if(_dma.active && !_vramRefreshing) {
		_dma.Fetch(*this);
	}
	_vramRefreshing = false;
	if(_dma.active && _dma.preload > 0) {
		_dma.preload--;
	}
	_state.rambusy = 1;
}

template<bool H40>
void GenesisVdp::TickAndRefresh()
{
	//Match ares tick() refresh slot order (main.cpp lines 28-74 with _refresh=true):
	//  dma.run → fullslotStep → htick → cram.bus dot → displayEnable latch
	//       → vram.refreshing=1 → preload=h40?6:4 → rambusy=1
	//NOTE: ares does NOT call fifo.tick() in refresh slots. Mesen2 previously
	//called _fifo.Tick() here, which is a bug — FIFO advances during refresh
	//when it shouldn't, breaking DMA timing.
	_dma.Run(*this);
	Htick();
	if(_cramBusActive) {
		_dac.Dot(*this, _state.hcounter * 2 + 1, _cramBusData);
		if((_latch.displayEnable && !_state.vblank) || _fifo.slots[0].empty() || _fifo.slots[0].target != 3) {
			_cramBusActive = false;
		} else {
			if(_fifo.slots[0].latency > 1 || _vramRefreshing) {
				_cramBusData = _cram[_io.backgroundColor];
			}
			_dac.Dot(*this, _state.hcounter * 2 + 2, _cramBusData);
		}
	}
	if(_latch.displayEnable > _io.displayEnable || _fifo.empty()) {
		_latch.displayEnable = _io.displayEnable;
	}
	_vramRefreshing = true;
	if(_dma.active && _dma.preload > 0) {
		_dma.preload = H40 ? 6 : 4;
	}
	//Don't clear _vramRefreshing here — ares leaves vram.refreshing=1 until
	//the next non-refresh slot checks and clears it (in TickAndSlot).
	_state.rambusy = 1;
}

//--- Framebuffer management ---

void GenesisVdp::BeginDrawFrame()
{
	_sealedFrame.reset();
	//The decoder may still be reading the last submitted frame.
	_renderBufferIndex = _submittedBufferIndex ^ 1;
	auto& buffer = _framebuffers[_renderBufferIndex];
	uint32_t bgColor = Color(_cram[_io.backgroundColor], 1);
	std::fill(buffer.begin(), buffer.end(), bgColor);

	_debugCaptureFrame = !_emu->IsRunAheadFrame();
	if(_debugCaptureFrame) {
		auto& frame = _debugFrames[_debugWriteIndex];
		frame.HscrollWriteCount = 0;
		frame.HscrollWritesTruncated = false;
		for(auto& line : frame.Lines) {
			line.Count = 0;
			line.Hscroll = {};
		}
	}
}

void GenesisVdp::GetDebugTimingState(GenesisVdpTimingState& state) const
{
	state.FrameCount = GetFrameCount();
	state.VCounter = GetVCounter();
	state.HCounter = GetHCounter();
	state.FirstScanline = _state.topline;
	state.LastScanline = _state.bottomline;
	state.VBlank = IsVblank();
	state.HBlank = IsHblank();
	state.DisplayEnable = IsDisplayEnable();
}

PpuFrameInfo GenesisVdp::GetFrameInfo()
{
	if(_sealedFrame) {
		return _sealedFrame->Info;
	}

	PpuFrameInfo info {};
	info.FrameBuffer = reinterpret_cast<uint8_t*>(GetRenderBuffer() + GetTopBorder(_frameOverscan) * MaxWidth);
	info.Width = GetScreenWidth();
	info.Height = GetScreenHeight();
	info.FrameBufferSize = MaxWidth * info.Height * sizeof(uint32_t);
	info.FrameCount = _frameCount;
	info.ScanlineCount = GetVisibleHeight();
	return info;
}

PpuFrameInfo GenesisVdp::SealDrawFrame()
{
	assert(!_scanlineStartClock && !_sealedFrame);
	_sealedFrame = SealedFrame { GetFrameInfo(), _renderBufferIndex, _debugCaptureFrame };
	//No raster writer may retain a cursor into the frame we are about to deliver.
	_dac.pixels = nullptr;
	_dac.active = nullptr;
	if(_debugCaptureFrame) {
		CaptureDebugFrame(_sealedFrame->Info);
		_debugCaptureFrame = false;
	}
	return _sealedFrame->Info;
}

void GenesisVdp::MarkFrameSubmitted()
{
	assert(_sealedFrame);
	_submittedBufferIndex = _sealedFrame->BufferIndex;
	if(_sealedFrame->HasDebugSnapshot) {
		std::lock_guard lock(_debugFrameMutex);
		_debugWriteIndex ^= 1;
		_debugFrameReady = true;
	}
}

void GenesisVdp::CaptureDebugFrame(const PpuFrameInfo& info)
{
	auto& frame = _debugFrames[_debugWriteIndex];
	uint16_t base = GetSpriteTableWordAddress();
	frame.State = {
		info.FrameCount,
		info.Width,
		info.Height,
		_state.vcounter,
		_state.hcounter,
		uint32_t(base) * 2,
		_latch.interlaceMode,
		_sprite.FrameObjectLimit(H40()),
		0,
	};
	for(uint32_t i = 0; i < frame.State.SpriteCount; i++) {
		uint16_t address = base + i * 4;
		const auto& cached = _sprite.cache[i];
		frame.Sprites[i] = {
			VramReadWord(_vram, _vramMode, address),
			VramReadWord(_vram, _vramMode, address + 1),
			VramReadWord(_vram, _vramMode, address + 2),
			VramReadWord(_vram, _vramMode, address + 3),
			cached.y,
			PackSpriteSizeLink(cached),
		};
	}

	uint32_t columns = 32 * (1 + _layers.nametableWidth);
	uint32_t rows = 32 * (1 + _layers.nametableHeight);
	if(_layers.nametableHeight == 2) {
		rows = 64;
	}
	if(_layers.nametableWidth == 2) {
		columns = 32;
		rows = 1;
	}
	frame.Graphics = {
		_vramMode,
		columns,
		rows,
		_io.backgroundColor,
		_layerA.nametableAddress,
		_layerB.nametableAddress,
		_layerA.generatorAddress,
		_layerB.generatorAddress,
		_sprite.generatorAddress,
		(0u - VramReadWord(_vram, _vramMode, _layers.hscrollAddress)) & 0x3FF,
		uint32_t(_vsram[0] & 0x7FF),
		(0u - VramReadWord(_vram, _vramMode, _layers.hscrollAddress + 1)) & 0x3FF,
		uint32_t(_vsram[1] & 0x7FF),
	};
	std::copy_n(_vram, VRAMSize, frame.Vram);
	for(uint32_t i = 0; i < CRAMSize; i++) {
		frame.Palette[i] = Color(_cram[i], 1);
		frame.Cram[i] = _cram[i];
	}
}

bool GenesisVdp::GetDebugSnapshot(int32_t scanline, GenesisVdpDebugState& state, GenesisVdpDebugSprite* sprites, GenesisVdpDebugMapping* mappings, GenesisVdpDebugHscroll& hscroll, GenesisVdpDebugHscrollWrites* writes)
{
	std::lock_guard lock(_debugFrameMutex);
	if(!_debugFrameReady) {
		return false;
	}

	const auto& frame = _debugFrames[_debugWriteIndex ^ 1];
	state = frame.State;
	hscroll = {};
	if(writes) {
		writes->Count = 0;
		writes->Truncated = 0;
	}
	std::copy_n(frame.Sprites, state.SpriteCount, sprites);
	if(scanline >= 0 && uint32_t(scanline) < state.Height) {
		const auto& line = frame.Lines[scanline];
		state.MappingCount = line.Count;
		std::copy_n(line.Mappings, state.MappingCount, mappings);
		hscroll = line.Hscroll;
		if(hscroll.Captured) {
			uint16_t address = uint16_t(hscroll.EntryAddress / 2);
			hscroll.FrameEndRawA = VramReadWord(frame.Vram, hscroll.VramMode, address);
			hscroll.FrameEndRawB = VramReadWord(frame.Vram, hscroll.VramMode, address + 1);
			if(writes) {
				CopyHscrollWrites(frame, line, *writes);
			}
		}
	}
	return true;
}

void GenesisVdp::CopyHscrollWrites(const DebugFrame& frame, const DebugLine& line, GenesisVdpDebugHscrollWrites& writes)
{
	const auto& fetch = line.Hscroll;
	uint32_t addressMask = fetch.VramMode == 0 ? 0xFFFFu : 0x1FFFFu;
	uint32_t entryAddress = fetch.EntryAddress & addressMask;
	writes.Truncated = frame.HscrollWritesTruncated;
	for(uint32_t i = 0; i < frame.HscrollWriteCount; i++) {
		const auto& change = frame.HscrollWrites[i];
		if(change.VramMode != fetch.VramMode || ((change.Address - entryAddress) & addressMask) >= 4) {
			continue;
		}
		if(writes.Count == GenesisVdpDebugHscrollWrites::MaxCount) {
			writes.Truncated = 1;
			break;
		}
		auto& result = writes.Changes[writes.Count++];
		result = change;
		result.BeforeFetch = i < line.HscrollWriteIndex;
	}
}

bool GenesisVdp::GetDebugGraphics(GenesisVdpDebugState& state, GenesisVdpDebugGraphics& graphics, GenesisVdpDebugSprite* sprites, uint16_t* vram, uint32_t* palette, uint32_t* cram)
{
	std::lock_guard lock(_debugFrameMutex);
	if(!_debugFrameReady) {
		return false;
	}

	const auto& frame = _debugFrames[_debugWriteIndex ^ 1];
	state = frame.State;
	graphics = frame.Graphics;
	if(sprites) {
		std::copy_n(frame.Sprites, state.SpriteCount, sprites);
	}
	std::copy_n(frame.Vram, VRAMSize, vram);
	std::copy_n(frame.Palette, CRAMSize, palette);
	if(cram) {
		std::copy_n(frame.Cram, CRAMSize, cram);
	}
	return true;
}

bool GenesisVdp::GetDebugPalette(uint32_t& frameCount, uint32_t* palette, uint32_t* cram)
{
	std::lock_guard lock(_debugFrameMutex);
	if(!_debugFrameReady) {
		return false;
	}

	const auto& frame = _debugFrames[_debugWriteIndex ^ 1];
	frameCount = frame.State.FrameCount;
	std::copy_n(frame.Palette, CRAMSize, palette);
	std::copy_n(frame.Cram, CRAMSize, cram);
	return true;
}

void GenesisVdp::InvalidateDebugSnapshot()
{
	std::lock_guard lock(_debugFrameMutex);
	_debugFrameReady = false;
}

uint32_t GenesisVdp::GetTopBorder(bool overscan) const
{
	if(_region != ConsoleRegion::Pal) {
		return 11;
	}
	return overscan ? 30 : 38;
}

uint32_t* GenesisVdp::GetLineBuffer()
{
	uint32_t y = _state.vcounter;
	if(y == 0) {
		//Keep the viewport aligned with the mode used to draw the active rows.
		_frameOverscan = _latch.overscan;
	}

	//Pixel blanking range — matches ares vdp.cpp pixels():
	//NTSC:          y >= 0x0E8 && y < 0x1F5  → nullptr
	//PAL overscan:  y >= 0x108 && y < 0x1E2  → nullptr
	//PAL no-oversc: y >= 0x100 && y < 0x1DA  → nullptr
	//Treat any non-PAL region (incl. NtscJapan) as NTSC.
	if(_region != ConsoleRegion::Pal) {
		if(y >= 0x0E8 && y < 0x1F5) {
			return nullptr;
		}
	} else {
		if(_latch.overscan && y >= 0x108 && y < 0x1E2) {
			return nullptr;
		}
		if(!_latch.overscan && y >= 0x100 && y < 0x1DA) {
			return nullptr;
		}
	}

	//Map vcounter to framebuffer row — matches ares vdp.cpp pixels():
	//1. Collapse the blank gap by subtracting the vsync region size
	//2. Add top border offset to center active display
	//3. Modulo by visibleHeight (243 NTSC, 294 PAL)
	if(_region != ConsoleRegion::Pal) {
		if(y >= 0x0E8) {
			y -= (0x1F5 - 0x0E8); //y -= 0x10D
		}
	} else {
		if(_latch.overscan) {
			if(y >= 0x108) {
				y -= (0x1E2 - 0x108); //y -= 0xDA
			}
		} else {
			if(y >= 0x100) {
				y -= (0x1DA - 0x100); //y -= 0xDA
			}
		}
	}
	y = (y + GetTopBorder(_latch.overscan)) % GetVisibleHeight();

	//Safety: if y exceeds MaxHeight, skip (shouldn't happen)
	if(y >= MaxHeight) {
		return nullptr;
	}
	return GetRenderBuffer() + y * MaxWidth;
}

//--- Scanline slots ---

template<bool Wide>
void GenesisVdp::StepActiveSlot(uint32_t slot)
{
	uint32_t block = slot / SlotsPerBlock;
	switch(slot % SlotsPerBlock) {
		case 0:
			_layers.VscrollFetchIndexed(*this, block);
			_layerA.AttributesFetch(*this);
			_layerB.AttributesFetch(*this);
			_window.AttributesFetch(*this, block);
			TickAndSlot<Wide>();
			_layerA.MappingFetch(*this, block);
			break;
		case 1:
			if((block & 3) == 3) {
				TickAndRefresh<Wide>();
			} else {
				TickAndSlot<Wide>();
				Slot();
			}
			_blockDisplayEnabled = IsDisplayEnable();
			break;
		case 2:
			TickAndSlot<Wide>();
			_layerA.PatternFetch(*this, block * 2 + 2);
			break;
		case 3:
			TickAndSlot<Wide>();
			_layerA.PatternFetch(*this, block * 2 + 3);
			break;
		case 4:
			TickAndSlot<Wide>();
			_layerB.MappingFetch(*this, block);
			break;
		case 5:
			TickAndSlot<Wide>();
			_sprite.MappingFetch(*this, block);
			break;
		case 6:
			TickAndSlot<Wide>();
			_layerB.PatternFetch(*this, block * 2 + 2);
			break;
		case 7:
			TickAndSlot<Wide>();
			_layerB.PatternFetch(*this, block * 2 + 3);
			if(_dac.pixels) {
				bool drawLayers = _blockDisplayEnabled && !_scanlineIsTop;
				uint32_t x = block * 16;
				for(uint32_t pixel = 0; pixel < 16; pixel++) {
					if(drawLayers) {
						_dac.Pixel<Wide, true>(*this, x + pixel);
					} else {
						_dac.Pixel<Wide, false>(*this, x + pixel);
					}
				}
			}
			break;
	}
}

template<bool Wide>
void GenesisVdp::StepBlankingSlot(uint32_t slot)
{
	using Timing = ScanlineSlots<Wide>;
	constexpr uint32_t LastSpritePattern = Wide ? 39 : 31;

	if(slot < 2) {
		TickAndSlot<Wide>();
		Slot();
		if(slot == 1) {
			_layers.VscrollFetch(*this);
			_sprite.End();
		}
		return;
	}

	if(slot < Timing::Hscroll) {
		TickAndSlot<Wide>();
		//Sprite fetches span an external slot. H32 also has an external
		//slot immediately before the horizontal scroll fetch.
		if(slot == Timing::SpriteGap || (!Wide && slot + 1 == Timing::Hscroll)) {
			Slot();
		} else {
			uint32_t firstPatternSlot = slot < Timing::SpriteGap ? 2 : 3;
			_sprite.PatternFetch(*this, slot - firstPatternSlot);
			if(slot >= 6) {
				_sprite.Scan(*this);
			}
		}

		if constexpr(!Wide) {
			if(slot == Timing::SpriteGap) {
				_window.Begin();
			}
		}
		if(slot + 1 == Timing::Hscroll) {
			_layerA.Begin();
			_layerB.Begin();
			if constexpr(Wide) {
				_window.Begin();
			}
		}
		return;
	}

	uint32_t offset = slot - Timing::Hscroll;
	if(offset == 6 && !IsDisplayEnable()) {
		TickAndRefresh<Wide>();
		return;
	}

	TickAndSlot<Wide>();
	switch(offset) {
		case 0: _layers.HscrollFetch(*this); break;
		case 1:
		case 2:
		case 3:
		case 4:
			_sprite.PatternFetch(*this, LastSpritePattern - 6 + offset);
			_sprite.Scan(*this);
			if(offset == 4) {
				_layers.VscrollFetchIndexed(*this, -1);
				_layerA.AttributesFetch(*this);
				_layerB.AttributesFetch(*this);
				_window.AttributesFetch(*this, -1);
			}
			break;
		case 5: _layerA.MappingFetch(*this, -1); break;
		case 6:
		case 10:
			_sprite.PatternFetch(*this, offset == 6 ? LastSpritePattern - 1 : LastSpritePattern);
			_sprite.Scan(*this);
			break;
		case 7:
		case 8:
			_layerA.PatternFetch(*this, offset - 7);
			_sprite.Scan(*this);
			break;
		case 9: _layerB.MappingFetch(*this, -1); break;
		case 11:
		case 12:
			_layerB.PatternFetch(*this, offset - 11);
			_sprite.Scan(*this);
			break;
	}
}

//--- Bus interface ---

uint16_t GenesisVdp::ReadHvCounter() const
{
	uint16_t vcounter = _state.vcounter;
	if(_latch.interlaceMode & 1) {
		if(_latch.interlaceMode & 2) {
			vcounter <<= 1;
		}
		// Double-density mode feeds the shifted counter's bit 8 back into bit 0.
		vcounter = (vcounter & ~1) | ((vcounter >> 8) & 1);
	}
	return (vcounter << 8) | _state.hcounter;
}

void GenesisVdp::SynchronizePort(CpuType cpuType)
{
	uint64_t masterClock = _console->GetCpuMasterClock(cpuType);
	if(cpuType == CpuType::GenesisM68K) {
		_console->RunZ80Until(masterClock);
	}
	_console->RunVdpUntil(masterClock);
	while(HasBusDma()) {
		WaitForPortSlot(cpuType);
	}
}

void GenesisVdp::WaitForPortSlot(CpuType cpuType)
{
	if(_console->WaitForVdpPort(cpuType)) {
		return;
	}

	//An instruction can still be waiting on a port when the frame ends.
	//Service the bus without advancing the raster into the next frame.
	_dma.Run(*this);
	FinishBusTick();
	Slot();
}

uint16_t GenesisVdp::Read(uint32_t address, CpuType cpuType)
{
	SynchronizePort(cpuType);
	switch(address & 0x1E) {
		case 0x00:
		case 0x02: return ReadDataPort(cpuType);
		case 0x04:
		case 0x06: return ReadControlPort();
		case 0x08:
		case 0x0A:
		case 0x0C:
		case 0x0E: return _io.counterLatch ? _state.counterLatchValue : ReadHvCounter();
		default: return 0xFFFF;
	}
}

void GenesisVdp::Write(uint32_t address, uint16_t data, CpuType cpuType)
{
	//Genesis VDP address decode (mirrored every 32 bytes within 0xC00000-0xDFFFFF):
	//  0xC00000-0xC00003: Data port
	//  0xC00004-0xC00007: Control port
	//  0xC00008-0xC0000F: HV counter (read-only)
	//  0xC00010-0xC00017: PSG
	//  0xC00018-0xC0001B: Test address
	//  0xC0001C-0xC0001F: Test data
	uint32_t decode = address & 0x1E; //bits 1-4 (bit 0 = byte select, ignored)

	SynchronizePort(cpuType);

	switch(decode) {
		case 0x00:
		case 0x02: WriteDataPort(data, cpuType); break; //0xC00000-0xC00003
		case 0x04:
		case 0x06:
			WriteControlPort(data);
			UpdateInternalDmaDestination();
			break; //0xC00004-0xC00007
		//0x08-0x0E: HV counter (read-only, ignore writes)
		case 0x10:
		case 0x12:
		case 0x14:
		case 0x16: {
			//PSG: ares forwards to psg.write(data.byte(0)) for word writes.
			//Only the low byte of the word is used.
			_console->GetPsg()->Write(data & 0xFF, _console->GetCpuMasterClock(cpuType));
			break;
		}
		case 0x18:
		case 0x1A: _testAddress = data & 0xF; break;
		case 0x1C:
		case 0x1E: {
			switch(_testAddress) {
				case 0x0:
					//ares io.cpp:88-97 — test register 0 layout:
					//  bit 6:      DAC disable layers
					//  bit 7-8:    DAC force layer
					//  bit 9:      PSG volume override
					//  bit 10-11:  PSG volume channel
					//  bit 12:     sprite disable phase 1 (visible scan)
					//  bit 13:     sprite disable phase 2 (mapping fetch)
					//  bit 14:     sprite disable phase 3 (pattern fetch)
					_dac.disableLayers = (data >> 6) & 1;
					_dac.forceLayer = (data >> 7) & 3;
					_sprite.disablePhase1 = (data >> 12) & 1;
					_sprite.disablePhase2 = (data >> 13) & 1;
					_sprite.disablePhase3 = (data >> 14) & 1;
					break;
			}
			break;
		}
	}
}

uint16_t GenesisVdp::ReadDataPort(CpuType cpuType)
{
	_command.latch = 0;
	_command.ready = 0;
	while(!_prefetch.full()) {
		WaitForPortSlot(cpuType);
	}
	uint16_t data = _prefetch.slot.data;
	_command.address = (_command.address + _command.increment) & 0x1FFFF;
	UpdateInternalDmaDestination();
	_command.ready = 0;
	_prefetch.Read(_command.target, _command.address);
	return data;
}

bool GenesisVdp::TryWriteFifo(uint8_t target, uint32_t address, uint16_t data)
{
	if(_fifo.full()) {
		return false;
	}
	_fifo.Write(target, address, data, { DebugWriteSource::CpuDataPort });
	return true;
}

void GenesisVdp::WriteDataPort(uint16_t data, CpuType cpuType)
{
	_command.latch = 0;
	_command.ready = 1;
	uint8_t target = _command.target;
	uint32_t address = _command.address;
	while(!TryWriteFifo(target, address, data)) {
		if(!_console->WaitForVdpPort(cpuType)) {
			//At frame end the next external slot belongs to the next raster.
			_console->DeferVdpWrite(cpuType, target, address, data);
			break;
		}
	}
	_command.address = (_command.address + _command.increment) & 0x1FFFF;
	UpdateInternalDmaDestination();
}

void GenesisVdp::UpdateInternalDmaDestination()
{
	//Fill and copy share the command registers with the CPU while running.
	if(_command.pending && _dma.mode >= 2 && !_dma.wait) {
		_dma.target = _command.target;
		_dma.address = _command.address;
		_dma.increment = _command.increment;
	}
}

uint16_t GenesisVdp::ReadControlPort()
{
	_command.latch = 0;
	uint16_t result = 0;
	result |= (_region == ConsoleRegion::Pal) ? 1 : 0;
	//Bit 1 = DMA pending (ares: command.pending). This is the "DMA busy"
	//flag polled by software to wait for DMA completion. Mesen2 previously
	//returned _state.hblankOccurred here, which is incorrect — hblankOccurred
	//is an internal flag (set when HBlank transitions, cleared on read)
	//and not part of the status register. The bug caused the Direct Color
	//DMA test ROM's wait-for-DMA loop to exit prematurely.
	result |= (_command.pending & 1) << 1;
	result |= (_state.hblank & 1) << 2;
	result |= ((_state.vblank || !IsDisplayEnable()) ? 1 : 0) << 3;
	result |= ((_latch.interlaceMode & 1) && _state.field) ? (1 << 4) : 0;
	result |= (_sprite.collision & 1) << 5;
	result |= (_sprite.overflow & 1) << 6;
	//F remains set until the VDP acknowledges the vertical interrupt.
	result |= (_irq.vblank.pending & 1) << 7;
	result |= (_fifo.full() ? 1 : 0) << 8;
	result |= (_fifo.empty() ? 1 : 0) << 9;
	if(_m68k) {
		result |= _m68k->GetIrc() & 0xFC00;
	}
	_sprite.collision = 0;
	_sprite.overflow = 0;
	return result;
}

void GenesisVdp::WriteControlPort(uint16_t data)
{
	if(_command.latch) {
		_command.latch = 0;
		_command.address = (_command.address & 0x3FFF) | ((data & 7) << 14);
		_command.target = (_command.target & 0x03) | (((data >> 4) & 3) << 2);
		_command.ready = ((data >> 6) & 1) | (_command.target & 1);
		uint8_t prevPending = _command.pending;
		_command.pending |= ((data >> 7) & 1) & _dma.enable;
		//Keep the active DMA destination separate from the CPU command.
		if(_command.pending && !prevPending) {
			_dma.target = _command.target;
			_dma.address = _command.address;
			_dma.increment = _command.increment;
			if(_dma.mode == 2 && _dma.target == 1) {
				//Writes queued before this command cannot start the VRAM fill.
				_dma.wait = 1;
				_dma.fifoEntriesBeforeFill = _fifo.PendingCount();
			} else {
				_dma.fifoEntriesBeforeFill = 0;
			}
		}
		_prefetch.Read(_command.target, _command.address);
		if(_command.pending && _dma.mode != 2) {
			if(_dma.mode < 2) {
				_dma.preload = 7;
			}
			_dma.read = 0;
			_dma.wait = 0;
		}
		_dma.Synchronize(*this);
		return;
	}

	_command.target = (_command.target & 0x0C) | ((data >> 14) & 3);
	_command.ready = 1;

	if(((data >> 14) & 3) != 2) {
		_command.address = (_command.address & ~0x3FFF) | (data & 0x3FFF);
		_command.latch = 1;
		return;
	}

	uint8_t reg = (data >> 8) & 0x1F;
	if(!_io.videoMode5 && reg > 0x0A) {
		return;
	}

	switch(reg) {
		case 0x00:
			_io.displayOverlayEnable = data & 1;
			if(!_io.counterLatch && (data & 2)) {
				_state.counterLatchValue = ReadHvCounter();
			}
			_io.counterLatch = (data >> 1) & 1;
			_io.videoMode4 = (data >> 2) & 1;
			_irq.hblank.enable = (data >> 4) & 1;
			_irq.hblank.enableDelay = H40() ? 4 : 3;
			_io.leftColumnBlank = (data >> 5) & 1;
			break;
		case 0x01: {
			_io.videoMode5 = (data >> 2) & 1;
			_io.overscan = (data >> 3) & 1;
			_dma.enable = (data >> 4) & 1;
			_irq.vblank.enable = (data >> 5) & 1;
			_irq.vblank.enableDelay = H40() ? 4 : 3;
			_io.displayEnable = (data >> 6) & 1;
			_vramMode = (data >> 7) & 1;
			VblankCheck();
			break;
		}
		case 0x02: _layerA.nametableAddress = (_layerA.nametableAddress & 0x0FFF) | ((data & 0x78) << 9); break;
		case 0x03: _window.nametableAddress = (_window.nametableAddress & 0x03FF) | ((data & 0x7E) << 9); break;
		case 0x04: _layerB.nametableAddress = (_layerB.nametableAddress & 0x0FFF) | ((data & 0x0F) << 12); break;
		case 0x05: _sprite.nametableAddress = (_sprite.nametableAddress & 0x00FF) | ((data & 0xFF) << 8); break;
		case 0x06: _sprite.generatorAddress = (_sprite.generatorAddress & 0x7FFF) | ((data & 0x20) << 10); break;
		case 0x07: _io.backgroundColor = data & 0x3F; break;
		case 0x0A: _irq.hblank.frequency = data & 0xFF; break;
		case 0x0B:
			_layers.hscrollMode = data & 3;
			_layers.vscrollMode = (data >> 2) & 1;
			_irq.external.enable = (data >> 3) & 1;
			break;
		case 0x0C:
			_io.displayWidth = data & 1;
			_io.interlaceMode = (data >> 1) & 3;
			_io.shadowHighlightEnable = (data >> 3) & 1;
			_io.externalColorEnable = (data >> 4) & 1;
			_io.hsync = (data >> 5) & 1;
			_io.vsync = (data >> 6) & 1;
			_io.clockSelect = (data >> 7) & 1;
			break;
		case 0x0D: _layers.hscrollAddress = (data & 0x7F) << 9; break;
		case 0x0E:
			_layerA.generatorAddress = (_layerA.generatorAddress & 0x7FFF) | ((data & 1) << 15);
			_layerB.generatorAddress = (_layerB.generatorAddress & 0x7FFF) | (((data & 0x11) == 0x11) ? 0x8000 : 0);
			break;
		case 0x0F: _command.increment = data & 0xFF; break;
		case 0x10:
			_layers.nametableWidth = data & 3;
			_layers.nametableHeight = (data >> 4) & 3;
			break;
		case 0x11:
			_window.io.hoffset = (data & 0x1F) << 4;
			_window.io.hdirection = (data >> 7) & 1;
			break;
		case 0x12:
			_window.io.voffset = (data & 0x1F) << 3;
			_window.io.vdirection = (data >> 7) & 1;
			break;
		case 0x13: _dma.length = (_dma.length & 0xFF00) | (data & 0xFF); break;
		case 0x14: _dma.length = (_dma.length & 0x00FF) | ((data & 0xFF) << 8); break;
		case 0x15: _dma.source = (_dma.source & 0x3FFF00) | (data & 0xFF); break;
		case 0x16: _dma.source = (_dma.source & 0x3F00FF) | ((data & 0xFF) << 8); break;
		case 0x17:
			_dma.source = (_dma.source & 0x00FFFF) | ((data & 0x3F) << 16);
			_dma.mode = (data >> 6) & 3;
			break;
	}
}

//--- IRQ interface ---

bool GenesisVdp::GetVblankIrq() const
{
	return _irq.vblank.sampledEnable && _irq.vblank.pending && !_irq.delay;
}
bool GenesisVdp::GetHblankIrq() const
{
	return _irq.hblank.sampledEnable && _irq.hblank.pending;
}
bool GenesisVdp::GetExternalIrq() const
{
	return _irq.external.enable && _irq.external.pending;
}

void GenesisVdp::AcknowledgeIrq()
{
	//The CPU has already sampled the interrupt level. The VDP checks its outputs again at IACK.
	if(GetVblankIrq()) {
		_irq.vblank.pending = 0;
	} else if(GetHblankIrq()) {
		_irq.hblank.pending = 0;
	} else if(GetExternalIrq()) {
		_irq.external.pending = 0;
	}
}

//--- VRAM access ---

uint16_t GenesisVdp::VramReadWord(const uint16_t* vram, uint8_t mode, uint16_t address)
{
	if(mode == 0) {
		return vram[address & 0x7FFF];
	}
	// In 128 KiB mode, word-address bit 0 selects the opposite physical byte lane.
	uint16_t offset = (address >> 1 & 0x7E00) | (address & 0x01FE) | (address >> 9 & 1);
	uint8_t data = vram[offset & 0x7FFF] >> ((address & 1) ? 8 : 0);
	return data | (data << 8);
}

void GenesisVdp::VramWriteWord(uint16_t* vram, uint8_t mode, uint16_t address, uint16_t data)
{
	if(mode == 0) {
		vram[address & 0x7FFF] = data;
	} else {
		uint16_t offset = (address >> 1 & 0x7E00) | (address & 0x01FE) | (address >> 9 & 1);
		if((address & 1) == 0) {
			vram[offset & 0x7FFF] = (vram[offset & 0x7FFF] & 0xFF00) | (data & 0xFF);
		} else {
			vram[offset & 0x7FFF] = (vram[offset & 0x7FFF] & 0x00FF) | ((data & 0xFF) << 8);
		}
	}
}

uint8_t GenesisVdp::VramReadByte(const uint16_t* vram, uint8_t mode, uint32_t address)
{
	uint16_t word = VramReadWord(vram, mode, (uint16_t)(address >> 1));
	return (address & 1) ? (word & 0xFF) : (word >> 8);
}

void GenesisVdp::WriteVramByte(uint32_t address, uint8_t data, DebugWriteOrigin origin)
{
	uint16_t wordAddress = uint16_t(address >> 1);
	uint16_t previous = VramReadWord(_vram, _vramMode, wordAddress);
	uint16_t word = (address & 1) ? (previous & 0xFF00) | data : (previous & 0x00FF) | (data << 8);
	VramWriteWord(_vram, _vramMode, wordAddress, word);
	if(_debugCaptureFrame) {
		RecordHscrollWrite(address, previous, origin);
	}
}

void GenesisVdp::RecordHscrollWrite(uint32_t address, uint16_t previousWord, DebugWriteOrigin origin)
{
	uint32_t addressMask = _vramMode == 0 ? 0xFFFFu : 0x1FFFFu;
	uint32_t tableAddress = uint32_t(_layers.hscrollAddress) * 2;
	//Line-scroll mode can index 256 entries of two words each.
	if(((address - tableAddress) & addressMask) >= 256 * 4) {
		return;
	}

	uint16_t word = VramReadWord(_vram, _vramMode, uint16_t(address >> 1));
	if(word == previousWord) {
		return;
	}

	auto& frame = _debugFrames[_debugWriteIndex];
	if(frame.HscrollWriteCount == DebugHscrollWriteCapacity) {
		frame.HscrollWritesTruncated = true;
		return;
	}
	frame.HscrollWrites[frame.HscrollWriteCount++] = {
		address & addressMask,
		origin.Address,
		previousWord,
		word,
		uint16_t(_state.vcounter),
		uint16_t(_state.hcounter),
		uint8_t(origin.Source),
		_vramMode,
		_debugInScanline,
		0,
	};
}

//--- FIFO ---

void GenesisVdp::FIFO::Tick()
{
	for(auto& s : slots) {
		if(!s.empty() && s.latency > 0) {
			s.latency--;
		}
	}
}

void GenesisVdp::FIFO::Advance(GenesisVdp& vdp)
{
	if(vdp._dma.fifoEntriesBeforeFill > 0) {
		vdp._dma.fifoEntriesBeforeFill--;
	} else if(vdp._command.pending && vdp._dma.mode == 2) {
		if(slots[0].target == 1) {
			vdp._dma.data = slots[0].data;
		} else {
			vdp._dma.data = slots[1].data;
		}
		//Latch the current destination when the seed reaches VRAM.
		//Control-port writes can change it after DMA is armed.
		vdp._dma.address = vdp._command.address;
		vdp._dma.target = vdp._command.target;
		vdp._dma.increment = vdp._command.increment;
		vdp._dma.read = 1;
		vdp._dma.wait = 0;
	}
	std::swap(slots[0], slots[1]);
	std::swap(slots[1], slots[2]);
	std::swap(slots[2], slots[3]);
}

bool GenesisVdp::FIFO::Run(GenesisVdp& vdp)
{
	if(empty()) {
		return false;
	}
	if(slots[0].latency > 0) {
		return false;
	}
	if(vdp._dma.active && vdp._dma.preload > 0) {
		return false;
	}

	if(slots[0].target == 1 && vdp._vramMode == 0) {
		if(slots[0].lower) {
			slots[0].lower = 0;
			vdp.WriteVramByte(slots[0].address ^ 1, slots[0].data & 0xFF, slots[0].DebugOrigin);
			//ares VRAM::writeByte → VRAM::write → sprite.write — update sprite cache
			vdp._sprite.VramWrite(vdp, slots[0].address >> 1, VramReadWord(vdp._vram, vdp._vramMode, slots[0].address >> 1));
			return true;
		}
		if(slots[0].upper) {
			slots[0].upper = 0;
			vdp.WriteVramByte(slots[0].address, slots[0].data >> 8, slots[0].DebugOrigin);
			vdp._sprite.VramWrite(vdp, slots[0].address >> 1, VramReadWord(vdp._vram, vdp._vramMode, slots[0].address >> 1));
			Advance(vdp);
			return true;
		}
	}

	if(slots[0].target == 3) {
		//ares CRAM::write(n6 address, ...) — address is 6-bit, wraps naturally.
		//Mesen2 must explicitly mask with 0x3F to mimic n6 behavior.
		//Without this, DMA writes to CRAM addr >= 64 are skipped, so only
		//the first 128 words (64 pairs) of a 44352-word DMA land in CRAM.
		uint16_t addr = (slots[0].address >> 1) & 0x3F;
		uint16_t cramVal = ((slots[0].data >> 1) & 7) | (((slots[0].data >> 5) & 7) << 3) | (((slots[0].data >> 9) & 7) << 6);
		vdp._cram[addr] = cramVal;
		vdp._cramBusData = cramVal;
		vdp._cramBusActive = true;
	} else if(slots[0].target == 5) {
		//ares VSRAM::write(n6 address, ...) — address is 6-bit, wraps naturally.
		//Addresses >= 40 are ignored (VSRAM only has 40 entries).
		uint16_t addr = (slots[0].address >> 1) & 0x3F;
		if(addr < VSRAMSize) {
			vdp._vsram[addr] = slots[0].data & 0x7FF;
		}
	} else if(slots[0].target == 1 && vdp._vramMode == 1) {
		vdp.WriteVramByte(slots[0].address | 1, slots[0].data & 0xFF, slots[0].DebugOrigin);
		vdp._sprite.VramWrite(vdp, slots[0].address >> 1, VramReadWord(vdp._vram, vdp._vramMode, slots[0].address >> 1));
	}

	slots[0].lower = 0;
	slots[0].upper = 0;
	Advance(vdp);
	return true;
}

void GenesisVdp::FIFO::Write(uint8_t target, uint32_t address, uint16_t data, DebugWriteOrigin origin)
{
	for(auto& s : slots) {
		if(s.empty()) {
			s.target = target;
			s.address = address;
			s.data = data;
			s.upper = 1;
			s.lower = 1;
			s.latency = 2;
			s.DebugOrigin = origin;
			return;
		}
	}
}

void GenesisVdp::FIFO::Power()
{
	for(auto& s : slots) {
		s = {};
	}
}

uint8_t GenesisVdp::FIFO::PendingCount() const
{
	uint8_t count = 0;
	for(const auto& slot : slots) {
		if(slot.empty()) {
			break;
		}
		count++;
	}
	return count;
}

//--- Prefetch ---

bool GenesisVdp::Prefetch::Run(GenesisVdp& vdp)
{
	if(full()) {
		return false;
	}

	if(vdp._command.target == 0 && vdp._vramMode == 0) {
		if(!slot.lower) {
			slot.lower = 1;
			slot.data = (slot.data & 0xFF00) | VramReadByte(vdp._vram, vdp._vramMode, (vdp._command.address & ~1) | 1);
			return true;
		}
		if(!slot.upper) {
			slot.data = (slot.data & 0x00FF) | (VramReadByte(vdp._vram, vdp._vramMode, vdp._command.address & ~1) << 8);
			slot.upper = 1;
			vdp._command.ready = 1;
			return true;
		}
	}

	if(vdp._command.target == 0 && vdp._vramMode == 1) {
		slot.lower = 1;
		slot.upper = 1;
		uint8_t b = VramReadByte(vdp._vram, vdp._vramMode, vdp._command.address | 1);
		slot.data = b | (b << 8);
		vdp._command.ready = 1;
		return true;
	}

	if(vdp._command.target == 4) {
		slot.lower = 1;
		slot.upper = 1;
		//ares VSRAM::read(n6 address) — n6 masks to 6 bits (0-63),
		//then wraps addresses >= 40 to 0. Without this mask, reads at
		//command addresses >= 0x80 go out of bounds and return 0.
		uint16_t addr = (vdp._command.address >> 1) & 0x3F;
		if(addr >= VSRAMSize) {
			addr = 0;
		}
		slot.data = vdp._vsram[addr] & 0x7FF;
		slot.data |= vdp._fifo.slots[0].data & 0xF800;
		vdp._command.ready = 1;
		return true;
	}

	if(vdp._command.target == 8) {
		slot.lower = 1;
		slot.upper = 1;
		//ares CRAM::read(n6 address) — n6 masks to 6 bits (0-63).
		//Without this mask, reads at command addresses >= 0x80 go out
		//of bounds and return 0, mismatching the write path which masks.
		uint16_t addr = (vdp._command.address >> 1) & 0x3F;
		uint16_t cramR = vdp._cram[addr];
		slot.data = ((cramR & 7) << 1) | (((cramR >> 3) & 7) << 5) | (((cramR >> 6) & 7) << 9);
		slot.data = (slot.data & 0x0EEE) | (vdp._fifo.slots[0].data & ~0x0EEE);
		vdp._command.ready = 1;
		return true;
	}

	if(vdp._command.target == 12) {
		slot.lower = 1;
		slot.upper = 1;
		slot.data = VramReadByte(vdp._vram, vdp._vramMode, vdp._command.address ^ 1);
		slot.data |= vdp._fifo.slots[0].data & 0xFF00;
		vdp._command.ready = 1;
		return true;
	}

	slot.lower = 1;
	slot.upper = 1;
	vdp._command.ready = 1;
	return true;
}

void GenesisVdp::Prefetch::Read(uint8_t target, uint32_t address)
{
	if(target & 1) {
		return;
	}
	slot.upper = 0;
	slot.lower = 0;
}

void GenesisVdp::Prefetch::Power()
{
	slot = {};
	slot.upper = 1;
	slot.lower = 1;
}

//--- DMA ---

void GenesisVdp::DMA::Synchronize(GenesisVdp& vdp)
{
	if(vdp._command.pending && !wait && mode <= 1) {
		active = 1;
	} else {
		active = 0;
	}
}

void GenesisVdp::DMA::Fetch(GenesisVdp& vdp)
{
	if(active && !read) {
		uint32_t sourceAddress = ((mode & 1) << 23) | (source << 1);
		data = vdp.DmaRead(sourceAddress);
		read = 1;
	}
}

bool GenesisVdp::DMA::Run(GenesisVdp& vdp)
{
	if(!vdp._command.pending || wait) {
		return false;
	}
	if(mode <= 1 && !vdp._fifo.full() && read) {
		Load(vdp);
		return true;
	} else if(mode == 2 && vdp._fifo.empty() && !vdp._state.rambusy) {
		Fill(vdp);
		return true;
	} else if(mode == 3 && !vdp._state.rambusy) {
		Copy(vdp);
		return true;
	}
	return false;
}

void GenesisVdp::DMA::Load(GenesisVdp& vdp)
{
	read = 0;
	vdp._fifo.Write(target, address, data, { DebugWriteSource::DmaLoad, (uint32_t(mode & 1) << 23) | (source << 1) });
	source = (source & 0x3F0000) | ((source + 1) & 0xFFFF);
	address = (address + increment) & 0x1FFFF;
	if(--length == 0) {
		vdp._command.pending = 0;
		wait = 1;
		preload = 0;
		vdp._command.address = address;
		Synchronize(vdp);
	}
}

void GenesisVdp::DMA::Fill(GenesisVdp& vdp)
{
	switch(target) {
		case 1:
			vdp.WriteVramByte(address ^ 1, data >> 8, { DebugWriteSource::DmaFill });
			vdp._sprite.VramWrite(vdp, address >> 1, VramReadWord(vdp._vram, vdp._vramMode, address >> 1));
			break;
		case 3: {
			uint16_t addr = (address >> 1) & 0x3F;
			uint16_t cramVal = ((data >> 1) & 7) | (((data >> 5) & 7) << 3) | (((data >> 9) & 7) << 6);
			vdp._cram[addr] = cramVal;
			break;
		}
		case 5: {
			uint16_t addr = (address >> 1) & 0x3F;
			if(addr < VSRAMSize) {
				vdp._vsram[addr] = data & 0x7FF;
			}
			break;
		}
	}
	vdp._state.rambusy = 1;
	source = (source & 0x3F0000) | ((source + 1) & 0xFFFF);
	address = (address + increment) & 0x1FFFF;
	vdp._command.address = address;
	if(--length == 0) {
		vdp._command.pending = 0;
		wait = 1;
		Synchronize(vdp);
	}
}

void GenesisVdp::DMA::Copy(GenesisVdp& vdp)
{
	if(!read) {
		read = 1;
		data = VramReadByte(vdp._vram, vdp._vramMode, source ^ 1);
		vdp._state.rambusy = 1;
		return;
	}
	read = 0;
	vdp.WriteVramByte(address ^ 1, data & 0xFF, { DebugWriteSource::DmaCopy, (source ^ 1) & 0x1FFFF });
	vdp._sprite.VramWrite(vdp, address >> 1, VramReadWord(vdp._vram, vdp._vramMode, address >> 1));
	vdp._state.rambusy = 1;
	source = (source & 0x3F0000) | ((source + 1) & 0xFFFF);
	address = (address + increment) & 0x1FFFF;
	vdp._command.address = address;
	if(--length == 0) {
		vdp._command.pending = 0;
		wait = 1;
		Synchronize(vdp);
	}
}

void GenesisVdp::DMA::Power()
{
	active = 0;
	mode = 0;
	source = 0;
	length = 0;
	data = 0;
	wait = 1;
	fifoEntriesBeforeFill = 0;
	read = 0;
	enable = 0;
	preload = 0;
	target = 0;
	address = 0;
	increment = 0;
}

//--- Layers ---

void GenesisVdp::Layers::HscrollFetch(GenesisVdp& vdp)
{
	if(!vdp.IsDisplayEnable()) {
		vdp.Slot();
		return;
	}
	static const uint32_t mask[] = { 0u, 7u, ~7u, ~0u };
	uint16_t address = hscrollAddress;
	address += ((uint8_t)vdp._state.vcounter & mask[hscrollMode]) << 1;
	vdp._layerA.hscroll = VramReadWord(vdp._vram, vdp._vramMode, address);
	vdp._layerB.hscroll = VramReadWord(vdp._vram, vdp._vramMode, address + 1);

	uint32_t scanline = vdp._state.vcounter;
	if(vdp._debugCaptureFrame && scanline < GenesisScreenHeightV30) {
		auto& frame = vdp._debugFrames[vdp._debugWriteIndex];
		auto& line = frame.Lines[scanline];
		line.HscrollWriteIndex = frame.HscrollWriteCount;
		line.Hscroll = {
			1,
			hscrollMode,
			vdp._vramMode,
			vdp._state.hcounter,
			uint32_t(hscrollAddress) * 2,
			uint32_t(address) * 2,
			vdp._layerA.hscroll,
			vdp._layerB.hscroll,
			0,
			0,
		};
	}
}

void GenesisVdp::Layers::VscrollFetch(GenesisVdp& vdp)
{
	if(vscrollMode == 1) {
		return;
	}
	vdp._layerA.vscroll = vdp._vsram[0] & 0x7FF;
	vdp._layerB.vscroll = vdp._vsram[1] & 0x7FF;
}

void GenesisVdp::Layers::VscrollFetchIndexed(GenesisVdp& vdp, int32_t index)
{
	if(vscrollMode == 0) {
		return;
	}
	if(index == -1) {
		uint16_t val = vdp.H40() ? (vdp._vsram[38] & vdp._vsram[39]) : 0;
		vdp._layerA.vscroll = vdp._layerB.vscroll = val & 0x7FF;
	} else {
		uint16_t address = index << 1;
		vdp._layerA.vscroll = vdp._vsram[address & 63] & 0x7FF;
		vdp._layerB.vscroll = vdp._vsram[(address + 1) & 63] & 0x7FF;
	}
}

void GenesisVdp::Layers::Power()
{
	hscrollMode = 0;
	hscrollAddress = 0;
	vscrollMode = 0;
	nametableWidth = 0;
	nametableHeight = 0;
}

//--- Window ---

void GenesisVdp::Window::Begin()
{
	latch.hoffset = io.hoffset;
	latch.hdirection = io.hdirection;
	latch.voffset = io.voffset;
	latch.vdirection = io.vdirection;
}

void GenesisVdp::Window::AttributesFetch(GenesisVdp& vdp, int32_t attributesIndex)
{
	if(attributesIndex == -1) {
		vdp._layerA.windowed[0] = 0;
		vdp._layerA.windowed[1] = 0;
		return;
	}

	int32_t x = attributesIndex << 4;
	int32_t y = vdp._state.vcounter;
	vdp._layerA.windowed[0] = vdp._layerA.windowed[1];
	vdp._layerA.windowed[1] = (x < (int32_t)latch.hoffset) ^ latch.hdirection || (y < (int32_t)latch.voffset) ^ latch.vdirection;
	if(!vdp._layerA.windowed[1]) {
		return;
	}

	vdp._layerA.attributes.address = vdp.H40() ? (nametableAddress & ~0x400) : (nametableAddress & ~0u);
	vdp._layerA.attributes.hmask = vdp.H40() ? 63 : 31;
	vdp._layerA.attributes.vmask = 31;
	vdp._layerA.attributes.hscroll = 0;
	vdp._layerA.attributes.vscroll = 0;
}

void GenesisVdp::Window::Power()
{
	latch = {};
	io = {};
	nametableAddress = 0;
}

//--- Layer ---

void GenesisVdp::Layer::Begin()
{
	for(auto& p : pixels) {
		p = {};
	}
}

void GenesisVdp::Layer::AttributesFetch(GenesisVdp& vdp)
{
	attributes.address = nametableAddress;
	attributes.hmask = 32 * (1 + vdp._layers.nametableWidth) - 1;
	attributes.vmask = 32 * (1 + vdp._layers.nametableHeight) - 1;
	attributes.hscroll = hscroll;
	attributes.vscroll = vscroll;

	if(vdp._layers.nametableHeight == 2) {
		attributes.vmask = (32 * (1 + 3) - 1) & ~((1 << 6));
	}
	if(vdp._layers.nametableWidth == 2) {
		attributes.hmask = 31;
		attributes.vmask = 0;
	}
}

void GenesisVdp::Layer::MappingFetch(GenesisVdp& vdp, int32_t mappingIndex)
{
	if(!vdp.IsDisplayEnable()) {
		vdp.Slot();
		return;
	}

	bool interlace = vdp._latch.interlaceMode == 3;
	auto x = mappingIndex * 16;
	auto y = (int32_t)vdp._state.vcounter;
	if(interlace) {
		y = y << 1 | vdp._state.field;
	}

	x -= attributes.hscroll & ~15;
	y += attributes.vscroll;

	auto tileX = (x >> 3) & attributes.hmask;
	auto tileY = ((y >> (3 + interlace)) & attributes.vmask);
	uint16_t address = attributes.address + (uint16_t)(tileY * (1 + attributes.hmask) + tileX);
	for(auto& mapping : mappings) {
		auto data = VramReadWord(vdp._vram, vdp._vramMode, address++);
		mapping.address = (data & 0x7FF) << (4 + interlace);
		mapping.hflip = (data >> 11) & 1;
		mapping.palette = (data >> 13) & 3;
		mapping.priority = (data >> 15) & 1;

		auto pixelY = y & (7 + interlace * 8);
		if((data >> 12) & 1) {
			pixelY ^= (7 + interlace * 8);
		}
		mapping.address += pixelY << 1;

		uint32_t extra = mapping.priority << 2 | mapping.palette;
		extra |= extra << 4;
		extra |= extra << 8;
		extra |= extra << 16;
		extras = (extras << 32) | extra;
	}
}

void GenesisVdp::Layer::PatternFetch(GenesisVdp& vdp, uint32_t patternIndex)
{
	if(!vdp.IsDisplayEnable()) {
		vdp.Slot();
		return;
	}

	auto& mapping = mappings[patternIndex & 1];
	uint16_t address = mapping.address;
	uint16_t hi = VramReadWord(vdp._vram, vdp._vramMode, generatorAddress | address);
	uint16_t lo = VramReadWord(vdp._vram, vdp._vramMode, generatorAddress | (address + 1));
	uint32_t data = ((uint32_t)hi << 16) | lo;
	if(mapping.hflip) {
		data = Hflip(data);
	}
	colors = (colors << 32) | data;

	if(patternIndex & 1) {
		uint32_t pixelCount = (patternIndex >> 1) << 4;
		for(int32_t index = 15; index >= 0; index--) {
			uint32_t shift = (index + (attributes.hscroll & 15)) * 4;
			if(windowed[0] && !windowed[1] && (hscroll & 15)) {
				if(15 - index < (hscroll & 15)) {
					shift += 64;
				}
			}
			uint8_t color = (colors >> shift) & 0xF;
			uint8_t extra = (extras >> shift) & 0xF;
			if(color) {
				color |= (extra & 3) << 4;
			}
			pixels[pixelCount++] = { color, (uint8_t)(extra >> 2) };
		}
	}
}

void GenesisVdp::Layer::Power()
{
	hscroll = 0;
	vscroll = 0;
	generatorAddress = 0;
	nametableAddress = 0;
	attributes = {};
	for(auto& p : pixels) {
		p = {};
	}
	colors = 0;
	extras = 0;
	windowed[0] = 0;
	windowed[1] = 0;
	for(auto& m : mappings) {
		m = {};
	}
}

//--- Sprite ---

uint16_t GenesisVdp::GetSpriteTableWordAddress() const
{
	return H40() ? (_sprite.nametableAddress & ~0x1FF) : _sprite.nametableAddress;
}

uint16_t GenesisVdp::PackSpriteSizeLink(const SpriteCache& sprite)
{
	return (sprite.width << 10) | (sprite.height << 8) | sprite.link;
}

void GenesisVdp::Sprite::VramWrite(GenesisVdp& vdp, uint16_t address, uint16_t data)
{
	address -= vdp.GetSpriteTableWordAddress();
	uint32_t limit = vdp.H40() ? 80 : 64;
	if(address >= limit * 8 / 2) {
		return;
	}
	auto& object = cache[address >> 2];
	switch(address & 3) {
		case 0: object.y = data & 0x3FF; break;
		case 1:
			object.link = data & 0x7F;
			object.height = (data >> 8) & 3;
			object.width = (data >> 10) & 3;
			break;
	}
}

void GenesisVdp::Sprite::Begin()
{
	for(auto& m : mappings) {
		m.valid = 0;
	}
	mappingCount = 0;
}

void GenesisVdp::Sprite::End()
{
	for(auto& p : pixels) {
		p.color = 0;
	}
	visibleLink = 0;
	visibleCount = 0;
	visibleStop = 0;
	patternIndex = 0;
	patternSlice = 0;
	patternCount = 0;
	maskActive = 0;
}

void GenesisVdp::Sprite::MappingFetch(GenesisVdp& vdp, uint32_t)
{
	if(!vdp.IsDisplayEnable()) {
		vdp.Slot();
		return;
	}

	//ares: if(test.disablePhase2) return;
	if(disablePhase2) {
		return;
	}

	if(visibleCount++ < LineObjectLimit(vdp.H40())) {
		return;
	}

	bool interlace = vdp._latch.interlaceMode == 3;
	//ares: y = 129 + (i9)vcounter()  — 9-bit signed (bit 8 is sign bit)
	int32_t vc = vdp._state.vcounter;
	if(vc & 0x100) {
		vc -= 0x200;
	}
	int32_t y = 129 + vc;
	if(interlace) {
		y = y << 1 | vdp._state.field;
	}

	if(mappingCount >= 21) {
		return;
	}
	auto id = visible[mappingCount];
	if(id >= 80) {
		return;
	}
	auto& object = cache[id];
	auto height = (1 + object.height) << (3 + interlace);

	auto baseAddress = vdp.GetSpriteTableWordAddress();

	auto& mapping = mappings[mappingCount++];
	auto address = baseAddress + id * 4 + 2;
	uint16_t d2 = VramReadWord(vdp._vram, vdp._vramMode, address);
	uint16_t d3 = VramReadWord(vdp._vram, vdp._vramMode, address + 1);

	mapping.valid = 1;
	mapping.width = object.width;
	mapping.height = object.height;
	mapping.address = (d2 & 0x7FF) << (4 + interlace);
	mapping.hflip = (d2 >> 11) & 1;
	mapping.palette = (d2 >> 13) & 3;
	mapping.priority = (d2 >> 15) & 1;
	mapping.x = d3 & 0x1FF;

	uint32_t scanline = vdp._state.vcounter;
	if(vdp._debugCaptureFrame && scanline < GenesisScreenHeightV30 && mappingCount <= DebugMappingsPerLine) {
		auto& line = vdp._debugFrames[vdp._debugWriteIndex].Lines[scanline];
		line.Mappings[mappingCount - 1] = { id, object.y, PackSpriteSizeLink(object), d2, d3, uint16_t(baseAddress * 2) };
		line.Count = mappingCount;
	}

	y = y - (object.y & (interlace ? 1023 : 511));
	if((d2 >> 12) & 1) {
		y = (height - 1) - y;
	}
	//A sprite spans up to four tile rows, each 16 lines tall in double-density mode.
	y &= interlace ? 63 : 31;

	mapping.address += (y >> (3 + interlace)) << (4 + interlace);
	mapping.address += (y & (7 + interlace * 8)) << 1;
}

void GenesisVdp::Sprite::PatternFetch(GenesisVdp& vdp, uint32_t)
{
	if(!vdp.IsDisplayEnable()) {
		vdp.Slot();
		return;
	}

	//ares: if(test.disablePhase3) mappings[patternIndex].valid = 0;
	if(disablePhase3 && patternIndex < 21) {
		mappings[patternIndex].valid = 0;
	}

	bool interlace = vdp._latch.interlaceMode == 3;

	if(patternIndex < 21 && mappings[patternIndex].valid) {
		auto& object = mappings[patternIndex];
		auto width = (1 + object.width) << 3;
		auto height = (1 + object.height) << (3 + interlace);

		if(!maskActive) {
			if(maskCheck && !object.x) {
				maskActive = 1;
			} else {
				uint32_t x = patternSlice * 8;
				if(object.hflip) {
					x = (width - 1) - x;
				}

				uint32_t tileX = x >> 3;
				uint32_t tileNumber = tileX * (height >> (3 + interlace));
				uint16_t tileAddress = object.address + (tileNumber << (4 + interlace));

				uint16_t hi = VramReadWord(vdp._vram, vdp._vramMode, generatorAddress | tileAddress);
				uint16_t lo = VramReadWord(vdp._vram, vdp._vramMode, generatorAddress | (tileAddress + 1));
				uint32_t data = ((uint32_t)hi << 16) | lo;
				if(object.hflip) {
					data = Hflip(data);
				}
				for(uint32_t i = 0; i < 8; i++) {
					//ares: n9 x = object.x + patternSlice*8 + index - 128
					//n9 is 9-bit unsigned (0-511), wraps on negative/overflow
					uint32_t px = (object.x + patternSlice * 8 + i - 128) & 0x1FF;
					uint8_t color = data >> 28;
					data <<= 4;
					if(pixels[px].solid()) {
						if(color) {
							collision = 1;
						}
					} else {
						color |= object.palette << 4;
						pixels[px] = { color, object.priority };
					}
				}
				if(object.x) {
					maskCheck = 1;
				}
			}
		}

		if(++patternSlice >= (1 + object.width)) {
			patternSlice = 0;
			patternIndex++;
		}
	} else {
		maskCheck = 0;
	}
}

void GenesisVdp::Sprite::Scan(GenesisVdp& vdp)
{
	if(!vdp.IsDisplayEnable()) {
		return;
	}

	//ares: if(test.disablePhase1) visibleStop = 1;
	if(disablePhase1) {
		visibleStop = 1;
	}

	bool interlace = vdp._latch.interlaceMode == 3;
	//ares: y = 129 + (i9)vcounter()  — 9-bit signed (bit 8 is sign bit)
	int32_t vc = vdp._state.vcounter;
	if(vc & 0x100) {
		vc -= 0x200;
	}
	int32_t y = 129 + vc;
	if(interlace) {
		y = y << 1 | vdp._state.field;
	}

	for(int index = 0; index < 2; index++) {
		if(visibleStop) {
			break;
		}
		auto id = visibleLink;
		if(id >= FrameObjectLimit(vdp.H40())) {
			visibleStop = 1;
			break;
		}
		auto& object = cache[id];
		visibleLink = object.link;
		if(!visibleLink || visibleLink >= FrameObjectLimit(vdp.H40())) {
			visibleStop = 1;
		}

		auto objectY = object.y & (interlace ? 1023 : 511);
		auto height = (1 + object.height) << (3 + interlace);
		if(y < (int32_t)objectY) {
			continue;
		}
		if(y >= (int32_t)(objectY + height)) {
			continue;
		}

		if(visibleCount < LineObjectLimit(vdp.H40())) {
			visible[visibleCount++] = id;
		} else {
			//The first excess Y match sets SO before X or pattern data is fetched.
			overflow = 1;
			visibleStop = 1;
		}
	}
}

void GenesisVdp::Sprite::Power()
{
	generatorAddress = 0;
	nametableAddress = 0;
	collision = 0;
	overflow = 0;
	disablePhase1 = 0;
	disablePhase2 = 0;
	disablePhase3 = 0;
	for(auto& p : pixels) {
		p = {};
	}
	for(auto& c : cache) {
		c = {};
	}
	for(auto& m : mappings) {
		m = {};
	}
	mappingCount = 0;
	maskCheck = 0;
	maskActive = 0;
	patternIndex = 0;
	patternSlice = 0;
	patternCount = 0;
	for(auto& v : visible) {
		v = 0;
	}
	visibleLink = 0;
	visibleCount = 0;
	visibleStop = 0;
}

//--- DAC ---

template<bool H40, bool Draw>
void GenesisVdp::DAC::Pixel(GenesisVdp& vdp, uint32_t x)
{
	if(!active) {
		return;
	}

	if constexpr(!Draw) {
		*active++ = Color(vdp._cram[vdp._io.backgroundColor], 1);
	} else {
		GenesisVdp::Pixel g = { vdp._io.backgroundColor, 0, 1 };
		GenesisVdp::Pixel a = vdp._layerA.PixelAt(x);
		GenesisVdp::Pixel b = vdp._layerB.PixelAt(x);
		GenesisVdp::Pixel s = vdp._sprite.PixelAt(x);

		if(disableLayers == 1) {
			if(forceLayer == 1) {
				g = s;
			}
			if(forceLayer == 2) {
				g = a;
			}
			if(forceLayer == 3) {
				g = b;
			}
			a = {};
			b = {};
			s = {};
		}

		auto& bg = (a.above() || (a.solid() && !b.above())) ? a : b.solid() ? b :
																									 g;
		auto& fg = (s.above() || (s.solid() && !b.above() && !a.above())) ? s : bg;

		auto pixel = fg;
		uint8_t mode = 1; //0=shadow, 1=normal, 2=highlight

		if(vdp._io.shadowHighlightEnable) {
			mode = a.priority || b.priority;
			if(&fg == &s) {
				switch(s.color) {
					case 0x0E:
					case 0x1E:
					case 0x2E: mode = 1; break;
					case 0x3E:
						mode += 1;
						pixel = bg;
						break;
					case 0x3F:
						mode = 0;
						pixel = bg;
						break;
					default: mode |= s.priority; break;
				}
			}
		}

		//Debug register AND mask mode (ares dac.cpp:39-52):
		//When disableLayers == 0 and forceLayer != 0, the forced layer acts as
		//a bitwise AND mask on the composited pixel's 6-bit color. If the
		//pixel is the backdrop (nothing was drawn), it is first replaced with
		//the mask layer's pixel, then ANDed. This enables the layer-blending
		//effects in Titan Overdrive 2 (logo screen, blue circles, etc.).
		//Note: the sprite transparent-pixel quirk (PatternFetch writes palette
		//bits into transparent sprite pixels) ensures the AND mask uses the
		//last evaluated sprite's palette when all sprite pixels are transparent.
		if(disableLayers == 0) {
			if(forceLayer == 1) {
				if(pixel.backdrop) {
					pixel = s;
				}
				pixel.color &= s.color;
			}
			if(forceLayer == 2) {
				if(pixel.backdrop) {
					pixel = a;
				}
				pixel.color &= a.color;
			}
			if(forceLayer == 3) {
				if(pixel.backdrop) {
					pixel = b;
				}
				pixel.color &= b.color;
			}
		}

		*active++ = Color(vdp._cram[pixel.color & 0x3F], mode);
	}
}

template<bool H40>
void GenesisVdp::DAC::Output(uint32_t color)
{
	if(active) {
		*active++ = color;
	}
}

void GenesisVdp::DAC::FillLeftBorder(GenesisVdp& vdp)
{
	if(!active) {
		return;
	}
	uint32_t bgColor = Color(vdp._cram[vdp._io.backgroundColor], 1);
	uint32_t borderLeft = vdp.H40() ? 13 * 4 : 13 * 5;
	uint32_t visibleWidth = vdp.H40() ? 320 : 256;
	//Left border fills up to the visible area
	for(uint32_t i = 0; i < borderLeft && i < visibleWidth; i++) {
		*active++ = bgColor;
	}
}

void GenesisVdp::DAC::FillRightBorder(GenesisVdp& vdp)
{
	if(!active) {
		return;
	}
	uint32_t bgColor = Color(vdp._cram[vdp._io.backgroundColor], 1);
	//Right border fills remaining pixels after the visible area
	//In our flat framebuffer, we just fill to the end of the line
	uint32_t* buffer = vdp.GetRenderBuffer();
	uint32_t pos = (uint32_t)(active - buffer);
	uint32_t lineStart = pos - (pos % MaxWidth);
	uint32_t lineEnd = lineStart + MaxWidth;
	while(active < buffer + lineEnd) {
		*active++ = bgColor;
	}
}

void GenesisVdp::DAC::Power()
{
	disableLayers = 0;
	forceLayer = 0;
	pixels = nullptr;
	active = nullptr;
}

void GenesisVdp::DAC::Dot(GenesisVdp& vdp, uint16_t hpos, uint16_t cramColor)
{
	//Direct Color DMA: write cram bus data directly to framebuffer at hpos.
	//Mesen2's framebuffer is 1:1 (320/256 pixels, no duplication, no border).
	//ares uses a wide framebuffer with 4x/5x duplication and 13-dot left border;
	//Mesen2's visible area starts at pixel 0, so:
	//   x = hpos - (hposMin + 13) = hpos - hposStart
	//H40: hposStart = 0x00d + 13 = 0x01A, width = 320
	//H32: hposStart = 0x00b + 13 = 0x018, width = 256
	if(!pixels) {
		return;
	}

	uint32_t x;
	uint16_t hposStart;
	uint32_t maxWidth;
	if(vdp.H40()) {
		hposStart = 0x01A;
		maxWidth = 320;
	} else {
		hposStart = 0x018;
		maxWidth = 256;
	}
	if(hpos < hposStart) {
		return;
	}
	x = hpos - hposStart;
	if(x >= maxWidth) {
		return;
	}

	pixels[x] = Color(cramColor, 1);
}

//--- Color conversion ---

uint32_t GenesisVdp::Color(uint16_t cramColor, uint8_t mode)
{
	static const auto palette = [] {
		//ares DAC levels for shadow, normal, and highlight.
		constexpr int levels[4][8] = {
			{ 0, 29, 52, 70, 87, 101, 116, 130 },
			{ 0, 52, 87, 116, 144, 172, 206, 255 },
			{ 130, 144, 158, 172, 187, 206, 228, 255 },
			{},
		};
		std::array<std::array<uint32_t, 512>, 4> colors {};
		for(uint32_t shade = 0; shade < colors.size(); shade++) {
			for(uint32_t index = 0; index < colors[shade].size(); index++) {
				int red = levels[shade][index & 7];
				int green = levels[shade][(index >> 3) & 7];
				int blue = levels[shade][(index >> 6) & 7];
				int luma = (299 * red + 587 * green + 114 * blue + 500) / 1000;
				//Boost chroma by 15% without changing neutral grays.
				auto boostChroma = [luma](int channel) -> uint32_t {
					return std::clamp(channel + (channel - luma) * 15 / 100, 0, 255);
				};
				colors[shade][index] = 0xFF000000u | (boostChroma(red) << 16) | (boostChroma(green) << 8) | boostChroma(blue);
			}
		}
		return colors;
	}();

	return palette[mode & 3][cramColor & 0x1FF];
}

uint32_t GenesisVdp::Hflip(uint32_t data)
{
	data = (data >> 16 & 0x0000FFFF) | (data << 16 & 0xFFFF0000);
	data = (data >> 8 & 0x00FF00FF) | (data << 8 & 0xFF00FF00);
	data = (data >> 4 & 0x0F0F0F0F) | (data << 4 & 0xF0F0F0F0);
	return data;
}

//--- Serialization ---

void GenesisVdp::Serialize(Serializer& s)
{
	if(!s.IsSaving()) {
		_sealedFrame.reset();
		if(!_emu->IsRunAheadFrame()) {
			InvalidateDebugSnapshot();
		}
	}

	SVArray(_vram, VRAMSize);
	SVArray(_vsram, VSRAMSize);
	SVArray(_cram, CRAMSize);
	SV(_vramMode);
	SV(_vramRefreshing);
	SV(_cramBusActive);
	SV(_cramBusData);

	SV(_command.latch);
	SV(_command.target);
	SV(_command.ready);
	SV(_command.pending);
	SV(_command.address);
	SV(_command.increment);

	SV(_io.displayOverlayEnable);
	SV(_io.counterLatch);
	SV(_io.videoMode4);
	SV(_io.leftColumnBlank);
	SV(_io.videoMode5);
	SV(_io.overscan);
	SV(_io.displayEnable);
	SV(_io.backgroundColor);
	SV(_io.displayWidth);
	SV(_io.interlaceMode);
	SV(_io.shadowHighlightEnable);
	SV(_io.externalColorEnable);
	SV(_io.hsync);
	SV(_io.vsync);
	SV(_io.clockSelect);

	if(!s.IsSaving() && s.GetFormat() != SerializeFormat::Map) {
		//Older states exposed the register value directly.
		_latch.interlaceMode = _io.interlaceMode;
		_state.fieldTogglePending = false;
	}
	SV(_latch.interlaceMode);
	SV(_latch.overscan);
	SV(_latch.displayWidth);
	SV(_latch.clockSelect);
	SV(_latch.displayEnable);

	SV(_state.counterLatchValue);
	SV(_state.hcounter);
	SV(_state.vcounter);
	SV(_state.field);
	SV(_state.fieldTogglePending);
	SV(_state.hblank);
	SV(_state.vblank);
	SV(_state.rambusy);
	SV(_state.edclkPos);
	SV(_state.topline);
	SV(_state.bottomline);
	if(!s.IsSaving() && s.GetFormat() != SerializeFormat::Map) {
		_scanlineStartClock.reset();
	}

	SV(_irq.external.enable);
	SV(_irq.external.pending);
	SV(_irq.hblank.enable);
	SV(_irq.hblank.pending);
	SV(_irq.hblank.counter);
	SV(_irq.hblank.frequency);
	SV(_irq.vblank.enable);
	SV(_irq.vblank.pending);
	SV(_irq.vblank.transitioned);
	SV(_irq.delay);
	if(!s.IsSaving() && s.GetFormat() != SerializeFormat::Map) {
		//Older states only store the register values for the interrupt enables.
		_irq.hblank.sampledEnable = _irq.hblank.enable;
		_irq.vblank.sampledEnable = _irq.vblank.enable;
		_irq.hblank.enableDelay = 0;
		_irq.vblank.enableDelay = 0;
	}
	SV(_irq.hblank.sampledEnable);
	SV(_irq.vblank.sampledEnable);
	SV(_irq.hblank.enableDelay);
	SV(_irq.vblank.enableDelay);

	for(int i = 0; i < 4; i++) {
		SVI(_fifo.slots[i].target);
		SVI(_fifo.slots[i].address);
		SVI(_fifo.slots[i].data);
		SVI(_fifo.slots[i].upper);
		SVI(_fifo.slots[i].lower);
		SVI(_fifo.slots[i].latency);
		if(!s.IsSaving()) {
			_fifo.slots[i].DebugOrigin = {};
		}
	}

	SV(_prefetch.slot.target);
	SV(_prefetch.slot.address);
	SV(_prefetch.slot.data);
	SV(_prefetch.slot.upper);
	SV(_prefetch.slot.lower);
	SV(_prefetch.slot.latency);

	SV(_dma.active);
	SV(_dma.mode);
	SV(_dma.source);
	SV(_dma.length);
	SV(_dma.data);
	SV(_dma.wait);
	if(!s.IsSaving()) {
		//Older states do not record which FIFO entries preceded a fill.
		_dma.fifoEntriesBeforeFill = 0;
	}
	SV(_dma.fifoEntriesBeforeFill);
	SV(_dma.read);
	SV(_dma.enable);
	SV(_dma.preload);
	SV(_dma.target);
	SV(_dma.address);
	SV(_dma.increment);

	SV(_layers.hscrollMode);
	SV(_layers.hscrollAddress);
	SV(_layers.vscrollMode);
	SV(_layers.nametableWidth);
	SV(_layers.nametableHeight);

	SV(_window.latch.hoffset);
	SV(_window.latch.hdirection);
	SV(_window.latch.voffset);
	SV(_window.latch.vdirection);
	SV(_window.io.hoffset);
	SV(_window.io.hdirection);
	SV(_window.io.voffset);
	SV(_window.io.vdirection);
	SV(_window.nametableAddress);

	SV(_layerA.hscroll);
	SV(_layerA.vscroll);
	SV(_layerA.generatorAddress);
	SV(_layerA.nametableAddress);
	SV(_layerA.attributes.address);
	SV(_layerA.attributes.hmask);
	SV(_layerA.attributes.vmask);
	SV(_layerA.attributes.hscroll);
	SV(_layerA.attributes.vscroll);
	SV(_layerA.windowed[0]);
	SV(_layerA.windowed[1]);
	for(int i = 0; i < 2; i++) {
		SVI(_layerA.mappings[i].address);
		SVI(_layerA.mappings[i].hflip);
		SVI(_layerA.mappings[i].palette);
		SVI(_layerA.mappings[i].priority);
	}

	SV(_layerB.hscroll);
	SV(_layerB.vscroll);
	SV(_layerB.generatorAddress);
	SV(_layerB.nametableAddress);
	SV(_layerB.attributes.address);
	SV(_layerB.attributes.hmask);
	SV(_layerB.attributes.vmask);
	SV(_layerB.attributes.hscroll);
	SV(_layerB.attributes.vscroll);
	SV(_layerB.windowed[0]);
	SV(_layerB.windowed[1]);
	for(int i = 0; i < 2; i++) {
		SVI(_layerB.mappings[i].address);
		SVI(_layerB.mappings[i].hflip);
		SVI(_layerB.mappings[i].palette);
		SVI(_layerB.mappings[i].priority);
	}

	SV(_sprite.generatorAddress);
	SV(_sprite.nametableAddress);
	SV(_sprite.collision);
	SV(_sprite.overflow);
	SV(_sprite.disablePhase1);
	SV(_sprite.disablePhase2);
	SV(_sprite.disablePhase3);
	SV(_sprite.mappingCount);
	SV(_sprite.maskCheck);
	SV(_sprite.maskActive);
	SV(_sprite.patternIndex);
	SV(_sprite.patternSlice);
	SV(_sprite.patternCount);
	SV(_sprite.visibleLink);
	SV(_sprite.visibleCount);
	SV(_sprite.visibleStop);
	for(int i = 0; i < 80; i++) {
		SVI(_sprite.cache[i].y);
		SVI(_sprite.cache[i].link);
		SVI(_sprite.cache[i].height);
		SVI(_sprite.cache[i].width);
	}
	for(int i = 0; i < 21; i++) {
		SVI(_sprite.mappings[i].valid);
		SVI(_sprite.mappings[i].width);
		SVI(_sprite.mappings[i].height);
		SVI(_sprite.mappings[i].address);
		SVI(_sprite.mappings[i].hflip);
		SVI(_sprite.mappings[i].palette);
		SVI(_sprite.mappings[i].priority);
		SVI(_sprite.mappings[i].x);
	}
	for(int i = 0; i < 20; i++) {
		SVI(_sprite.visible[i]);
	}

	SV(_dac.disableLayers);
	SV(_dac.forceLayer);
	SV(_testAddress);
	SV(_frameCount);
}

// Explicit template instantiations
template void GenesisVdp::TickAndSlot<true>();
template void GenesisVdp::TickAndSlot<false>();
template void GenesisVdp::TickAndRefresh<true>();
template void GenesisVdp::TickAndRefresh<false>();
template void GenesisVdp::DAC::Pixel<true, true>(GenesisVdp&, uint32_t);
template void GenesisVdp::DAC::Pixel<true, false>(GenesisVdp&, uint32_t);
template void GenesisVdp::DAC::Pixel<false, true>(GenesisVdp&, uint32_t);
template void GenesisVdp::DAC::Pixel<false, false>(GenesisVdp&, uint32_t);
template void GenesisVdp::DAC::Output<true>(uint32_t);
template void GenesisVdp::DAC::Output<false>(uint32_t);
