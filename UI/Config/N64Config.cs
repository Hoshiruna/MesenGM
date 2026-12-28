using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.Utilities;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public enum N64ResolutionScale : uint
{
	Native = 1,
	Double = 2,
	Quadruple = 4,
	Octuple = 8
}

public partial class N64Config : BaseConfig<N64Config>
{
	[ObservableProperty] public partial N64ControllerConfig Port1 { get; set; } = new();
	[ObservableProperty] public partial N64ResolutionScale ResolutionScale { get; set; } = N64ResolutionScale.Native;
	[ObservableProperty] public partial bool AntiAliasing { get; set; } = true;
	[ObservableProperty] public partial bool Bilinear { get; set; } = true;
	[ObservableProperty] public partial bool Divot { get; set; } = true;
	[ObservableProperty] public partial bool DitherFilter { get; set; } = true;

	[ObservableProperty]
	public partial bool FrameInterpolation { get; set; }

	internal void InitializeDefaults()
	{
		// Keep both input devices available when upgrading from fixed N64 controls.
		Port1.InitDefaults<N64KeyMapping>(DefaultKeyMappingType.WasdKeys | DefaultKeyMappingType.Xbox, ControllerType.N64Controller);
	}

	public void ApplyConfig()
	{
		if(FolderHelper.SupportsN64) {
			ConfigApi.SetN64Config(new InteropN64Config {
				Port1 = Port1.ToInterop(ControllerType.N64Controller),
				ResolutionScale = ResolutionScale,
				AntiAliasing = AntiAliasing,
				Bilinear = Bilinear,
				Divot = Divot,
				DitherFilter = DitherFilter,
				FrameInterpolation = FrameInterpolation
			});
		}
	}
}

[StructLayout(LayoutKind.Sequential)]
public struct InteropN64Config
{
	public InteropControllerConfig Port1;
	public N64ResolutionScale ResolutionScale;
	[MarshalAs(UnmanagedType.I1)] public bool AntiAliasing;
	[MarshalAs(UnmanagedType.I1)] public bool Bilinear;
	[MarshalAs(UnmanagedType.I1)] public bool Divot;
	[MarshalAs(UnmanagedType.I1)] public bool DitherFilter;

	[MarshalAs(UnmanagedType.I1)]
	public bool FrameInterpolation;
}
