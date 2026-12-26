// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64AudioResampler.h"
#include "N64/N64Platform.h"
#include <cmath>

double N64AudioResampler::LowPass::Process(double value)
{
	double output = value * a + z1;
	z1 = value * (2 * a) + z2 - b1 * output;
	z2 = value * a - b2 * output;
	return output;
}

void N64AudioResampler::SetSampleRate(uint32_t rate)
{
	constexpr double pi = 3.14159265358979323846;
	_phase = 0;
	_ratio = static_cast<double>(rate) / N64Frame::AudioRate;
	for(auto& channel : _channels) {
		channel = {};
		if(_ratio < 2) {
			continue;
		}
		// Sixth-order Butterworth, with a 2 kHz guard below output Nyquist.
		double k = std::tan(pi * (N64Frame::AudioRate / 2.0 - 2000.0) / rate);
		for(int i = 0; i < 3; i++) {
			double q = -0.5 / std::cos(pi * (i + 6.5) / 6);
			double scale = 1 / (1 + k / q + k * k);
			auto& filter = channel.filters[i];
			filter.a = k * k * scale;
			filter.b1 = 2 * (k * k - 1) * scale;
			filter.b2 = (1 - k / q + k * k) * scale;
		}
	}
}

void N64AudioResampler::Channel::Push(int16_t sample, bool filter)
{
	double value = sample / 32768.0 + 1e-25;
	if(filter) {
		for(auto& stage : filters) {
			value = stage.Process(value);
		}
	}
	for(int i = 0; i < 3; i++) {
		history[i] = history[i + 1];
	}
	history[3] = value;
}

int16_t N64AudioResampler::Channel::Interpolate(double phase) const
{
	double a = history[3] - history[2] - history[0] + history[1];
	double b = history[0] - history[1] - a;
	double c = history[2] - history[0];
	double value = a * phase * phase * phase + b * phase * phase + c * phase + history[1];
	return static_cast<int16_t>(std::clamp(value * 32768.0, -32768.0, 32767.0));
}

void N64AudioResampler::PushSample(int16_t left, int16_t right)
{
	_channels[0].Push(left, _ratio >= 2);
	_channels[1].Push(right, _ratio >= 2);
	while(_phase <= 1.0) {
		for(const auto& channel : _channels) {
			Samples.push_back(channel.Interpolate(_phase));
		}
		_phase += _ratio;
	}
	_phase -= 1.0;
}
