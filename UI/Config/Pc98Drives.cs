using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System;
using System.IO;
using System.Linq;

namespace Mesen.Config;

public partial class Pc98Drives : ObservableObject
{
	[ObservableProperty] public partial string HardDisk { get; set; } = "";
	[ObservableProperty] public partial string Floppy1 { get; set; } = "";
	[ObservableProperty] public partial string Floppy2 { get; set; } = "";
	[ObservableProperty] public partial string Cd { get; set; } = "";
	[ObservableProperty] public partial bool Protect1 { get; set; } = true;
	[ObservableProperty] public partial bool Protect2 { get; set; } = true;
	public uint WriteProtect => (Protect1 ? 1u : 0u) | (Protect2 ? 2u : 0u);

	public static string[] IdeFormats => ["hdi", "nhd", "thd"];
	public static string[] ScsiFormats => ["hdd"];

	public static string[] GetFormats(int drive) => drive switch {
		2 => ["iso", "cue", "ccd", "mds", "nrg"],
		3 => [.. IdeFormats, .. ScsiFormats],
		_ => ["d88", "d98", "fdi", "hdm", "2hd", "xdf", "nfd"]
	};

	public static readonly string[] BootFormats = [.. GetFormats(3), .. GetFormats(0)];

	public static bool IsBootImage(string path) =>
		BootFormats.Contains(Path.GetExtension(path).TrimStart('.'), StringComparer.OrdinalIgnoreCase);

	public void SetDisk(int slot, string path)
	{
		switch(slot) {
			case 0: Floppy1 = path; break;
			case 1: Floppy2 = path; break;
			case 2: Cd = path; break;
			case 3: HardDisk = path; break;
		}
	}

	public static Pc98Drives FromMachine()
	{
		var first = EmuApi.GetPc98Drive(0);
		var second = EmuApi.GetPc98Drive(1);
		return new Pc98Drives {
			HardDisk = EmuApi.GetPc98Drive(3).Path,
			Cd = EmuApi.GetPc98Drive(2).Path,
			Floppy1 = first.Path,
			Floppy2 = second.Path,
			Protect1 = first.Mode <= 1,
			Protect2 = second.Mode <= 1
		};
	}
}
