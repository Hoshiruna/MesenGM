using Avalonia.Controls;
using Mesen.Config;
using Mesen.Utilities;

namespace Mesen.ViewModels;

public class Pc98ConfigViewModel : DisposableViewModel
{
	public Pc98Config Config { get; }
	public bool CanImportDrives => !Design.IsDesignMode && MainWindowViewModel.Instance.IsPc98;
	public Pc98Config OriginalConfig { get; }

	public Pc98ConfigViewModel()
	{
		Config = ConfigManager.Config.Pc98;
		OriginalConfig = Config.Clone();
		if(!Design.IsDesignMode) {
			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (_, _) => Config.ApplyConfig()));
		}
	}
}
