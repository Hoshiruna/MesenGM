#include "pch.h"
#include "N64/N64Video.h"

namespace
{
	uint32_t ToArgb(const uint8_t* rgba)
	{
		return 0xFF000000 | (rgba[0] << 16) | (rgba[1] << 8) | rgba[2];
	}

	uint32_t Expand5(uint32_t value)
	{
		value &= 31;
		return (value << 3) | (value >> 2);
	}

	uint32_t DecodePixel(uint32_t pixel)
	{
		// The software VI marks RGB555 indices with bit 24. Other indices are RGB888.
		if(pixel & (1 << 24)) {
			pixel = (Expand5(pixel >> 10) << 16) | (Expand5(pixel >> 5) << 8) | Expand5(pixel);
		}
		return 0xFF000000 | pixel;
	}
}

void N64Video::Configure(bool pal, uint32_t scale)
{
	// Keep the original 640-wide presentation for 1x and 2x. Higher scales
	// retain the extra detail without changing the logical window size.
	uint32_t multiplier = std::max(1u, scale / 2);
	OutputWidth = Width * multiplier;
	Height = (pal ? 576 : 480) * multiplier;
	Pixels.assign(OutputWidth * Height, 0xFF000000);
}

void N64Video::UpdateRgba(const uint8_t* rgba, uint32_t width, uint32_t height)
{
	if(!rgba || !width || !height) {
		std::fill(Pixels.begin(), Pixels.end(), 0xFF000000);
		return;
	}

	// GPU scanout returns a complete image, sometimes at half vertical resolution.
	// Keep the host frame size fixed when a game switches video modes.
	for(uint32_t y = 0; y < Height; y++) {
		const uint8_t* row = rgba + (y * height / Height) * width * 4;
		uint32_t* output = Pixels.data() + y * OutputWidth;
		// Native and upscaled VI images use a 1:1 or 2:1 horizontal stride.
		// Keep nearest-neighbor sampling without a division per output pixel.
		if(width == OutputWidth || width == OutputWidth * 2) {
			const uint32_t stride = width == OutputWidth ? 4 : 8;
			for(uint32_t x = 0; x < OutputWidth; x++) {
				output[x] = ToArgb(row + x * stride);
			}
		} else {
			for(uint32_t x = 0; x < OutputWidth; x++) {
				output[x] = ToArgb(row + (x * width / OutputWidth) * 4);
			}
		}
	}
}

void N64Video::Update(const uint32_t* source, bool interlaced, bool oddField)
{
	// Keep the opposite field from the previous VI scanout.
	for(uint32_t y = interlaced && oddField ? 1 : 0; y < Height; y += interlaced ? 2 : 1) {
		uint32_t offset = y * Width;
		std::transform(source + offset, source + offset + Width, Pixels.data() + offset, DecodePixel);
	}
}
