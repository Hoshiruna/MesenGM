#include "pch.h"
#include "Pc98/Pc98ControlManager.h"
#include "Pc98/Pc98Machine.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/KeyManager.h"

#include "Shared/BaseControlDevice.h"
#include "Utilities/Serializer.h"

namespace
{
	// One input packet per poll, including relative mouse movement, for rewind playback.
	class Pc98Input final : public BaseControlDevice
	{
	private:
		Pc98Machine& _machine;
		std::array<uint16_t, 128> _mapping = {};
		uint16_t _numEnter = 0;
		uint16_t _rightShift = 0;
		uint16_t _rightCtrl = 0;
		uint16_t _rightAlt = 0;
		std::array<uint8_t, 16> _previous = {};

	public:
		Pc98Input(Emulator* emu, uint8_t port, Pc98Machine& machine) : BaseControlDevice(emu, ControllerType::Pc98Input, port), _machine(machine)
		{
			auto row = [&](size_t first, std::initializer_list<const char*> names) {
				for(auto name : names) {
					_mapping[first++] = KeyManager::GetKeyCode(name);
				}
			};
			row(0x00, { "Esc", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "\\", "Backspace", "Tab" });
			row(0x10, { "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]", "Enter" });
			row(0x1D, { "A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'", "`" });
			row(0x29, { "Z", "X", "C", "V", "B", "N", "M", ",", ".", "/" });
			row(0x34, { "Space", "F11", "Page Down", "Page Up", "Insert", "Delete", "Up Arrow", "Left Arrow", "Right Arrow", "Down Arrow", "Home", "End" });
			row(0x40, { "Numpad -", "Numpad /", "Numpad 7", "Numpad 8", "Numpad 9", "Numpad *", "Numpad 4", "Numpad 5", "Numpad 6", "Numpad +" });
			row(0x4A, { "Numpad 1", "Numpad 2", "Numpad 3" });
			row(0x4E, { "Numpad 0" });
			row(0x50, { "Numpad ." });
			row(0x60, { "F12", "Print Screen", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10" });
			row(0x70, { "Left Shift", "Caps Lock", "Scroll Lock", "Left Alt", "Left Ctrl" });
			_numEnter = KeyManager::GetKeyCode("Numpad Enter");
			_rightShift = KeyManager::GetKeyCode("Right Shift");
			_rightCtrl = KeyManager::GetKeyCode("Right Ctrl");
			_rightAlt = KeyManager::GetKeyCode("Right Alt");
		}

		void InternalSetStateFromInput() override
		{
			_state.State.assign(22, 0);
			const auto config = _machine.GetInputConfig();
			auto down = [](uint16_t key) { return key && KeyManager::IsKeyPressed(key); };
			for(size_t scan = 0; scan < _mapping.size(); scan++) {
				bool pressed = config.Keyboard && (down(_mapping[scan]) || (scan == 0x1C && down(_numEnter)) || (scan == 0x70 && down(_rightShift)) || (scan == 0x73 && down(_rightAlt)) || (scan == 0x74 && down(_rightCtrl)));
				if(pressed) {
					_state.State[scan / 8] |= 1U << (scan % 8);
				}
			}

			uint8_t buttons = 0xFF;
			constexpr uint8_t bits[] = { 1, 2, 4, 8, 0x40, 0x80 };
			for(size_t i = 0; i < 6; i++) {
				if(down(config.JoyKeys[i])) {
					buttons &= ~bits[i];
				}
			}
			MouseMovement movement = {};
			if(config.Mouse && _emu->GetFrameCount() > 0) {
				movement = KeyManager::GetMouseMovement(_emu, std::min(9U, config.MouseSensitivity));
			}
			_state.State[16] = buttons;
			_state.State[17] = config.Mouse ? (KeyManager::IsMouseButtonPressed(MouseButton::LeftButton) ? 1 : 0) |
					(KeyManager::IsMouseButtonPressed(MouseButton::RightButton) ? 2 : 0) :
														 0;
			memcpy(&_state.State[18], &movement.dx, 2);
			memcpy(&_state.State[20], &movement.dy, 2);
		}

		void OnAfterSetState() override
		{
			const auto& data = _state.State;
			if(data.size() != 22) {
				return;
			}
			for(uint8_t i = 0; i < 16; i++) {
				uint8_t changed = data[i] ^ _previous[i];
				for(uint8_t bit = 0; changed && bit < 8; bit++) {
					if(changed & (1 << bit)) {
						_machine.SetKey(static_cast<uint8_t>(i * 8 + bit), (data[i] & (1 << bit)) != 0);
					}
				}
				_previous[i] = data[i];
			}
			MouseMovement movement;
			memcpy(&movement.dx, &data[18], 2);
			memcpy(&movement.dy, &data[20], 2);
			_machine.SetPointer(movement.dx, movement.dy, (data[17] & 1) != 0, (data[17] & 2) != 0, data[16]);
		}

		std::array<uint8_t, 16>& PreviousKeys() { return _previous; }
		void Serialize(Serializer& s) override { s.StreamArray(_previous.data(), 16, "keys"); }
		uint8_t ReadRam(uint16_t) override { return 0; }
		void WriteRam(uint16_t, uint8_t) override {}
	};
}

Pc98ControlManager::Pc98ControlManager(Emulator* emu, Pc98Machine& machine) : BaseControlManager(emu, CpuType::I386), _machine(machine)
{
	UpdateControlDevices();
}

bool Pc98ControlManager::IsKeyboardConnected()
{
	return _machine.GetInputConfig().Keyboard != 0;
}

shared_ptr<BaseControlDevice> Pc98ControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	return type == ControllerType::Pc98Input ? std::make_shared<Pc98Input>(_emu, port, _machine) : nullptr;
}

void Pc98ControlManager::UpdateControlDevices()
{
	auto lock = _deviceLock.AcquireSafe();
	ClearDevices();
	RegisterControlDevice(CreateControllerDevice(ControllerType::Pc98Input, 0));
}

void Pc98ControlManager::UpdateInputState()
{
	BaseControlManager::UpdateInputState();
	SetInputReadFlag();
}

void Pc98ControlManager::Reset(bool)
{
	// The hardware keyboard queue was reset. Poll held keys again.
	static_cast<Pc98Input*>(_controlDevices.back().get())->PreviousKeys().fill(0);
}

void Pc98ControlState::Serialize(Serializer& s)
{
	s.Stream(PollCounter, "pollCounter");
	s.StreamArray(Keys.data(), static_cast<uint32_t>(Keys.size()), "input.keys");
}

Pc98ControlState Pc98ControlManager::GetState() const
{
	Pc98ControlState state;
	state.PollCounter = _pollCounter;
	state.Keys = static_cast<Pc98Input*>(_controlDevices.back().get())->PreviousKeys();
	return state;
}

void Pc98ControlManager::SetState(const Pc98ControlState& state)
{
	_pollCounter = state.PollCounter;
	static_cast<Pc98Input*>(_controlDevices.back().get())->PreviousKeys() = state.Keys;
}

void Pc98ControlManager::Serialize(Serializer& s)
{
	auto state = GetState();
	state.Serialize(s);
	if(!s.IsSaving() && !s.HasError()) {
		SetState(state);
	}
}
