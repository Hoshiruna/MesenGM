using Avalonia.Threading;
using Mesen.Config;
using Mesen.Debugger.Utilities;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.Utilities;
using Mesen.Windows;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

namespace Mesen.ViewModels
{
	public partial class MainMenuViewModel
	{
		private static string Pc98Text(string key) => ResourceHelper.GetViewLabel("Pc98ConfigView", key);

		private List<object> GetPc98FileActions(MainWindow wnd)
		{
			return [
				new MainMenuAction {
					ActionType = ActionType.Custom,
					CustomText = Pc98Text("start"),
					OnClick = async () => await StartPc98(wnd, new Pc98Drives())
				},
				Pc98ProfilesAction(wnd)
			];
		}

		private List<object> GetPc98DriveMenus(MainWindow wnd)
		{
			return [
				Pc98DiskMenu(wnd, 0, "FDD1"),
				Pc98DiskMenu(wnd, 1, "FDD2"),
				Pc98DiskMenu(wnd, 2, "CD-ROM (IDE #2)"),
				Pc98DiskMenu(wnd, 3, "HDD (IDE #0)", Pc98Drives.IdeFormats),
				Pc98DiskMenu(wnd, 3, "HDD (SCSI #0)", Pc98Drives.ScsiFormats)
			];
		}

		private List<object> GetPc98Settings(MainWindow wnd)
		{
			return [
				new MainMenuAction {
					ActionType = ActionType.Custom,
					DynamicText = () => Pc98Text(MainWindow.ActivePc98Profile == null ? "hardware" : "defaults"),
					OnClick = () => OpenConfig(wnd, ConfigWindowTab.Pc98)
				},
				Pc98Toggle("keyboard", c => c.Keyboard, c => c.Keyboard = !c.Keyboard),
				Pc98Toggle("mouse", c => c.Mouse, c => c.Mouse = !c.Mouse),
				Pc98Toggle("statusBar", c => c.ShowStatusBar, c => c.ShowStatusBar = !c.ShowStatusBar)
			];
		}

		private MainMenuAction Pc98DiskMenu(MainWindow wnd, int drive, string label, string[]? formats = null)
		{
			return new MainMenuAction {
				ActionType = ActionType.Custom,
				CustomText = label,
				SubActions = Pc98Drive(wnd, drive, label, formats)
			};
		}

		private MainMenuAction Pc98Toggle(string key, Func<Pc98Config, bool> selected, Action<Pc98Config> toggle)
		{
			return new MainMenuAction {
				ActionType = ActionType.Custom, CustomText = Pc98Text(key),
				IsSelected = () => selected(MainWindow.Pc98Settings),
				OnClick = () => {
					Pc98Config config = MainWindow.Pc98Settings;
					toggle(config);
					if(MainWindow.ActivePc98Profile == null) {
						config.ApplyConfig();
					} else {
						EmuApi.Pc98SetProfileCapture(config.Keyboard, config.Mouse);
					}
				}
			};
		}

		private MainMenuAction Pc98ProfilesAction(MainWindow wnd)
		{
			return new MainMenuAction {
				ActionType = ActionType.Custom, CustomText = Pc98Text("profiles"),
				OnClick = async () => {
					var window = new Pc98ProfilesWindow();
					Pc98Profile? profile = await window.ShowCenteredDialog<Pc98Profile?>(wnd);
					if(profile != null) {
						await StartPc98(wnd, profile.Drives, profile);
					}
				}
			};
		}

		internal async Task StartPc98(MainWindow wnd, Pc98Drives drives, Pc98Profile? profile = null)
		{
			if(IsGameRunning && await MesenMsgBox.Show(wnd, "Pc98Restart", MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) {
				return;
			}
			if(!await LoadRomHelper.StartPc98(drives, profile)) {
				await MesenMsgBox.Show(wnd, "Pc98StartFailed", MessageBoxButtons.OK, MessageBoxIcon.Error);
			}
		}

		private List<object> Pc98Drive(MainWindow wnd, int drive, string label, string[]? formats = null)
		{
			// The boot disk occupies either IDE #0 or SCSI #0, depending on its image format.
			string[] extensions = formats ?? Pc98Drives.GetFormats(drive);
			bool MatchesSlot(string path) => extensions.Contains(Path.GetExtension(path).TrimStart('.'), StringComparer.OrdinalIgnoreCase);

			(int Mode, string Path) CurrentDisk()
			{
				if(!MainWindow.IsPc98) {
					return (0, "");
				}
				var disk = EmuApi.GetPc98Drive(drive);
				return disk.Mode > 0 && !MatchesSlot(disk.Path) ? (0, "") : disk;
			}

			string DiskLabel()
			{
				var (mode, path) = CurrentDisk();
				string status = Pc98Text(mode switch {
					1 => "readOnly",
					2 => "separate",
					3 => "direct",
					0 => "empty",
					_ => "unavailable"
				});
				return path.Length == 0 ? $"[{status}]" : $"{Path.GetFileName(path)} ({status})";
			}

			string OpenLabel()
			{
				if(drive != 3) {
					return Pc98Text("insert");
				}
				bool replacing = MainWindow.IsPc98 && EmuApi.GetPc98Drive(drive).Mode > 0;
				return Pc98Text(replacing ? "replaceDisk" : "connect");
			}

			async Task ChangeDisk(bool eject, RomInfo session)
			{
				if(!wnd.IsVisible || !MainWindow.IsPc98 || RomInfo != session) {
					return;
				}

				string? path = eject ? "" : await FileDialogHelper.OpenGameFile(wnd, extensions);
				if(path == null || RomInfo != session) {
					return;
				}

				if(!eject && !MatchesSlot(path)) {
					string allowed = string.Join(", ", extensions).ToUpperInvariant();
					await MesenMsgBox.Show(wnd, "Pc98DiskFormat", MessageBoxButtons.OK, MessageBoxIcon.Error, label, allowed);
					return;
				}

				if(drive == 3) {
					Pc98Drives drives = await Task.Run(Pc98Drives.FromMachine);
					if(RomInfo != session || (eject && !MatchesSlot(drives.HardDisk))) {
						return;
					}
					drives.HardDisk = path;
					await StartPc98(wnd, drives, MainWindow.ActivePc98Profile);
				} else if(!EmuApi.Pc98ChangeDisk(drive, path, MainWindow.Pc98Settings.WriteProtect)) {
					await MesenMsgBox.Show(wnd, "Pc98DiskFailed", MessageBoxButtons.OK, MessageBoxIcon.Error, label);
				}
			}

			async void RequestDiskChange(bool eject)
			{
				RomInfo session = RomInfo;
				try {
					if(eject) {
						await Dispatcher.Yield(DispatcherPriority.Normal);
					}
					await ChangeDisk(eject, session);
				} catch(Exception ex) {
					await MesenMsgBox.ShowException(ex);
				}
			}

			return new List<object> {
				new MainMenuAction {
					ActionType = ActionType.Custom,
					DynamicText = OpenLabel,
					IsEnabled = () => MainWindow.IsPc98,
					OnClick = () => RequestDiskChange(false)
				},
				new MainMenuAction {
					ActionType = ActionType.Custom,
					CustomText = Pc98Text(drive == 3 ? "disconnect" : "eject"),
					IsEnabled = () => CurrentDisk().Mode > 0,
					OnClick = () => RequestDiskChange(true)
				},
				new ContextMenuSeparator(),
				new MainMenuAction {
					ActionType = ActionType.Custom,
					DynamicText = DiskLabel,
					IsEnabled = () => false
				}
			};
		}
	}
}
