using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using System;

namespace Mesen.ViewModels;

public enum N64ConfigTab
{
	Input,
	Video
}

public partial class N64ConfigViewModel : DisposableViewModel
{
	public N64Config Config { get; }
	public N64Config OriginalConfig { get; }
	[ObservableProperty] public partial N64ConfigTab SelectedTab { get; set; }

	public Enum[] AvailableControllerTypes { get; } = new Enum[] { ControllerType.N64Controller };

	public void ApplyVideoPreset(N64ResolutionScale scale)
	{
		bool native = scale == N64ResolutionScale.Native;
		Config.ResolutionScale = scale;
		Config.AntiAliasing = native;
		Config.Bilinear = native;
		Config.Divot = native;
		Config.DitherFilter = true;
	}

	public N64ConfigViewModel()
	{
		Config = ConfigManager.Config.N64;
		OriginalConfig = Config.Clone();
		if(!Design.IsDesignMode) {
			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (_, _) => Config.ApplyConfig()));
		}
	}
}
