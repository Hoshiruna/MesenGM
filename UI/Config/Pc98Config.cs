using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public partial class Pc98Config : BaseConfig<Pc98Config>
{
	[ObservableProperty] public partial int Model { get; set; }
	[ObservableProperty] public partial UInt32 Multiplier { get; set; } = 16;
	[ObservableProperty] public partial UInt32 Memory { get; set; } = 32;
	[ObservableProperty] public partial int SoundBoard { get; set; } = 2;
	[ObservableProperty] public partial bool BaseClock20 { get; set; }
	[ObservableProperty] public partial bool WriteProtect { get; set; } = true;
	[ObservableProperty] public partial bool DiskOverlay { get; set; } = true;
	[ObservableProperty] public partial bool Keyboard { get; set; } = true;
	[ObservableProperty] public partial bool Mouse { get; set; } = true;
	[ObservableProperty] public partial bool ShowStatusBar { get; set; } = true;
	[ObservableProperty] public partial UInt32 MouseSensitivity { get; set; } = 5;
	[ObservableProperty] public partial bool Midi { get; set; }
	[ObservableProperty] public partial KeyMapping Joystick { get; set; } = new();
	[ObservableProperty] public partial Pc98Drives Drives { get; set; } = new();

	// Keep using the original disk overlays and save slots after upgrading.
	public Guid? LegacyStorageId { get; set; }

	public void InitializeDefaults()
	{
		Joystick.Up = InputApi.GetKeyCode("Pad1 Up");
		Joystick.Down = InputApi.GetKeyCode("Pad1 Down");
		Joystick.Left = InputApi.GetKeyCode("Pad1 Left");
		Joystick.Right = InputApi.GetKeyCode("Pad1 Right");
		Joystick.A = InputApi.GetKeyCode("Pad1 A");
		Joystick.B = InputApi.GetKeyCode("Pad1 B");
	}

	public void ApplyConfig()
	{
		ConfigApi.SetPc98Config(ToInterop(), LegacyStorageId?.ToString("N") ?? "");
	}

	private InteropPc98Config ToInterop()
	{
		return new InteropPc98Config {
			Model = (uint)Model,
			Multiplier = Multiplier,
			Memory = Memory,
			SoundBoard = SoundBoard switch { 0 => 0U, 1 => 2U, 3 => 0x14U, 4 => 0x20U, _ => 4U },
			BaseClock20 = BaseClock20 ? 1U : 0U,
			WriteProtect = WriteProtect ? 1U : 0U,
			DiskOverlay = DiskOverlay ? 1U : 0U,
			Keyboard = Keyboard ? 1U : 0U,
			Mouse = Mouse ? 1U : 0U,
			MouseSensitivity = MouseSensitivity,
			Midi = Midi ? 1U : 0U,
			Up = Joystick.Up,
			Down = Joystick.Down,
			Left = Joystick.Left,
			Right = Joystick.Right,
			A = Joystick.A,
			B = Joystick.B
		};
	}
}

[StructLayout(LayoutKind.Sequential)]
public struct InteropPc98Config
{
	public UInt32 Model, Multiplier, Memory, SoundBoard, BaseClock20;
	public UInt32 WriteProtect, DiskOverlay, Keyboard, Mouse, MouseSensitivity, Midi;
	public UInt16 Up, Down, Left, Right, A, B;
}
