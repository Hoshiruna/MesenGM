#pragma once
#include "pch.h"
#include "N64/N64Input.h"
#include "Shared/BaseControlManager.h"

struct N64Config;

class N64ControlManager final : public BaseControlManager
{
private:
	shared_ptr<const N64Config> _config;

public:
	explicit N64ControlManager(Emulator* emu);
	void UpdateControlDevices() override;
	void ApplyConfig(const shared_ptr<const N64Config>& config);
	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	N64Input GetInput();
};
