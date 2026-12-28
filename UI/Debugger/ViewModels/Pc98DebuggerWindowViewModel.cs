using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Dock.Model.Controls;
using Dock.Model.Core;
using Dock.Model.Mvvm.Controls;
using Mesen.Config;
using Mesen.Debugger.StatusViews;
using Mesen.Debugger.Utilities;
using Mesen.Debugger.ViewModels.DebuggerDock;
using Mesen.Debugger.Windows;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Debugger.ViewModels;

public partial class Pc98DebuggerWindowViewModel : DisposableViewModel
{
	private readonly DebuggerDockFactory _factory = new(null);
	private readonly BreakpointListViewModel _breakpoints;
	private readonly WatchListViewModel _watch;
	private readonly Pc98StatusViewModel _status = new();
	private readonly Pc98TraceViewModel _trace = new();

	public Pc98DisassemblyViewModel Disassembly { get; } = new();
	public DebuggerConfig Config => ConfigManager.Config.Debug.Debugger;
	public List<ContextMenuAction> ToolbarItems { get; }
	public List<ContextMenuAction> DebugMenuItems { get; }
	public List<ContextMenuAction> FileMenuItems { get; }
	public List<ContextMenuAction> SearchMenuItems { get; }
	public List<ContextMenuAction> OptionMenuItems { get; }
	[ObservableProperty]
	public partial IRootDock DockLayout { get; private set; }
	[ObservableProperty]
	public partial string State { get; private set; } = "";
	[ObservableProperty]
	public partial string Address { get; set; } = "";
	[ObservableProperty]
	public partial bool InvalidAddress { get; set; }
	[ObservableProperty]
	public partial string Location { get; private set; } = "";
	[ObservableProperty]
	public partial string Cycles { get; private set; } = "";

	internal static string Label(string key) => ResourceHelper.GetViewLabel(nameof(Pc98DebuggerWindow), key);

	partial void OnAddressChanged(string value) => InvalidAddress = false;

	public Pc98DebuggerWindowViewModel(Window window, Action focusAddress)
	{
		_breakpoints = AddDisposable(new BreakpointListViewModel(CpuType.I386, address => Refresh((uint)address)));
		_watch = AddDisposable(new WatchListViewModel(CpuType.I386));
		if(!Design.IsDesignMode) {
			DebugApi.InitializeDebugger();
			BreakpointManager.AddCpuType(CpuType.I386);
			BreakpointManager.BreakpointsChanged += OnBreakpointsChanged;
			_breakpoints.UpdateBreakpoints();
		}
		DockLayout = CreateLayout();

		FileMenuItems = AddDisposables(new List<ContextMenuAction> {
			new() { ActionType = ActionType.ResetLayout, OnClick = () => DockLayout = CreateLayout() },
			new ContextMenuSeparator(),
			new() { ActionType = ActionType.Exit, OnClick = window.Close }
		});
		ToolbarItems = AddDisposables(GetDebugActions(window));
		DebugMenuItems = AddDisposables(GetDebugActions(window));
		DebugMenuItems.Add(AddDisposable(new ContextMenuAction {
			ActionType = ActionType.ToggleBreakpoint,
			Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.CodeWindow_ToggleBreakpoint),
			IsEnabled = () => Disassembly.SelectedAddress.HasValue,
			OnClick = ToggleSelectedBreakpoint
		}));
		SearchMenuItems = AddDisposables(new List<ContextMenuAction> {
			new() {
				ActionType = ActionType.GoToAddress,
				Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.GoToAddress),
				OnClick = focusAddress
			},
			new() {
				ActionType = ActionType.GoToProgramCounter,
				Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.GoToProgramCounter),
				OnClick = () => Refresh()
			}
		});
		OptionMenuItems = AddDisposables(new List<ContextMenuAction> {
			new() {
				ActionType = ActionType.Custom,
				CustomText = Label("bytes"),
				IsSelected = () => Config.ShowByteCode,
				OnClick = () => Config.ShowByteCode = !Config.ShowByteCode
			},
			new() {
				ActionType = ActionType.Custom,
				CustomText = Label("breakOnOpen"),
				IsSelected = () => Config.BreakOnOpen,
				OnClick = () => Config.BreakOnOpen = !Config.BreakOnOpen
			}
		});
		DebugShortcutManager.RegisterActions(window, DebugMenuItems);
		DebugShortcutManager.RegisterActions(window, SearchMenuItems);
	}

	private List<ContextMenuAction> GetDebugActions(Window window)
	{
		var actions = DebugSharedActions.GetStepActions(window, () => CpuType.I386);
		actions.RemoveAll(action => action is ContextMenuSeparator || !SupportsAction(action.ActionType));
		actions.Add(new ContextMenuSeparator());
		actions.Add(new ContextMenuAction { ActionType = ActionType.Refresh, OnClick = () => Refresh() });
		actions.Add(new ContextMenuAction {
			ActionType = ActionType.OpenMemoryTools,
			Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.OpenMemoryTools),
			OnClick = () => DebugWindowManager.GetOrOpenDebugWindow(() => new MemoryToolsWindow())
		});
		return actions;
	}

	private static bool SupportsAction(ActionType type)
	{
		// The hidden Custom action handles the shared break/continue shortcut.
		return type is ActionType.Continue or ActionType.Break or ActionType.Custom or ActionType.StepInto or ActionType.RunPpuFrame;
	}

	private IRootDock CreateLayout()
	{
		ToolDock Panel<T>(string title, T model, double proportion)
		{
			var tool = new ToolContainerViewModel<T>(Label(title)) { Model = model, CanClose = false };
			return new ToolDock {
				Proportion = proportion,
				CanFloat = false,
				VisibleDockables = _factory.CreateList<IDockable>(tool),
				ActiveDockable = tool,
				DefaultDockable = tool
			};
		}

		ProportionalDock Split(Orientation orientation, double proportion, params IDockable[] panels)
		{
			var dock = new ProportionalDock {
				Orientation = orientation,
				Proportion = proportion,
				CanFloat = false,
				VisibleDockables = _factory.CreateList<IDockable>(),
				ActiveDockable = panels[0],
				DefaultDockable = panels[0]
			};
			foreach(IDockable panel in panels) {
				if(dock.VisibleDockables.Count > 0) {
					dock.VisibleDockables.Add(_factory.CreateProportionalDockSplitter());
				}
				dock.VisibleDockables.Add(panel);
			}
			return dock;
		}

		var right = Split(Orientation.Vertical, 0.37, Panel("status", _status, 0.56), Panel("watch", _watch, 0.44));
		var top = Split(Orientation.Horizontal, 0.68, Panel("listing", Disassembly, 0.63), right);
		var bottom = Split(Orientation.Horizontal, 0.32, Panel("breakpoints", _breakpoints, 0.52), Panel("trace", _trace, 0.48));
		IRootDock root = _factory.CreateRootDock();
		var main = Split(Orientation.Vertical, 1, top, bottom);
		root.VisibleDockables = _factory.CreateList<IDockable>(main);
		root.ActiveDockable = root.DefaultDockable = main;
		_factory.InitLayout(root);
		return root;
	}

	private void OnBreakpointsChanged(object? sender, EventArgs e)
	{
		_breakpoints.UpdateBreakpoints();
		Disassembly.RefreshLines();
	}

	public void ToggleSelectedBreakpoint()
	{
		if(Disassembly.SelectedAddress is uint address) {
			Pc98DisassemblyViewModel.ToggleBreakpoint(address, MemoryType.Pc98Memory, BreakpointTypeFlags.Execute);
		}
	}

	public void Refresh(long address = -1, BreakEvent? reason = null)
	{
		if(Disposed || !DebugApi.IsDebuggerRunning()) {
			return;
		}
		bool paused = EmuApi.IsPaused();
		Pc98CpuState cpu = Disassembly.Read(address, paused);
		InvalidAddress = false;
		Address = (address < 0 ? cpu.Pc : (uint)address).ToString("X8");
		_status.Update(cpu);
		_watch.UpdateWatch();
		_trace.Refresh();
		Location = $"CS:EIP  {cpu.Cs:X4}:{cpu.Eip:X8}    PC  {cpu.Pc:X8}";
		Cycles = $"{cpu.Cycles:N0} {Label("cycles")}";
		State = Label(paused ? "paused" : "running");
		if(paused && reason is BreakEvent hit && hit.Source == BreakSource.Breakpoint) {
			State = $"{Label("hit")}  {hit.Operation.MemType.GetShortName()} ${hit.Operation.Address:X4}";
		}
	}

	public void Resume()
	{
		if(Disposed) {
			return;
		}
		State = Label("running");
		Disassembly.ClearProgramCounter();
	}

	protected override void DisposeView()
	{
		if(Design.IsDesignMode) {
			return;
		}
		BreakpointManager.BreakpointsChanged -= OnBreakpointsChanged;
		if(_trace.Enabled && DebugApi.IsDebuggerRunning()) {
			_trace.Enabled = false;
		}
		BreakpointManager.RemoveCpuType(CpuType.I386);
	}
}

public partial class Pc98TraceViewModel : ViewModelBase
{
	[ObservableProperty]
	public partial bool Enabled { get; set; }
	[ObservableProperty]
	public partial string Text { get; private set; } = "";

	partial void OnEnabledChanged(bool value)
	{
		DebugApi.SetTraceOptions(CpuType.I386, new InteropTraceLoggerOptions { Enabled = value, Condition = new byte[1000], Format = new byte[1000] });
		Refresh();
	}

	public void Refresh()
	{
		if(Enabled) {
			Text = String.Join("\n", DebugApi.GetExecutionTrace(0, 100).Select(row => $"{row.ProgramCounter:X8}  {row.GetOutput()}"));
		}
	}
}
