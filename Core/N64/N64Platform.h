#pragma once
#include "N64Cartridge.h"
#include "N64Input.h"
#include "N64Pif.h"
#include "N64Video.h"
#include <memory>
#include <mutex>

struct N64Frame
{
	static constexpr uint32_t AudioRate = 48000;
	N64Input Input;
	N64ViOptions ViOptions;
	bool InputPolled = false;
	N64Video Video;
	std::vector<int16_t> Audio;
};

struct N64Boot
{
	static constexpr uint32_t PifSize = N64Pif::RomSize;
	const N64Cartridge& Cartridge;
	std::vector<uint8_t> PifRom;
	bool UseVulkan;
	std::vector<uint8_t> SaveData;
	uint32_t ResolutionScale = 1;

	const char* PifFilename() const { return Cartridge.IsPal ? "pif.pal.rom" : "pif.ntsc.rom"; }
};

class N64Platform final
{
private:
	struct Session;
	mutable std::mutex _sessionMutex;
	std::unique_ptr<Session> _session;

public:
	N64Platform();
	~N64Platform();

	bool Initialize(const N64Boot* boot = nullptr);
	bool IsVulkanActive() const;
	uint32_t GetResolutionScale() const;
	std::vector<uint8_t> GetSaveData();
	void Reset();
	uint32_t RunFrame(N64Frame& frame);
	void Present(N64Video& video);
	void Shutdown();
};
