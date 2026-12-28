#include "pch.h"
#include "N64/Graphics/N64FrameInterpolator.h"
#include "N64/N64Video.h"

namespace
{
	// Keep the motion search at the same cost for all internal resolutions.
	constexpr int SearchWidth = 320;
	constexpr int Block = 16;
	constexpr int Samples = Block * Block / 4;

	void BuildLuma(const std::vector<uint32_t>& pixels, std::vector<uint8_t>& luma, int scale, int height)
	{
		luma.resize(SearchWidth * height);
		const int pitch = SearchWidth * scale;
		for(int y = 0; y < height; y++) {
			const uint32_t* row = pixels.data() + (y * scale + scale / 2) * pitch + scale / 2;
			for(int x = 0; x < SearchWidth; x++) {
				const uint32_t color = row[x * scale];
				luma[y * SearchWidth + x] = uint8_t((77 * ((color >> 16) & 255) + 150 * ((color >> 8) & 255) + 29 * (color & 255)) >> 8);
			}
		}
	}

	int Difference(const uint8_t* a, const uint8_t* b)
	{
		int sum = 0;
		for(int y = 0; y < Block; y += 2) {
			for(int x = 0; x < Block; x += 2) {
				int offset = y * SearchWidth + x;
				sum += std::abs(a[offset] - b[offset]);
			}
		}
		return sum;
	}

	uint32_t Blend(uint32_t a, uint32_t b, uint32_t weight)
	{
		// Blend red and blue in parallel, with a spare byte for each product.
		constexpr uint32_t rb = 0x00FF00FF;
		constexpr uint32_t g = 0x0000FF00;
		uint32_t redBlue = ((a & rb) * (256 - weight) + (b & rb) * weight + 0x00800080) >> 8;
		uint32_t green = ((a & g) * (256 - weight) + (b & g) * weight + 0x00008000) >> 8;
		return 0xFF000000 | (redBlue & rb) | (green & g);
	}
}

N64FrameInterpolator::Motion N64FrameInterpolator::MatchBlock(int x, int y, int height) const
{
	const int offset = y * SearchWidth + x;
	const uint8_t* a = _previousLuma.data() + offset;
	const uint8_t* b = _currentLuma.data() + offset;
	int best = Difference(a, b);
	Motion motion;
	if(best > 3 * Samples) {
		// Search symmetrically about the intermediate block. The maximum
		// displacement is 15 pixels, so only the outer blocks need edge limits.
		for(int step = 8; step > 0; step /= 2) {
			const int centerX = motion.X;
			const int centerY = motion.Y;
			for(int dy = centerY - step; dy <= centerY + step; dy += step) {
				if(dy && (y == 0 || y + Block == height)) {
					continue;
				}
				for(int dx = centerX - step; dx <= centerX + step; dx += step) {
					if((dx == centerX && dy == centerY) || (dx && (x == 0 || x + Block == SearchWidth))) {
						continue;
					}
					int start = -(dy / 2) * SearchWidth - dx / 2;
					int end = start + dy * SearchWidth + dx;
					int score = Difference(a + start, b + end) + 8 * (std::abs(dx) + std::abs(dy));
					if(score < best) {
						best = score;
						motion.X = dx;
						motion.Y = dy;
					}
				}
			}
		}
	}
	motion.Reliable = best <= 20 * Samples;
	return motion;
}

bool N64FrameInterpolator::EstimateMotion(int scale, int height)
{
	BuildLuma(_previous, _previousLuma, scale, height);
	BuildLuma(_current, _currentLuma, scale, height);
	_motion.clear();
	size_t unreliable = 0;
	for(int y = 0; y < height; y += Block) {
		for(int x = 0; x < SearchWidth; x += Block) {
			Motion motion = MatchBlock(x, y, height);
			_motion.push_back(motion);
			if(!motion.Reliable) {
				unreliable++;
			}
		}
	}
	// A large change across the screen is usually a cut. Show the new frame immediately.
	return unreliable * 3 < _motion.size();
}

void N64FrameInterpolator::Render(N64Video& video, int scale) const
{
	const int pitch = int(video.OutputWidth);
	const int blockSize = Block * scale;
	const uint32_t weight = (256 * _fields + _period / 2) / _period;
	size_t index = 0;
	for(int y = 0; y < int(video.Height); y += blockSize) {
		for(int x = 0; x < pitch; x += blockSize) {
			const Motion& motion = _motion[index++];
			const int dx = motion.X * scale;
			const int dy = motion.Y * scale;
			const int shiftX = (dx * _fields + (dx < 0 ? -1 : 1)) / _period;
			const int shiftY = (dy * _fields + (dy < 0 ? -1 : 1)) / _period;
			const int start = -shiftY * pitch - shiftX;
			const int end = start + dy * pitch + dx;
			for(int row = 0; row < blockSize; row++) {
				int offset = (y + row) * pitch + x;
				uint32_t* output = video.Pixels.data() + offset;
				if(!motion.Reliable) {
					const auto& nearest = weight < 128 ? _previous : _current;
					std::copy_n(nearest.data() + offset, blockSize, output);
					continue;
				}
				const uint32_t* a = _previous.data() + offset + start;
				const uint32_t* b = _current.data() + offset + end;
				for(int i = 0; i < blockSize; i++) {
					output[i] = Blend(a[i], b[i], weight);
				}
			}
		}
	}
}

void N64FrameInterpolator::Reset()
{
	_origin = 0;
	_fields = 0;
	_period = 1;
}

void N64FrameInterpolator::Process(N64Video& video, uint32_t origin)
{
	const int scale = int(video.OutputWidth) / SearchWidth;
	if(!origin || !scale || video.OutputWidth % SearchWidth || video.Height % (Block * scale)) {
		Reset();
		return;
	}

	// Count VI fields at the same framebuffer address. Dithering can change
	// between repeated scans, so pixel equality is not a reliable clock.
	if(_origin != origin) {
		_origin = origin;
		_period = _fields == 2 || _fields == 3 ? _fields : 1;
		_fields = 1;
		if(_period == 1 || _previous.size() != video.Pixels.size()) {
			_period = 1;
			return;
		}
		_current.resize(video.Pixels.size());
		_current.swap(video.Pixels);
		if(!EstimateMotion(scale, int(video.Height) / scale)) {
			_current.swap(video.Pixels);
			_period = 1;
			return;
		}
	} else {
		_fields = std::min(_fields + 1, 4);
	}

	// A A A B B B C ... becomes A A A AB(1/3) AB(2/3) B BC(1/3) ...
	if(_fields < _period) {
		Render(video, scale);
	}
	if(_fields == 2) {
		// Keep only real frames as endpoints. Full-rate games never need a copy.
		if(_period > 1) {
			_previous.swap(_current);
		} else {
			_previous = video.Pixels;
		}
	}
}
