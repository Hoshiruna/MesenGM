using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Config;

public class N64ControllerConfig : ControllerConfig
{
	public new N64KeyMapping Mapping1 { get => (N64KeyMapping)_mapping1; set => _mapping1 = value; }
	public new N64KeyMapping Mapping2 { get => (N64KeyMapping)_mapping2; set => _mapping2 = value; }
	public new N64KeyMapping Mapping3 { get => (N64KeyMapping)_mapping3; set => _mapping3 = value; }
	public new N64KeyMapping Mapping4 { get => (N64KeyMapping)_mapping4; set => _mapping4 = value; }

	public N64ControllerConfig()
	{
		Type = ControllerType.N64Controller;
		_mapping1 = new N64KeyMapping();
		_mapping2 = new N64KeyMapping();
		_mapping3 = new N64KeyMapping();
		_mapping4 = new N64KeyMapping();
	}
}

// Matches N64Input::Button followed by the stick directions in N64ControlManager.
public enum N64Button
{
	A, B, Z, Start, Up, Down, Left, Right, L, R, CUp, CDown, CLeft, CRight,
	StickUp, StickDown, StickLeft, StickRight
}

public class N64KeyMapping : KeyMapping
{
	private static readonly N64Button[] ButtonOrder = {
		N64Button.A, N64Button.B,
		N64Button.Z, N64Button.Start,
		N64Button.L, N64Button.R,
		N64Button.CUp, N64Button.CDown,
		N64Button.CLeft, N64Button.CRight,
		N64Button.Up, N64Button.StickUp,
		N64Button.Down, N64Button.StickDown,
		N64Button.Left, N64Button.StickLeft,
		N64Button.Right, N64Button.StickRight
	};
	private ushort[] _keys = new ushort[ButtonOrder.Length];

	public ushort[] Keys
	{
		get => _keys;
		set
		{
			_keys = new ushort[ButtonOrder.Length];
			if(value != null) {
				Array.Copy(value, _keys, Math.Min(value.Length, _keys.Length));
			}
		}
	}

	protected override ushort[] GetCustomButtons(ControllerType type) => Keys;

	public override List<CustomKeyMapping> ToCustomKeys(ControllerType type, int mappingIndex)
	{
		return ButtonOrder.Select(button => new CustomKeyMapping(ResourceHelper.GetEnumText(button), Keys, (int)button)).ToList();
	}

	public override void ClearKeys(ControllerType type) => Array.Clear(Keys);

	public override void SetDefaultKeys(ControllerType type, KeyPresetType? preset = null)
	{
		string[] keys;
		string prefix = "";
		switch(preset) {
			case KeyPresetType.XboxP1:
			case KeyPresetType.XboxP2:
				prefix = preset == KeyPresetType.XboxP1 ? "Pad1 " : "Pad2 ";
				keys = new[] {
					"A", "X", "L2", "Start", "Up", "Down", "Left", "Right", "L1", "R1",
					"RT Up", "RT Down", "RT Left", "RT Right", "LT Up", "LT Down", "LT Left", "LT Right"
				};
				break;

			case KeyPresetType.Ps4P1:
			case KeyPresetType.Ps4P2:
				prefix = preset == KeyPresetType.Ps4P1 ? "Joy1 " : "Joy2 ";
				keys = new[] {
					"But2", "But1", "But7", "But10", "DPad Up", "DPad Down", "DPad Left", "DPad Right", "But5", "But6",
					"Y2+", "Y2-", "X2-", "X2+", "Y+", "Y-", "X-", "X+"
				};
				break;

			default:
				keys = new[] {
					"K", "J", "Space", "Enter", "Up Arrow", "Down Arrow", "Left Arrow", "Right Arrow", "Q", "E",
					"I", "M", "U", "O", "W", "S", "A", "D"
				};
				if(preset == KeyPresetType.ArrowKeys) {
					for(int i = 0; i < 4; i++) {
						int pad = (int)N64Button.Up + i;
						int stick = (int)N64Button.StickUp + i;
						(keys[pad], keys[stick]) = (keys[stick], keys[pad]);
					}
				}
				break;
		}
		Keys = keys.Select(key => InputApi.GetKeyCode(prefix + key)).ToArray();
	}
}
