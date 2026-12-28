#pragma once
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"
#include <array>

class Pc98Machine;

struct Pc98ControlState final : ISerializable
{
	uint32_t PollCounter = 0;
	std::array<uint8_t, 16> Keys = {};
	void Serialize(Serializer& s) override;
};

class Pc98ControlManager final : public BaseControlManager
{
private:
	Pc98Machine& _machine;

public:
	Pc98ControlManager(Emulator* emu, Pc98Machine& machine);
	bool IsKeyboardConnected() override;
	void UpdateControlDevices() override;
	void UpdateInputState() override;
	void Reset(bool softReset) override;
	Pc98ControlState GetState() const;
	void SetState(const Pc98ControlState& state);
	void Serialize(Serializer& s) override;
	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
};
