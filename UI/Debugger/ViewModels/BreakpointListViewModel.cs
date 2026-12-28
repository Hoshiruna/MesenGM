using Avalonia.Collections;
using Avalonia.Controls;
using Avalonia.Controls.Selection;
using CommunityToolkit.Mvvm.ComponentModel;
using DataBoxControl;
using Mesen.Config;
using Mesen.Debugger.Utilities;
using Mesen.Debugger.Windows;
using Mesen.Interop;
using Mesen.Utilities;
using Mesen.ViewModels;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Linq;

namespace Mesen.Debugger.ViewModels
{
	public partial class BreakpointListViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial MesenList<BreakpointViewModel> Breakpoints { get; private set; } = new();
		[ObservableProperty] public partial SelectionModel<BreakpointViewModel?> Selection { get; set; } = new() { SingleSelect = false };
		[ObservableProperty] public partial SortState SortState { get; set; } = new();
		public List<int> ColumnWidths { get; } = ConfigManager.Config.Debug.Debugger.BreakpointListColumnWidths;

		public CpuType CpuType { get; }
		private readonly Action<int>? _scrollToAddress;

		[Obsolete("For designer only")]
		public BreakpointListViewModel() { }

		public BreakpointListViewModel(CpuType cpuType, Action<int> scrollToAddress)
		{
			CpuType = cpuType;
			_scrollToAddress = scrollToAddress;
		}

		public void Sort(object? param)
		{
			UpdateBreakpoints();
		}

		private Dictionary<string, Func<BreakpointViewModel, BreakpointViewModel, int>> _comparers = new() {
			{ "Enabled", (a, b) => a.Breakpoint.Enabled.CompareTo(b.Breakpoint.Enabled) },
			{ "Marked", (a, b) => a.Breakpoint.MarkEvent.CompareTo(b.Breakpoint.MarkEvent) },
			{ "Type", (a, b) => string.Compare(a.Breakpoint.ToReadableType(), b.Breakpoint.ToReadableType(), StringComparison.OrdinalIgnoreCase) },
			{ "Address", (a, b) => string.Compare(a.Breakpoint.GetAddressString(true), b.Breakpoint.GetAddressString(true), StringComparison.OrdinalIgnoreCase) },
			{ "Condition", (a, b) => string.Compare(a.Breakpoint.Condition, b.Breakpoint.Condition, StringComparison.OrdinalIgnoreCase) },
		};

		public void UpdateBreakpoints()
		{
			List<int> selectedIndexes = Selection.SelectedIndexes.ToList();

			List<BreakpointViewModel> sortedBreakpoints = BreakpointManager.GetBreakpoints(CpuType).Select(bp => new BreakpointViewModel(bp)).ToList();

			if(SortState.SortOrder.Count > 0) {
				SortHelper.SortList(sortedBreakpoints, SortState.SortOrder, _comparers, "Address");
			}

			Breakpoints.Replace(sortedBreakpoints);
			Selection.SelectIndexes(selectedIndexes, Breakpoints.Count);
		}

		public void RefreshBreakpointList()
		{
			foreach(BreakpointViewModel bp in Breakpoints) {
				bp.Refresh();
			}
		}

		private int? GetSelectedAddress()
		{
			if(Selection.SelectedItems.Count != 1 || Selection.SelectedItem is not BreakpointViewModel vm || !vm.Breakpoint.SupportsExec) {
				return null;
			}
			if(vm.Breakpoint.MemoryType == MemoryType.Pc98Memory) {
				return unchecked((int)vm.Breakpoint.StartAddress);
			}
			int address = vm.Breakpoint.GetRelativeAddress();
			return address >= 0 ? address : null;
		}

		private void GoToSelection()
		{
			if(GetSelectedAddress() is int address) {
				_scrollToAddress?.Invoke(address);
			}
		}

		private bool CanViewSelectionInMemory()
		{
			if(Selection.SelectedItems.Count != 1 || Selection.SelectedItem is not BreakpointViewModel vm) {
				return false;
			}
			Breakpoint bp = vm.Breakpoint;
			return bp.MemoryType != MemoryType.Pc98Memory || bp.StartAddress < DebugApi.GetMemorySize(bp.MemoryType);
		}

		private void ViewSelectionInMemory()
		{
			if(Selection.SelectedItem is BreakpointViewModel vm) {
				MemoryToolsWindow.ShowInMemoryTools(vm.Breakpoint.MemoryType, (int)vm.Breakpoint.StartAddress);
			}
		}

		public void InitContextMenu(Control parent)
		{
			var goTo = new ContextMenuAction {
				ActionType = ActionType.GoToLocation,
				Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_GoToLocation),
				IsEnabled = () => GetSelectedAddress().HasValue,
				OnClick = GoToSelection
			};
			var viewMemory = new ContextMenuAction {
				ActionType = ActionType.ViewInMemoryViewer,
				Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_ViewInMemoryViewer),
				IsEnabled = CanViewSelectionInMemory,
				OnClick = ViewSelectionInMemory
			};

			AddDisposables(DebugShortcutManager.CreateContextMenu(parent, new object[] {
				new ContextMenuAction() {
					ActionType = ActionType.AddBreakpoint,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_Add),
					OnClick = () => {
						Breakpoint bp = new Breakpoint() { BreakOnRead = true, BreakOnWrite = true, BreakOnExec = true, CpuType = CpuType };
						BreakpointEditWindow.EditBreakpoint(bp, parent);
					}
				},

				new ContextMenuAction() {
					ActionType = ActionType.AddForbidBreakpoint,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_AddForbid),
					OnClick = () => {
						Breakpoint bp = new Breakpoint() { Forbid = true, CpuType = CpuType };
						BreakpointEditWindow.EditBreakpoint(bp, parent);
					}
				},

				new ContextMenuSeparator(),

				new ContextMenuAction() {
					ActionType = ActionType.Edit,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_Edit),
					IsEnabled = () => Selection.SelectedItems.Count == 1,
					OnClick = () => {
						if(Selection.SelectedItem is BreakpointViewModel vm) {
							BreakpointEditWindow.EditBreakpoint(vm.Breakpoint, parent);
						}
					}
				},

				new ContextMenuAction() {
					ActionType = ActionType.Delete,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_Delete),
					IsEnabled = () => Selection.SelectedItems.Count > 0,
					OnClick = () => {
						List<Breakpoint> selectedBps = Selection.SelectedItems.Cast<BreakpointViewModel>().Select(vm => vm.Breakpoint).ToList();
						BreakpointManager.RemoveBreakpoints(selectedBps);
					}
				},

				new ContextMenuSeparator(),

				new ContextMenuAction() {
					ActionType = ActionType.EnableBreakpoint,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_EnableBreakpoint),
					IsEnabled = () => Selection.SelectedItems.Any(bp => bp?.Breakpoint.Enabled == false),
					OnClick = () => {
						List<Breakpoint> selectedBps = Selection.SelectedItems.Cast<BreakpointViewModel>().Select(vm => vm.Breakpoint).ToList();
						foreach(Breakpoint bp in selectedBps) {
							bp.Enabled = true;
						}
						BreakpointManager.RefreshBreakpoints();
					}
				},

				new ContextMenuAction() {
					ActionType = ActionType.DisableBreakpoint,
					Shortcut = () => ConfigManager.Config.Debug.Shortcuts.Get(DebuggerShortcut.BreakpointList_DisableBreakpoint),
					IsEnabled = () => Selection.SelectedItems.Any(bp => bp?.Breakpoint.Enabled == true),
					OnClick = () => {
						List<Breakpoint> selectedBps = Selection.SelectedItems.Cast<BreakpointViewModel>().Select(vm => vm.Breakpoint).ToList();
						foreach(Breakpoint bp in selectedBps) {
							bp.Enabled = false;
						}
						BreakpointManager.RefreshBreakpoints();
					}
				},

				new ContextMenuSeparator(),

				goTo,
				viewMemory,
			}));
		}
	}

	public class BreakpointViewModel : INotifyPropertyChanged
	{
		public Breakpoint Breakpoint { get; set; }
		public string TypeDisplay => Breakpoint.ToReadableType();
		public string AddressDisplay => Breakpoint.GetAddressString(true);

		public event PropertyChangedEventHandler? PropertyChanged;

		public void Refresh()
		{
			PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(TypeDisplay)));
			PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(AddressDisplay)));
		}

		public BreakpointViewModel(Breakpoint bp)
		{
			Breakpoint = bp;
		}
	}
}
