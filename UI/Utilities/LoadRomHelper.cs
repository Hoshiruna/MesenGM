using Avalonia.Controls;
using Avalonia.Threading;
using Mesen.Config;
using Mesen.Config.Shortcuts;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using Mesen.Windows;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace Mesen.Utilities
{
	public static class LoadRomHelper
	{
		public static void ShowModeMismatch()
		{
			string mode = ResourceHelper.GetViewLabel("StartupModeWindow", App.IsPc98Mode ? "pc98" : "console");
			DisplayMessageHelper.DisplayMessage("Error", ResourceHelper.GetMessage("StartupModeMismatch", mode));
		}

		public static async void LoadRom(ResourcePath romPath, ResourcePath? patchPath = null)
		{
			if(!App.IsPc98Mode && FolderHelper.IsArchiveFile(romPath)) {
				ResourcePath? selectedRom = await SelectRomWindow.Show(romPath);
				if(selectedRom == null) {
					return;
				}
				romPath = selectedRom.Value;
			}

			if(Pc98Drives.IsBootImage(romPath.FileName) != App.IsPc98Mode) {
				ShowModeMismatch();
				return;
			}

			if(App.IsPc98Mode) {
				InternalLoadRom(romPath, patchPath);
				return;
			}

			if(patchPath == null && ConfigManager.Config.Preferences.AutoLoadPatches) {
				string[] extensions = new string[3] { ".ips", ".ups", ".bps" };
				foreach(string ext in extensions) {
					string file = Path.Combine(romPath.Folder, Path.GetFileNameWithoutExtension(romPath.FileName)) + ext;
					if(File.Exists(file)) {
						patchPath = file;
						break;
					}
				}
			}

			ConsoleType? forcedConsoleType = null;
			string? rememberedBinFileKey = null;
			if(string.Equals(Path.GetExtension(romPath.FileName), "." + FileDialogHelper.BinExt, StringComparison.OrdinalIgnoreCase)) {
				string configKey = GetBinFileConfigKey(romPath);
				if(ConfigManager.Config.Preferences.RememberedBinFileConsoleTypes.TryGetValue(configKey, out ConsoleType rememberedConsoleType)) {
					forcedConsoleType = rememberedConsoleType;
				} else {
					BinFileConsoleTypeSelection? selection = await SelectBinFileConsoleTypeWindow.Show(romPath);
					if(selection == null) {
						return;
					}

					forcedConsoleType = selection.ConsoleType;
					if(selection.RememberSelection) {
						rememberedBinFileKey = configKey;
					}
				}
			}

			InternalLoadRom(romPath, patchPath, forcedConsoleType, rememberedBinFileKey);
		}

		private static string GetBinFileConfigKey(ResourcePath romPath)
		{
			string path = Path.GetFullPath(romPath.Path);
			if(OperatingSystem.IsWindows()) {
				path = path.ToLowerInvariant();
			}

			if(romPath.Compressed) {
				string innerFile = romPath.InnerFile.Replace('\\', '/');
				if(OperatingSystem.IsWindows()) {
					innerFile = innerFile.ToLowerInvariant();
				}
				return path + "\x1F" + innerFile + "\x1F" + romPath.InnerFileIndex;
			}

			return path;
		}

		private static void InternalLoadRom(ResourcePath romPath, ResourcePath? patchPath, ConsoleType? forcedConsoleType = null, string? rememberedBinFileKey = null)
		{
			//Temporarily hide selection screen to allow displaying error messages
			MainWindowViewModel.Instance.RecentGames.Visible = false;

			Task.Run(() => {
				//Run in another thread to prevent deadlocks etc. when emulator notifications are processed UI-side
				bool loaded = forcedConsoleType.HasValue
					? EmuApi.LoadRomWithConsoleType(romPath, patchPath, forcedConsoleType.Value)
					: EmuApi.LoadRom(romPath, patchPath);
				if(loaded) {
					if(rememberedBinFileKey != null && forcedConsoleType.HasValue) {
						ConfigManager.Config.Preferences.RememberedBinFileConsoleTypes[rememberedBinFileKey] = forcedConsoleType.Value;
					}
					ConfigManager.Config.RecentFiles.AddRecentFile(romPath, patchPath);
					ConfigManager.Config.Save();
				}
				ShowSelectionOnScreenAfterError();
			});
		}

		public static async Task<bool> StartPc98(Pc98Drives drives, Pc98Profile? profile)
		{
			if(!App.IsPc98Mode) {
				return false;
			}

			var recentGames = MainWindowViewModel.Instance.RecentGames;
			bool visible = recentGames.Visible;
			recentGames.Visible = false;
			string id = profile?.Id.ToString("N") ?? "";
			InteropPc98Config config = (profile?.Settings ?? ConfigManager.Config.Pc98).ToInterop();
			bool loaded = await Task.Run(() => EmuApi.Pc98Start(id, config, drives.HardDisk, drives.Floppy1, drives.Floppy2, drives.Cd, drives.WriteProtect));
			if(loaded) {
				MainWindowViewModel.Instance.SetActivePc98Profile(profile);
			} else {
				recentGames.Visible = visible;
			}
			return loaded;
		}

		public static void LoadRecentGame(string filename, bool forceLoadState)
		{
			//Temporarily hide selection screen to allow displaying error messages
			MainWindowViewModel.Instance.RecentGames.Visible = false;

			Task.Run(() => {
				//Run in another thread to prevent deadlocks etc. when emulator notifications are processed UI-side
				if(File.Exists(filename)) {
					EmuApi.LoadRecentGame(filename, !forceLoadState && ConfigManager.Config.Preferences.GameSelectionScreenMode == GameSelectionMode.PowerOn);
				}
				ShowSelectionOnScreenAfterError();
			});
		}

		private static void ShowSelectionOnScreenAfterError()
		{
			if(ConfigManager.Config.Preferences.GameSelectionScreenMode != GameSelectionMode.Disabled) {
				Thread.Sleep(3100);
				if(!EmuApi.IsRunning()) {
					//No game was loaded, show game selection screen again after ~3 seconds
					//This allows error messages to be visible to the user
					Dispatcher.UIThread.Post(() => {
						MainWindowViewModel.Instance.RecentGames.Init(GameScreenMode.RecentGames);
					});
				}
			}
		}

		public static async void LoadPatchFile(string patchFile)
		{
			string? patchFolder = Path.GetDirectoryName(patchFile);
			if(patchFolder == null) {
				return;
			}

			List<string> romsInFolder = new List<string>();
			foreach(string filepath in Directory.EnumerateFiles(patchFolder)) {
				if(FolderHelper.IsRomFile(filepath)) {
					romsInFolder.Add(filepath);
				}
			}

			if(romsInFolder.Count == 1) {
				//There is a single rom in the same folder as the IPS/BPS patch, use it automatically
				LoadRom(romsInFolder[0], patchFile);
			} else {
				Window? wnd = ApplicationHelper.GetMainWindow();
				if(!EmuApi.IsRunning()) {
					//Prompt the user for a rom to load
					if(await MesenMsgBox.Show(wnd, "SelectRomIps", MessageBoxButtons.OKCancel, MessageBoxIcon.Question) == DialogResult.OK) {
						string? filename = await FileDialogHelper.OpenFile(null, wnd, FileDialogHelper.RomExt);
						if(filename != null) {
							LoadRom(filename, patchFile);
						}
					}
				} else if(await MesenMsgBox.Show(wnd, "PatchAndReset", MessageBoxButtons.OKCancel, MessageBoxIcon.Question) == DialogResult.OK) {
					//Confirm that the user wants to patch the current rom and reset
					LoadRom(EmuApi.GetRomInfo().RomPath, patchFile);
				}
			}
		}

		private static bool IsPatchFile(string filename)
		{
			using(FileStream? stream = FileHelper.OpenRead(filename)) {
				if(stream != null) {
					byte[] header = new byte[5];
					stream.ReadExactly(header, 0, 5);
					if(header[0] == 'P' && header[1] == 'A' && header[2] == 'T' && header[3] == 'C' && header[4] == 'H') {
						return true;
					} else if((header[0] == 'U' || header[0] == 'B') && header[1] == 'P' && header[2] == 'S' && header[3] == '1') {
						return true;
					}
				}
			}
			return false;
		}

		public static void LoadFile(string filename)
		{
			if(File.Exists(filename)) {
				string ext = Path.GetExtension(filename).ToLowerInvariant();
				if(ext == "." + FileDialogHelper.MesenSaveStateExt) {
					EmuApi.LoadStateFile(filename);
				} else if(App.IsPc98Mode || Pc98Drives.IsBootImage(filename)) {
					LoadRom(filename);
				} else if(IsPatchFile(filename)) {
					LoadPatchFile(filename);
				} else if(EmuApi.IsRunning() && (ext == "." + FileDialogHelper.MesenMovieExt || ext == "." + FileDialogHelper.BizHawkMovieExt || ext == "." + FileDialogHelper.GbaHawkMovieExt)) {
					RecordApi.MoviePlay(filename);
				} else {
					LoadRom(filename);
				}
			} else {
				DisplayMessageHelper.DisplayMessage("Error", ResourceHelper.GetMessage("FileNotFound", filename));
			}
		}

		private static int _reloadRequestCounter = 0;
		public static void ResetReloadCounter()
		{
			//Reload/etc. operation is done, allow other calls
			Interlocked.Exchange(ref _reloadRequestCounter, 0);
		}

		private static void RunReloadShortcut(EmulatorShortcut shortcut)
		{
			//Block power cycle/power off/reload rom operations until the previous operation is done
			//This helps prevent a lot of edge cases that could happen in the UI when e.g spamming reload rom
			if(Interlocked.Increment(ref _reloadRequestCounter) == 1) {
				Task.Run(() => EmuApi.ExecuteShortcut(new ExecuteShortcutParams() { Shortcut = shortcut }));
			}
		}

		public static void Reset() { Task.Run(() => EmuApi.ExecuteShortcut(new ExecuteShortcutParams() { Shortcut = EmulatorShortcut.ExecReset })); }
		public static void PowerCycle() { RunReloadShortcut(EmulatorShortcut.ExecPowerCycle); }
		public static void PowerOff() { RunReloadShortcut(EmulatorShortcut.ExecPowerOff); }
		public static void ReloadRom() { RunReloadShortcut(EmulatorShortcut.ExecReloadRom); }
	}
}
