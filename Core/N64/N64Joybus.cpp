// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Joybus.h"
#include <cmath>

namespace
{
	// The gate is octagonal. Its radius is 85 on an axis and 69 on each
	// component of a diagonal. Apply the axial dead zone before clipping.
	void ScaleStick(double& x, double& y)
	{
		constexpr double axis = 85.0;
		constexpr double diagonal = 69.0;
		constexpr double dead = 7.0;
		const double radius = std::sqrt(2.0) * (diagonal / axis * (axis - dead) + dead);
		x *= radius / 32767.0;
		y *= radius / 32767.0;
		double length = std::sqrt(x * x + y * y);
		if(length <= radius) {
			auto scale = [=](double value) {
				double magnitude = std::max(0.0, std::abs(value) - dead);
				return std::copysign(magnitude * axis / (axis - dead), value);
			};
			x = scale(x);
			y = scale(y);
		} else {
			x *= radius / length;
			y *= radius / length;
		}

		double major = std::max(std::abs(x), std::abs(y));
		double minor = std::min(std::abs(x), std::abs(y));
		double edge = major + minor * (axis - diagonal) / diagonal;
		if(edge > axis) {
			x *= axis / edge;
			y *= axis / edge;
		}
	}

	uint8_t AxisByte(double value)
	{
		return static_cast<uint8_t>(static_cast<int>(value + std::copysign(1e-9, value)));
	}
}

uint32_t N64Joybus::ReadController()
{
	_polled = true;
	const auto& b = _input.Buttons;
	uint32_t data = 0;
	for(uint32_t i = 0; i < 4; i++) {
		if(b[i]) {
			data |= 1u << (31 - i);
		}
	}
	if(b[N64Input::Up] != b[N64Input::Down]) {
		data |= b[N64Input::Up] ? 0x08000000 : 0x04000000;
	}
	if(b[N64Input::Left] != b[N64Input::Right]) {
		data |= b[N64Input::Left] ? 0x02000000 : 0x01000000;
	}
	for(uint32_t i = N64Input::L; i < N64Input::Count; i++) {
		if(b[i]) {
			data |= 1u << (21 - (i - N64Input::L));
		}
	}
	if(b[N64Input::L] && b[N64Input::R] && b[N64Input::Start]) {
		return (data & ~0x10000000u) | 0x00800000;
	}
	double x = _input.X;
	double y = std::max<int>(_input.Y, -32767);
	ScaleStick(x, y);
	return data | (uint32_t(AxisByte(x)) << 8) | AxisByte(y);
}

uint32_t N64Joybus::Parse(const Ram& ram, std::array<Channel, 5>* channels) const
{
	uint32_t cycles = 13600;
	uint32_t channel = 0;
	uint32_t offset = 0;
	while(channel < 5 && offset < ram.size()) {
		uint8_t start = static_cast<uint8_t>(offset);
		uint8_t send = ram[offset++];
		if(!send || send >= 0xFD) {
			cycles += 1420;
			if(send == 0xFE) {
				break;
			}
			// The unexpanded controller has no accessory state to reset on 0xFD.
			if(send != 0xFF) {
				channel++;
			}
			continue;
		}
		if(offset == ram.size()) {
			break;
		}
		uint8_t receive = ram[offset++] & 0x3F;
		offset += (send & 0x3F) + receive;
		cycles += channel == 4 ? 20000 : (channel == 0 ? 22000 : 18000);
		if(channels && offset < ram.size()) {
			(*channels)[channel] = { start, false };
		}
		channel++;
	}
	return cycles;
}

void N64Joybus::Configure(const Ram& ram)
{
	_channels = {};
	Parse(ram, &_channels);
}

void N64Joybus::Run(Ram& ram, N64CartridgeMemory& cartridge)
{
	for(int channel = 4; channel >= 0; channel--) {
		uint32_t offset = _channels[channel].Offset;
		if(_channels[channel].Skip || (ram[offset] & 0xC0)) {
			continue;
		}
		uint32_t send = ram[offset];
		uint32_t receive = ram[offset + 1] & 0x3F;
		uint32_t end = offset + 2 + send + receive;
		// The CPU can rewrite length bytes after the packet table was parsed.
		if(!send || end >= ram.size()) {
			ram[offset + 1] = static_cast<uint8_t>(receive | 0x80);
			continue;
		}
		const uint8_t* request = &ram[offset + 2];
		std::array<uint8_t, 64> response = {};
		bool valid = false;
		bool overrun = false;
		if(channel == 0) {
			switch(request[0]) {
				case 0:
				case 0xFF:
					response[0] = 5;
					response[2] = 2;
					valid = true;
					break;
				case 1: {
					uint32_t data = ReadController();
					for(int i = 0; i < 4; i++) {
						response[i] = static_cast<uint8_t>(data >> (24 - i * 8));
					}
					valid = true;
					overrun = receive > 4;
					break;
				}
			}
		} else if(channel == 4) {
			valid = cartridge.EepromCommand(request, send, response.data(), receive);
		}
		if(!valid || overrun) {
			ram[offset + 1] = static_cast<uint8_t>(receive | (valid ? 0x40 : 0x80));
		}
		if(valid) {
			std::copy_n(response.begin(), receive, ram.begin() + offset + 2 + send);
		}
	}
}
