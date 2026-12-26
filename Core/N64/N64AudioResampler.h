// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64AudioInterface.h"
#include <vector>

// The stereo channels share one phase so an AI rate change cannot skew them.
class N64AudioResampler final : public N64AudioSink
{
private:
	struct LowPass
	{
		double a = 0, b1 = 0, b2 = 0;
		double z1 = 0, z2 = 0;
		double Process(double value);
	};
	struct Channel
	{
		double history[4] = {};
		LowPass filters[3];
		void Push(int16_t sample, bool filter);
		int16_t Interpolate(double phase) const;
	};
	Channel _channels[2];
	double _ratio = 1;
	double _phase = 0;

public:
	std::vector<int16_t> Samples;
	void SetSampleRate(uint32_t rate) override;
	void PushSample(int16_t left, int16_t right) override;
};
