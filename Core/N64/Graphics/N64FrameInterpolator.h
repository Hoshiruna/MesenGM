#pragma once
#include <cstdint>
#include <vector>

struct N64Video;

class N64FrameInterpolator final
{
public:
	void Reset();
	void Process(N64Video& video, uint32_t origin);

private:
	struct Motion
	{
		int X = 0;
		int Y = 0;
		bool Reliable = false;
	};

	uint32_t _origin = 0;
	int _fields = 0;
	int _period = 1;
	std::vector<uint32_t> _previous;
	std::vector<uint32_t> _current;
	std::vector<uint8_t> _previousLuma;
	std::vector<uint8_t> _currentLuma;
	std::vector<Motion> _motion;

	Motion MatchBlock(int x, int y, int height) const;
	bool EstimateMotion(int scale, int height);
	void Render(N64Video& video, int scale) const;
};
