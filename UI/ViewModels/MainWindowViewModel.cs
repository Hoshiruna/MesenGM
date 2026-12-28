using Avalonia;
using Avalonia.Threading;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Controls;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.Utilities;
using Mesen.Windows;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Mesen.ViewModels
{
	public partial class MainWindowViewModel : DisposableViewModel
	{
		public static MainWindowViewModel Instance { get; private set; } = null!;

		[ObservableProperty] public partial MainMenuViewModel MainMenu { get; set; }
		[ObservableProperty] public partial RomInfo RomInfo { get; set; }
		public bool IsPc98Mode => App.IsPc98Mode;
		public bool IsPc98 => RomInfo.Format == RomFormat.Pc98;
		public bool IsPc98Session => IsPc98 && RomInfo.RomPath.EndsWith(".pc98", StringComparison.OrdinalIgnoreCase);
		public Pc98Profile? ActivePc98Profile { get; private set; }
		public Pc98Config Pc98Settings => ActivePc98Profile?.Settings ?? ConfigManager.Config.Pc98;
		[ObservableProperty] public partial double Pc98StatusHeight { get; private set; }
		[ObservableProperty] public partial string Pc98Status { get; private set; } = "";
		public string Pc98StatusTip => ResourceHelper.GetViewLabel("Pc98ConfigView", "statusTip");
		[ObservableProperty] public partial AudioPlayerViewModel? AudioPlayer { get; private set; }
		[ObservableProperty] public partial RecentGamesViewModel RecentGames { get; private set; }

		[ObservableProperty] public partial string WindowTitle { get; private set; } = "MesenGM";
		[ObservableProperty] public partial Size RendererSize { get; set; }

		[ObservableProperty] public partial bool IsMenuVisible { get; set; }

		[ObservableProperty] public partial bool IsNativeRendererVisible { get; private set; }
		[ObservableProperty] public partial bool IsSoftwareRendererVisible { get; private set; }

		public SoftwareRendererViewModel SoftwareRenderer { get; } = new();

		public Configuration Config { get; }
		public NativeRenderer? Renderer { get; internal set; }

		public MainWindowViewModel()
		{
			Instance = this;

			Config = ConfigManager.Config;
			MainMenu = new MainMenuViewModel(this);
			RomInfo = new RomInfo();
			RecentGames = new RecentGamesViewModel();

			IsMenuVisible = !Config.Preferences.AutoHideMenu;
		}

		protected override void DisposeView()
		{
			base.DisposeView();
			MainMenu.Dispose();
		}

		public void Init(MainWindow wnd)
		{
			MainMenu.Initialize(wnd);
			if(!IsPc98Mode) {
				RecentGames.Init(GameScreenMode.RecentGames);
			}

			AddDisposable(RecentGames.ObserveProp(nameof(RecentGamesViewModel.Visible), () => {
				UpdateRendererVisibility();
			}));

			AddDisposable(SoftwareRenderer.ObserveProp(nameof(SoftwareRendererViewModel.FrameSurface), () => {
				UpdateRendererVisibility();
			}));

			AddDisposable(this.ObserveProp(nameof(MainWindowViewModel.RendererSize), UpdateWindowTitle));

			AddDisposable(ReactiveHelper.RegisterForeignObserver([(() => Config, nameof(Configuration.Video)), (() => Config.Video, nameof(VideoConfig.AspectRatio))], UpdateWindowTitle));
			AddDisposable(ReactiveHelper.RegisterForeignObserver([(() => Config, nameof(Configuration.Video)), (() => Config.Video, nameof(VideoConfig.VideoFilter))], UpdateWindowTitle));
			AddDisposable(ReactiveHelper.RegisterForeignObserver([(() => Config, nameof(Configuration.Preferences)), (() => Config.Preferences, nameof(PreferencesConfig.ShowTitleBarInfo))], UpdateWindowTitle));

			UpdateWindowTitle();
		}

		private void UpdateRendererVisibility()
		{
			IsNativeRendererVisible = !RecentGames.Visible && SoftwareRenderer.FrameSurface == null;
			IsSoftwareRendererVisible = !RecentGames.Visible && SoftwareRenderer.FrameSurface != null;

			if(Renderer != null) {
				Dispatcher.UIThread.Post(() => {
					Renderer.IsVisible = IsNativeRendererVisible;
				});
			}
		}

		partial void OnRomInfoChanged(RomInfo value)
		{
			_pc98ClockTimer.Reset();
			if(!IsPc98Session || RomInfo.RomPath != ActivePc98Profile?.SessionFileName) {
				ActivePc98Profile = null;
			}
			bool showAudioPlayer = RomInfo.Format == RomFormat.Nsf || RomInfo.Format == RomFormat.Spc || RomInfo.Format == RomFormat.Gbs || RomInfo.Format == RomFormat.PceHes;
			AudioPlayer?.Dispose();
			if(AudioPlayer == null && showAudioPlayer) {
				AudioPlayer = new AudioPlayerViewModel();
			} else if(!showAudioPlayer) {
				AudioPlayer = null;
			}

			UpdateWindowTitle();
		}

		public string? GetLastSessionPath()
		{
			if(RomInfo.Format == RomFormat.Unknown || IsPc98Session) {
				return null;
			}

			string file = FolderHelper.GetRecentGamePath(RomInfo);
			return RecentGameInfo.MatchesMode(file) ? file : null;
		}

		public void SetActivePc98Profile(Pc98Profile? profile)
		{
			ActivePc98Profile = profile;
			UpdateWindowTitle();
		}

		private readonly Stopwatch _pc98ClockTimer = new();
		private ulong _pc98StartClocks;
		private double _pc98MeasuredMHz;

		private double GetPc98MHz(Pc98RuntimeStatus status)
		{
			if(status.ClockRate == 0 || status.SpeedPercent != 0) {
				_pc98ClockTimer.Reset();
				return status.ClockRate / 1_000_000.0 * (status.SpeedPercent / 100.0);
			}

			// Zero speed means unlimited. Sample completed frames over several UI ticks.
			if(!_pc98ClockTimer.IsRunning || status.ExecutedClocks < _pc98StartClocks) {
				_pc98StartClocks = status.ExecutedClocks;
				_pc98MeasuredMHz = status.ClockRate / 1_000_000.0;
				_pc98ClockTimer.Restart();
			} else if(_pc98ClockTimer.ElapsedMilliseconds >= 250) {
				_pc98MeasuredMHz = (status.ExecutedClocks - _pc98StartClocks) / _pc98ClockTimer.Elapsed.TotalSeconds / 1_000_000.0;
				_pc98StartClocks = status.ExecutedClocks;
				_pc98ClockTimer.Restart();
			}
			return _pc98MeasuredMHz;
		}

		public void UpdatePc98Status(bool fullscreen, bool mouseCaptured)
		{
			Pc98StatusHeight = IsPc98 && !fullscreen && Pc98Settings.ShowStatusBar ? 23 : 0;
			if(Pc98StatusHeight == 0 || !EmuApi.Pc98GetRuntimeStatus(out Pc98RuntimeStatus status)) {
				_pc98ClockTimer.Reset();
				Pc98Status = "";
				return;
			}

			char Lamp(int drive)
			{
				uint bit = 1u << drive;
				if((status.Mounted & bit) == 0) {
					return '○';
				}
				return (status.Activity & bit) != 0 ? '◆' : '●';
			}

			string board = status.Sound switch {
				0 => "Beep",
				2 => "PC-9801-26K",
				4 => "PC-9801-86",
				0x14 => "86 + ADPCM",
				0x20 => "Speak Board",
				_ => ""
			};
			string keyboard = Pc98Settings.Keyboard ? "   KBD" : "";
			string mouse = mouseCaptured ? "   MOUSE" : "";
			Pc98Status = $"{Lamp(0)} FDD1    {Lamp(1)} FDD2    {Lamp(3)} HDD    {Lamp(2)} CD-ROM      {GetPc98MHz(status):0.###} MHz    +{status.Memory} MB    {board}{keyboard}{mouse}";
		}

		private void UpdateWindowTitle()
		{
			string title = "MesenGM";
			string romName = ActivePc98Profile == null ? RomInfo.GetRomName() : $"PC-98 · {ActivePc98Profile.Name}";
			if(IsPc98Mode && string.IsNullOrWhiteSpace(romName)) {
				title += " - PC-98";
			} else if(!string.IsNullOrWhiteSpace(romName)) {
				title += " - " + romName;
				if(ConfigManager.Config.Preferences.ShowTitleBarInfo) {
					FrameInfo baseSize = EmuApi.GetBaseScreenSize();
					double scale = (double)RendererSize.Height / baseSize.Height;
					title += string.Format(" - {0}x{1} ({2:0.###}x, {3})",
						Math.Round(RendererSize.Width),
						Math.Round(RendererSize.Height),
						scale,
						ResourceHelper.GetEnumText(ConfigManager.Config.Video.VideoFilter));
				}
			}
			WindowTitle = title;
		}
	}
}
