using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Controls.Platform;
using Avalonia.Markup.Xaml;
using Avalonia.Styling;
using Avalonia.Threading;
using Mesen.Config;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.Utilities;
using Mesen.ViewModels;
using Mesen.Windows;
using System;
using System.IO;
using System.Reflection;

namespace Mesen
{
	public enum StartupMode
	{
		Console,
		Pc98
	}

	public class App : Application
	{
		public static bool ShowConfigWindow { get; set; }
		public static StartupMode Mode { get; private set; }
		public static bool IsPc98Mode => Mode == StartupMode.Pc98;

		public override void Initialize()
		{
			if(Design.IsDesignMode || ShowConfigWindow) {
				RequestedThemeVariant = ThemeVariant.Light;
			} else {
				RequestedThemeVariant = ConfigManager.Config.Preferences.Theme == MesenTheme.Dark ? ThemeVariant.Dark : ThemeVariant.Light;
			}

			Dispatcher.UIThread.UnhandledException += (s, e) => {
				MesenMsgBox.ShowException(e.Exception);
				e.Handled = true;
			};

#if DEBUG
			this.AttachDeveloperTools();
#endif
			AvaloniaXamlLoader.Load(this);
			ResourceHelper.LoadResources();
		}

		public override void OnFrameworkInitializationCompleted()
		{
			if(ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop) {
				if(ShowConfigWindow) {
					new PreferencesConfig().InitializeFontDefaults();
					desktop.MainWindow = new SetupWizardWindow();
				} else {
					InitializeFonts();

					//Test if the core can be loaded, and display an error message popup if not
					try {
						EmuApi.TestDll();
					} catch(Exception ex) {
						bool sdlMissing = ex.Message.Contains("SDL2", StringComparison.InvariantCultureIgnoreCase);

						string errorMessage;
						if(sdlMissing) {
							errorMessage = ResourceHelper.GetMessage("UnableToStartMissingSdl", ex.Message);
						} else {
							errorMessage = ResourceHelper.GetMessage("UnableToStartMissingDependencies", ex.Message + Environment.NewLine + ex.StackTrace);
						}
						MessageBox.Show(null, errorMessage, "MesenGM", MessageBoxButtons.OK, MessageBoxIcon.Error, out MessageBox msgbox);
						desktop.MainWindow = msgbox;
						base.OnFrameworkInitializationCompleted();
						return;
					}

					ConfigManager.Config.MigrateData();

					if(Program.InitialMode is StartupMode mode) {
						desktop.MainWindow = CreateMainWindow(mode);
					} else {
						desktop.MainWindow = CreateModeChooser(desktop);
					}
				}
			}
			base.OnFrameworkInitializationCompleted();
		}

		private static void InitializeFonts()
		{
			ConfigManager.Config.InitializeFontDefaults();
			ConfigManager.Config.Preferences.ApplyFontOptions();
			ConfigManager.Config.Debug.Fonts.ApplyConfig();
		}

		private static StartupModeWindow CreateModeChooser(IClassicDesktopStyleApplicationLifetime desktop)
		{
			var chooser = new StartupModeWindow();
			chooser.ModeSelected += selected =>
			{
				// Closing the chooser should only exit the app when no mode was selected.
				desktop.MainWindow = null;
				chooser.Close();

				// Let the chooser finish processing the click before starting the emulator.
				Dispatcher.UIThread.Post(() => ShowMainWindow(desktop, selected));
			};
			return chooser;
		}

		private static void ShowMainWindow(IClassicDesktopStyleApplicationLifetime desktop, StartupMode mode)
		{
			try {
				desktop.MainWindow = CreateMainWindow(mode);
				desktop.MainWindow.Show();
			} catch {
				// Give the global error dialog an owner if startup failed after the chooser closed.
				desktop.MainWindow = CreateModeChooser(desktop);
				desktop.MainWindow.Show();
				throw;
			}
		}

		private static MainWindow CreateMainWindow(StartupMode mode)
		{
			Mode = mode;
			try {
				return new MainWindow();
			} catch {
				// Retry with default settings in the same mode.
				Configuration.BackupSettings(ConfigManager.ConfigFile);
				ConfigManager.ResetSettings(false);
				InitializeFonts();
				return new MainWindow();
			}
		}
	}
}
