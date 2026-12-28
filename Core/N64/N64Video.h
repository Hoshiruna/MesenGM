#pragma once
#include <cstdint>
#include <vector>

struct N64ViOptions
{
	bool AntiAliasing = true;
	bool Bilinear = true;
	bool Divot = true;
	bool DitherFilter = true;
	bool FrameInterpolation = false;
};

struct N64Video
{
	static constexpr uint32_t Width = 640;
	uint32_t OutputWidth = Width;
	uint32_t Height = 0;
	std::vector<uint32_t> Pixels;

	void Configure(bool pal, uint32_t scale = 1);
	void UpdateRgba(const uint8_t* rgba, uint32_t width, uint32_t height);
	void Update(const uint32_t* source, bool interlaced, bool oddField);
};
