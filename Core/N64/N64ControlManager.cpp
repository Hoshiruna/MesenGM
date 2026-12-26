#include "pch.h"
#include "N64/N64ControlManager.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/KeyManager.h"

namespace
{
	// CustomKeys follows N64Input::Button, then the four stick directions.
	enum StickDirection : uint8_t
	{
		StickUp,
		StickDown,
		StickLeft,
		StickRight,
		StickCount
	};

	struct StickBinding
	{
		uint16_t Key = 0;
		uint16_t Axis = 0;
		int Sign = 1;

		explicit StickBinding(uint16_t key = 0) : Key(key)
		{
			// The key picker returns a direction. Recover the physical axis so
			// partial deflection still works after remapping a stick.
			string name = KeyManager::GetKeyName(key);
			size_t space = name.rfind(' ');
			if(space == string::npos) {
				return;
			}
			string direction = name.substr(space + 1);
			if(name.compare(0, 3, "Pad") == 0 && (name.find(" LT ") != string::npos || name.find(" RT ") != string::npos)) {
				Sign = direction == "Left" || direction == "Down" ? -1 : 1;
				Axis = KeyManager::GetKeyCode(name.substr(0, space + 1) + (direction == "Left" || direction == "Right" ? "X" : "Y"));
			} else if(name.compare(0, 3, "Joy") == 0 && (name.back() == '+' || name.back() == '-')) {
				// DirectInput reports up as negative Y.
				Sign = (direction[0] == 'X') == (name.back() == '+') ? 1 : -1;
				Axis = KeyManager::GetKeyCode(name.substr(0, name.size() - 1));
			}
		}

		int Read() const
		{
			if(Axis) {
				return std::clamp(Sign * KeyManager::GetAxisPosition(Axis).value_or(0), 0, 32767);
			}
			return KeyManager::IsKeyPressed(Key) ? 32767 : 0;
		}
	};

	KeyMappingSet DefaultMappings()
	{
		// Standalone core clients can load a game without the settings UI.
		const char* keyboard[] = { "K", "J", "Space", "Enter", "Up Arrow", "Down Arrow", "Left Arrow", "Right Arrow", "Q", "E", "I", "M", "U", "O", "W", "S", "A", "D" };
		const char* pad[] = { "A", "X", "L2", "Start", "Up", "Down", "Left", "Right", "L1", "R1", "RT Up", "RT Down", "RT Left", "RT Right", "LT Up", "LT Down", "LT Left", "LT Right" };
		KeyMappingSet keys;
		for(size_t i = 0; i < std::size(keyboard); i++) {
			keys.Mapping1.CustomKeys[i] = KeyManager::GetKeyCode(keyboard[i]);
			keys.Mapping2.CustomKeys[i] = KeyManager::GetKeyCode(string("Pad1 ") + pad[i]);
		}
		return keys;
	}

	class N64Controller final : public BaseControlDevice
	{
	private:
		vector<std::array<StickBinding, StickCount>> _sticks;

		bool HasCoordinates() override { return true; }
		string GetKeyNames() override { return "ABZSUDLRlrud<>"; }

		int16_t ReadAxis(StickDirection negative, StickDirection positive) const
		{
			int result = 0;
			for(const auto& stick : _sticks) {
				int value = stick[positive].Read() - stick[negative].Read();
				if(std::abs(value) > std::abs(result)) {
					result = value;
				}
			}
			return static_cast<int16_t>(result);
		}

		void InternalSetStateFromInput() override
		{
			for(const auto& keys : _keyMappings) {
				for(uint8_t i = 0; i < N64Input::Count; i++) {
					SetPressedState(i, keys.CustomKeys[i]);
				}
			}
			SetCoordinates({ ReadAxis(StickLeft, StickRight), ReadAxis(StickDown, StickUp) });
		}

	public:
		N64Controller(Emulator* emu, const ControllerConfig& port)
			: BaseControlDevice(emu, ControllerType::N64Controller, 0, port.Type == ControllerType::N64Controller ? port.Keys : DefaultMappings())
		{
			for(const auto& keys : _keyMappings) {
				auto& stick = _sticks.emplace_back();
				for(size_t i = 0; i < stick.size(); i++) {
					stick[i] = StickBinding(keys.CustomKeys[N64Input::Count + i]);
				}
			}
		}

		uint8_t ReadRam(uint16_t) override { return 0; }
		void WriteRam(uint16_t, uint8_t) override {}
	};
}

N64ControlManager::N64ControlManager(Emulator* emu) : BaseControlManager(emu, CpuType::Vr4300)
{
	UpdateControlDevices();
}

void N64ControlManager::ApplyConfig(const shared_ptr<const N64Config>& config)
{
	if(_config != config) {
		UpdateControlDevices();
	}
}

void N64ControlManager::UpdateControlDevices()
{
	auto lock = _deviceLock.AcquireSafe();
	_config = _emu->GetSettings()->GetN64Config();
	ClearDevices();
	RegisterControlDevice(CreateControllerDevice(ControllerType::N64Controller, 0));
}

shared_ptr<BaseControlDevice> N64ControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	if(type == ControllerType::N64Controller && port == 0) {
		return std::make_shared<N64Controller>(_emu, _config->Port1);
	}
	return {};
}

N64Input N64ControlManager::GetInput()
{
	N64Input input;
	if(auto pad = GetControlDevice(0)) {
		auto stick = pad->GetCoordinates();
		input.X = stick.X;
		input.Y = stick.Y;
		for(uint8_t i = 0; i < input.Buttons.size(); i++) {
			input.Buttons[i] = pad->IsPressed(i);
		}
	}
	return input;
}
