using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Media;
using Mesen.Config;
using Mesen.Interop;
using Mesen.Utilities;
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading.Tasks;

namespace Mesen
{
	class Program
	{
		// Initialization code. Don't use any Avalonia, third-party APIs or any
		// SynchronizationContext-reliant code before AppMain is called: things aren't initialized
		// yet and stuff might break.

		public static string OriginalFolder { get; private set; }
		public static string[] CommandLineArgs { get; private set; } = Array.Empty<string>();
		public static StartupMode? InitialMode { get; private set; }

		public static string ExePath => Environment.ProcessPath ?? Path.Join(AppContext.BaseDirectory, typeof(Program).Assembly.GetName().Name + ".exe");

		static Program()
		{
			try {
				Program.OriginalFolder = Environment.CurrentDirectory;
			} catch {
				Program.OriginalFolder = Path.GetDirectoryName(ExePath) ?? "";
			}
		}

		[DllImport("libc.so.6", EntryPoint = "setenv")]
		private static extern int LinuxSetEnv(string name, string value, int overwrite);

		private static void DisableGlvndPatching()
		{
			//On Linux, because the Avalonia UI uses GLX while the core uses EGL to use OpenGL, this causes issues when 
			//the "entrypoint patching" feature of libglvnd is enabled. This seems to be triggered when using nvidia's driver
			//and might not be an issue in any other scenario (has not been tested).
			//Essentially, if either Avalonia (to redraw a window) or the core (e.g via reloading a rom which stops/restarts the renderer thread, etc.) attempt
			//to make their GL context current on a thread while the other already has its GL context active on another thread, it can fail.
			//Forcing __GLVND_DISALLOW_PATCHING to 1 ensures that this feature is disabled, which prevents the issues.
			try {
				//Environment.SetEnvironmentVariable can't be used for this (libglvnd will not see that change), so "setenv" needs to be called directly.
				LinuxSetEnv("__GLVND_DISALLOW_PATCHING", "1", 1);
			} catch(Exception ex) {
				Debug.WriteLine("Could not set __GLVND_DISALLOW_PATCHING: " + ex.Message);
			}
		}

		[STAThread]
		public static int Main(string[] args)
		{
			if(OperatingSystem.IsLinux()) {
				//Must be done before anything else to ensure the env variable is set before being read by libglvnd
				DisableGlvndPatching();
			}

			if(!System.Diagnostics.Debugger.IsAttached) {
				NativeLibrary.SetDllImportResolver(Assembly.GetExecutingAssembly(), DllImportResolver);
				NativeLibrary.SetDllImportResolver(typeof(SkiaSharp.SKGraphics).Assembly, DllImportResolver);
				NativeLibrary.SetDllImportResolver(typeof(HarfBuzzSharp.Blob).Assembly, DllImportResolver);
			}

			if(args.Length >= 4 && args[0] == "--update") {
				UpdateHelper.AttemptUpdate(args[1], args[2], args[3], args.Contains("admin"));
				return 0;
			}

			InitialMode = CommandLineHelper.GetStartupMode(args);
			if(CommandLineHelper.IsTestRunner(args)) {
				return TestRunner.Run(args);
			}

			Environment.CurrentDirectory = ConfigManager.HomeFolder;

			if(!File.Exists(ConfigManager.GetConfigFile())) {
				//Could not find configuration file, show wizard
				DependencyHelper.ExtractNativeDependencies(ConfigManager.HomeFolder);
				App.ShowConfigWindow = true;
				BuildAvaloniaApp().StartWithClassicDesktopLifetime(args, ShutdownMode.OnMainWindowClose);
				if(File.Exists(ConfigManager.GetConfigFile())) {
					// Preserve the startup mode and relative paths across first-run setup.
					var restart = new ProcessStartInfo(Program.ExePath) { WorkingDirectory = OriginalFolder };
					foreach(string arg in args) {
						restart.ArgumentList.Add(arg);
					}
					Process.Start(restart);
				}
				return 0;
			}

			//Start loading config file in a separate thread
			Task.Run(() => ConfigManager.LoadConfig());

			//Extract core dll & other native dependencies
			DependencyHelper.ExtractNativeDependencies(ConfigManager.HomeFolder);

			using SingleInstance instance = SingleInstance.Instance;
			instance.Init(args);
			if(instance.FirstInstance) {
				Program.CommandLineArgs = (string[])args.Clone();
				BuildAvaloniaApp().StartWithClassicDesktopLifetime(args, ShutdownMode.OnMainWindowClose);
			}

			return 0;
		}

		private static IntPtr DllImportResolver(string libraryName, Assembly assembly, DllImportSearchPath? searchPath)
		{
			if(libraryName.Contains("Mesen") || libraryName.Contains("SkiaSharp") || libraryName.Contains("HarfBuzz")) {
				if(libraryName.EndsWith(".dll")) {
					libraryName = libraryName.Substring(0, libraryName.Length - 4);
				}

				if(OperatingSystem.IsLinux()) {
					if(!libraryName.EndsWith(".so")) {
						libraryName = libraryName + ".so";
					}
				} else if(OperatingSystem.IsWindows()) {
					if(!libraryName.EndsWith(".dll")) {
						libraryName = libraryName + ".dll";
					}
				} else if(OperatingSystem.IsMacOS()) {
					if(!libraryName.EndsWith(".dylib")) {
						libraryName = libraryName + ".dylib";
					}
				}
				return NativeLibrary.Load(Path.Combine(ConfigManager.HomeFolder, libraryName));
			}
			return IntPtr.Zero;
		}

		private static FontManagerOptions GetFontManagerOptions()
		{
			string language = (ConfigManager.Config.Preferences.Language ?? "en").Trim().Replace('_', '-').ToLowerInvariant();
			string[] fallbackFamilies;

			if(language.StartsWith("zh")) {
				fallbackFamilies = OperatingSystem.IsWindows()
					? new string[] { "Microsoft YaHei UI", "Microsoft YaHei", "SimSun" }
					: OperatingSystem.IsMacOS()
						? new string[] { "PingFang SC", "Hiragino Sans GB" }
						: new string[] { "Noto Sans CJK SC", "Noto Sans SC", "WenQuanYi Micro Hei" };
			} else if(language.StartsWith("ja")) {
				fallbackFamilies = OperatingSystem.IsWindows()
					? new string[] { "Yu Gothic UI", "Meiryo UI", "Meiryo" }
					: OperatingSystem.IsMacOS()
						? new string[] { "Hiragino Sans", "YuGothic" }
						: new string[] { "Noto Sans CJK JP", "Noto Sans JP" };
			} else {
				fallbackFamilies = Array.Empty<string>();
			}

			return new FontManagerOptions {
				FontFallbacks = fallbackFamilies
					.Select(fontFamily => new FontFallback { FontFamily = new FontFamily(fontFamily) })
					.ToArray()
			};
		}

		// Avalonia configuration, don't remove; also used by visual designer.
		public static AppBuilder BuildAvaloniaApp()
			 => AppBuilder.Configure<App>()
					.UsePlatformDetect()
					.With(GetFontManagerOptions())
					.With(new Win32PlatformOptions { })
					.With(new X11PlatformOptions {
						EnableInputFocusProxy = Environment.GetEnvironmentVariable("XDG_CURRENT_DESKTOP") == "gamescope",
					})
					.With(new AvaloniaNativePlatformOptions { RenderingMode = new AvaloniaNativeRenderingMode[] { AvaloniaNativeRenderingMode.OpenGl, AvaloniaNativeRenderingMode.Software } })
					.With(FontHelper.GetFontManagerOptions())
					.LogToTrace();
	}
}
