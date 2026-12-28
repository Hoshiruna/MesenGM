using Avalonia.Controls;
using Avalonia.Platform.Storage;
using Avalonia.Rendering;
using Avalonia.Threading;
using Mesen.Config;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

namespace Mesen.Utilities
{
	public class FileDialogHelper
	{
		public const string RomExt = "[[ROMFILES]]";
		public const string FirmwareExt = "[[FIRMWAREFILES]]";
		public const string LabelFileExt = "[[LABELFILES]]";
		public const string MovieFileExt = "[[MOVIEFILES]]";
		public const string MesenMovieExt = "mmo";
		public const string BizHawkMovieExt = "bk2";
		public const string GbaHawkMovieExt = "gbmv";
		public const string TblExt = "tbl";
		public const string PaletteExt = "pal";
		public const string TraceExt = "txt";
		public const string ZipExt = "zip";
		public const string GifExt = "gif";
		public const string AviExt = "avi";
		public const string WaveExt = "wav";
		public const string MesenSaveStateExt = "mss";
		public const string WatchFileExt = "txt";
		public const string LuaExt = "lua";
		public const string PngExt = "png";
		public const string DmpExt = "dmp";
		public const string IpsExt = "ips";
		public const string CdlExt = "cdl";
		public const string DbgFileExt = "dbg";
		public const string ElfFileExt = "elf";
		public const string SymFileExt = "sym";
		public const string CdbFileExt = "cdb";
		public const string MesenLabelExt = "mlb";
		public const string NesAsmLabelExt = "fns";
		public const string BinExt = "bin";
		public const string NesExt = "nes";
		public const string SufamiTurboExt = "st";
		public const string SpcExt = "spc";
		public const string ShaderExt = "slangp";

		private static bool _gamePickerPending;

		private static async Task<string?> GetGameFolderAsync()
		{
			var config = ConfigManager.Config;
			string? preferred = config.Preferences.OverrideGameFolder ? config.Preferences.GameFolder : null;
			string? lastFolder = config.RecentFiles.ForCurrentMode().FirstOrDefault()?.RomFile.Folder;
			if(string.IsNullOrEmpty(preferred) && string.IsNullOrEmpty(lastFolder)) {
				return null;
			}

			// A disconnected drive shouldn't keep the picker from opening.
			try {
				string?[] folders = { preferred, lastFolder };
				return await Task.Run(() => folders.FirstOrDefault(Directory.Exists)).WaitAsync(TimeSpan.FromSeconds(1));
			} catch(TimeoutException) {
				return null;
			}
		}

		public static async Task<string?> OpenGameFile(Window? parent, params string[] extensions)
		{
			Window? owner = parent ?? ApplicationHelper.GetMainWindow();
			if(_gamePickerPending || owner == null || !owner.IsVisible) {
				return null;
			}

			_gamePickerPending = true;
			try {
				// Let the menu close and restore focus before showing the native picker.
				await Dispatcher.Yield(DispatcherPriority.Input);
				string? folder = null;
				if(OperatingSystem.IsWindows() || extensions.Contains(RomExt)) {
					folder = await GetGameFolderAsync();
				}
				if(OperatingSystem.IsWindows() && App.IsPc98Mode) {
					folder ??= ConfigManager.HomeFolder;
				}
				return owner.IsVisible ? await OpenFile(folder, owner, extensions) : null;
			} finally {
				_gamePickerPending = false;
			}
		}

		public static async Task<string?> OpenFile(string? initialFolder, Window? parent, params string[] extensions)
		{
			if(!((parent ?? ApplicationHelper.GetMainWindow()) is Window wnd)) {
				throw new Exception("Invalid parent window");
			}

			try {
				List<FilePickerFileType> filter = new List<FilePickerFileType>();
				foreach(string ext in extensions) {
					if(ext == RomExt && App.IsPc98Mode) {
						filter.Add(new FilePickerFileType("PC-98 disk images") {
							Patterns = Pc98Drives.BootFormats.Select(format => "*." + format).ToArray()
						});
					} else if(ext == RomExt) {
						List<string> patterns = new() {
							"*.sfc", "*.fig", "*.smc", "*.bs", "*.st", "*.spc",
							"*.nes", "*.fds", "*.qd", "*.unif", "*.unf", "*.studybox", "*.nsf", "*.nsfe",
							"*.gb", "*.gbc", "*.gbx", "*.gbs",
							"*.pce", "*.sgx", "*.cue", "*.hes",
							"*.sms", "*.gg", "*.sg", "*.col",
							"*.md", "*.gen", "*.smd",
							"*.gba",
							"*.ws", "*.wsc", "*.pc2",
							"*.bin",
							"*.zip", "*.7z",
							"*.ips", "*.bps"
						};
						filter.Add(new FilePickerFileType("All supported files") { Patterns = patterns });
						if(FolderHelper.SupportsN64) {
							string[] n64Patterns = Array.ConvertAll(FolderHelper.N64Extensions, extension => "*" + extension);
							patterns.AddRange(n64Patterns);
							filter.Add(new FilePickerFileType("Nintendo 64 ROM files (experimental)") { Patterns = n64Patterns });
						}
						filter.Add(new FilePickerFileType("SNES ROM files") { Patterns = new List<string>() { "*.sfc", "*.fig", "*.smc", "*.bs", "*.st", "*.spc" } });
						filter.Add(new FilePickerFileType("NES ROM files") { Patterns = new List<string>() { "*.nes", "*.fds", "*.qd", "*.unif", "*.unf", "*.studybox", "*.nsf", "*.nsfe" } });
						filter.Add(new FilePickerFileType("GB ROM files") { Patterns = new List<string>() { "*.gb", "*.gbc", "*.gbx", "*.gbs" } });
						filter.Add(new FilePickerFileType("GBA ROM files") { Patterns = new List<string>() { "*.gba" } });
						filter.Add(new FilePickerFileType("PC Engine ROM files") { Patterns = new List<string>() { "*.pce", "*.sgx", "*.cue", "*.hes" } });
						filter.Add(new FilePickerFileType("Mega Drive / Genesis ROM files") { Patterns = new List<string>() { "*.md", "*.gen", "*.smd", "*.bin" } });
						filter.Add(new FilePickerFileType("SMS / GG ROM files") { Patterns = new List<string>() { "*.sms", "*.gg" } });
						filter.Add(new FilePickerFileType("SG-1000 ROM files") { Patterns = new List<string>() { "*.sg" } });
						filter.Add(new FilePickerFileType("ColecoVision ROM files") { Patterns = new List<string>() { "*.col" } });
						filter.Add(new FilePickerFileType("WonderSwan ROM files") { Patterns = new List<string>() { "*.ws", "*.wsc", "*.pc2" } });
						filter.Add(new FilePickerFileType("Patch files (IPS/BPS)") { Patterns = new List<string>() { "*.ips", "*.bps" } });
					} else if(ext == FileDialogHelper.FirmwareExt) {
						filter.Add(new FilePickerFileType("All firmware files") { Patterns = new List<string>() { "*.sfc", "*.pce", "*.nes", "*.bin", "*.rom", "*.col", "*.sms", "*.gg", "*.gba", "*.ws", "*.wsc" } });
					} else if(ext == FileDialogHelper.LabelFileExt) {
						filter.Add(new FilePickerFileType("All label files") { Patterns = new List<string>() { "*.mlb", "*.sym", "*.dbg", "*.fns", "*.elf", "*.cdb" } });
					} else if(ext == FileDialogHelper.MovieFileExt) {
						filter.Add(new FilePickerFileType("All movies files") { Patterns = new List<string>() { "*.mmo", "*.bk2", "*.gbmv" } });
					} else {
						filter.Add(new FilePickerFileType(ext.ToUpper() + " files") { Patterns = new List<string>() { "*." + ext } });
					}
				}
				filter.Add(new FilePickerFileType("All files") { Patterns = new List<string>() { "*" } });

				IReadOnlyList<IStorageFile> files = await wnd.StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions() {
					SuggestedStartLocation = initialFolder != null ? await wnd.StorageProvider.TryGetFolderFromPathAsync(initialFolder) : null,
					AllowMultiple = false,
					FileTypeFilter = filter
				});

				if(files.Count > 0) {
					return files[0].Path.LocalPath;
				}
			} catch(Exception ex) {
				await MesenMsgBox.ShowException(ex);
			}
			return null;
		}

		public static async Task<string?> SaveFile(string? initialFolder, string? initialFile, Window? parent, params string[] extensions)
		{
			if(!((parent ?? ApplicationHelper.GetMainWindow()) is Window wnd)) {
				throw new Exception("Invalid parent window");
			}

			try {
				List<FilePickerFileType> filter = new List<FilePickerFileType>();
				foreach(string ext in extensions) {
					filter.Add(new FilePickerFileType(ext.ToUpper() + " files") { Patterns = new List<string>() { "*." + ext } });
				}
				filter.Add(new FilePickerFileType("All files") { Patterns = new List<string>() { "*" } });

				IStorageFolder? startLocation = initialFolder != null ? await wnd.StorageProvider.TryGetFolderFromPathAsync(initialFolder) : null;
				if(OperatingSystem.IsLinux()) {
					//TODOv2 - setting a start location appears to cause crashes on Linux (dbus crash), force it to null for now
					startLocation = null;
				}

				IStorageFile? file = await wnd.StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions() {
					SuggestedStartLocation = startLocation,
					DefaultExtension = extensions[0],
					ShowOverwritePrompt = true,
					SuggestedFileName = initialFile,
					FileTypeChoices = filter
				});

				if(file != null) {
					return file.Path.LocalPath;
				}
			} catch(Exception ex) {
				await MesenMsgBox.ShowException(ex);
			}
			return null;
		}

		public static async Task<string?> OpenFolder(Window? parent)
		{
			if(!((parent ?? ApplicationHelper.GetMainWindow()) is Window wnd)) {
				throw new Exception("Invalid parent window");
			}

			try {
				IReadOnlyList<IStorageFolder> folders = await wnd.StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions() {
					AllowMultiple = false
				});

				if(folders.Count > 0) {
					return folders[0].Path.LocalPath;
				}
			} catch(Exception ex) {
				await MesenMsgBox.ShowException(ex);
			}
			return null;
		}
	}
}
