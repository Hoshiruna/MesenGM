using Avalonia.Controls;
using Mesen.Config;
using Mesen.Localization;
using Mesen.Utilities;
using System.IO;

namespace Mesen.ViewModels;

public class Pc98ConfigViewModel : DisposableViewModel
{
	public Pc98Config Config { get; }
	public Pc98Drives? Drives { get; }
	public bool IsProfile => Drives != null;
	public Pc98Config OriginalConfig { get; }
	public string FirmwarePath => ConfigManager.Pc98FirmwareFolder;

	public string BiosStatus => ResourceHelper.GetViewLabel("Pc98ConfigView",
		IsAvailable("bios.rom", 0x18000) ? "biosFound" : "biosFallback");

	public string FontStatus => ResourceHelper.GetViewLabel("Pc98ConfigView",
		IsAvailable("font.rom", 0x46800) || IsAvailable("FONT.ROM", 0x46800) ||
		IsAvailable("font.bmp", 1) || IsAvailable("FONT.BMP", 1) ? "fontFound" : "fontMissing");

	private bool IsAvailable(string name, long minimumSize)
	{
		try {
			FileInfo file = new(Path.Combine(FirmwarePath, name));
			return file.Exists && file.Length >= minimumSize;
		} catch(IOException) {
			return false;
		} catch(System.UnauthorizedAccessException) {
			return false;
		}
	}

	public Pc98ConfigViewModel() : this(null) { }

	public Pc98ConfigViewModel(Pc98Profile? profile)
	{
		Config = profile?.Settings ?? ConfigManager.Config.Pc98;
		Drives = profile?.Drives;
		OriginalConfig = Config.Clone();
		if(!IsProfile && !Design.IsDesignMode) {
			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (_, _) => Config.ApplyConfig()));
		}
	}
}
