using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Mesen.Debugger.Controls;
using Mesen.Debugger.ViewModels;
using Mesen.Interop;
using System;
using System.Globalization;
using System.Runtime.InteropServices;
using static Mesen.Debugger.ViewModels.Pc98DebuggerWindowViewModel;

namespace Mesen.Debugger.Windows;

public sealed class Pc98DebuggerWindow : MesenWindow, INotificationHandler
{
	private readonly Pc98DebuggerWindowViewModel _model;
	private readonly TextBox _address;
	private readonly ComboBox _kind;

	public Pc98DebuggerWindow()
	{
		AvaloniaXamlLoader.Load(this);
		_address = this.GetControl<TextBox>("address");
		_kind = this.GetControl<ComboBox>("kind");
		_kind.ItemsSource = new[] { Label("execute"), Label("read"), Label("write"), "IN", "OUT" };
		_kind.SelectedIndex = 0;
		_model = new Pc98DebuggerWindowViewModel(this, FocusAddress);
		DataContext = _model;
	}

	protected override void OnOpened(EventArgs e)
	{
		base.OnOpened(e);
		if(Design.IsDesignMode) {
			return;
		}
		_model.Refresh();
		if(_model.Config.BreakOnOpen && !EmuApi.IsPaused()) {
			DebugApi.Step(CpuType.I386, 1);
		}
	}

	public void ProcessNotification(NotificationEventArgs e)
	{
		switch(e.NotificationType) {
			case ConsoleNotificationType.CodeBreak:
				BreakEvent reason = Marshal.PtrToStructure<BreakEvent>(e.Parameter);
				if(reason.SourceCpu == CpuType.I386) {
					Dispatcher.UIThread.Post(() => OnBreak(reason));
				}
				break;

			case ConsoleNotificationType.DebuggerResumed:
				Dispatcher.UIThread.Post(_model.Resume);
				break;

			case ConsoleNotificationType.StateLoaded:
			case ConsoleNotificationType.GameReset:
				Dispatcher.UIThread.Post(() => _model.Refresh());
				break;

			case ConsoleNotificationType.GameLoaded:
				if(EmuApi.GetRomInfo().Format != RomFormat.Pc98) {
					Dispatcher.UIThread.Post(Close);
				}
				break;
		}
	}

	private void OnBreak(BreakEvent reason)
	{
		if(_model.Disposed) {
			return;
		}
		_model.Refresh(reason: reason);
		if((reason.Source == BreakSource.Pause && _model.Config.BringToFrontOnPause) ||
			(reason.Source == BreakSource.Breakpoint && _model.Config.BringToFrontOnBreak)) {
			Activate();
		}
	}

	private void FocusAddress()
	{
		_address.Focus();
		_address.SelectAll();
	}

	public void ScrollToAddress(uint address)
	{
		_model.Refresh(address);
	}

	private void OnAddressKeyDown(object? sender, KeyEventArgs e)
	{
		if(e.Key == Key.Enter) {
			OnGoToAddress(sender, e);
			e.Handled = true;
		}
	}

	private bool TryReadAddress(out uint address)
	{
		if(UInt32.TryParse(_address.Text, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out address)) {
			return true;
		}
		_model.InvalidAddress = true;
		FocusAddress();
		return false;
	}

	private void OnGoToAddress(object? sender, RoutedEventArgs e)
	{
		if(TryReadAddress(out uint address)) {
			ScrollToAddress(address);
		}
	}

	private void OnToggleBreakpoint(object? sender, RoutedEventArgs e)
	{
		if(!TryReadAddress(out uint address)) {
			return;
		}

		int kind = _kind.SelectedIndex;
		MemoryType memory = kind >= 3 ? MemoryType.Pc98Port : MemoryType.Pc98Memory;
		if(kind < 0 || (kind != 0 && address >= DebugApi.GetMemorySize(memory))) {
			_model.InvalidAddress = true;
			FocusAddress();
			return;
		}

		BreakpointTypeFlags type = kind switch {
			0 => BreakpointTypeFlags.Execute,
			1 or
			3 => BreakpointTypeFlags.Read,
			_ => BreakpointTypeFlags.Write
		};
		_model.InvalidAddress = false;
		Pc98DisassemblyViewModel.ToggleBreakpoint(address, memory, type);
	}

	private void OnRowClicked(DisassemblyViewer sender, RowClickedEventArgs e)
	{
		sender.Focus();
		uint address = unchecked((uint)e.CodeLineData.Address);
		_model.Disassembly.Select(address);
		_model.Address = address.ToString("X8");
		if(e.MarginClicked && e.Properties.IsLeftButtonPressed) {
			_model.ToggleSelectedBreakpoint();
		}
	}

	private void OnListingWheel(object? sender, PointerWheelEventArgs e)
	{
		var code = _model.Disassembly;
		code.ScrollPosition = Math.Clamp(code.ScrollPosition - (int)Math.Round(e.Delta.Y * 3), 0, code.MaxScroll);
		e.Handled = true;
	}

	private void OnListingKeyDown(object? sender, KeyEventArgs e)
	{
		var code = _model.Disassembly;
		int page = Math.Max(1, code.VisibleRows - 1);
		int delta = e.Key switch {
			Key.Up => -1,
			Key.Down => 1,
			Key.PageUp => -page,
			Key.PageDown => page,
			_ => 0
		};
		if(delta != 0) {
			code.MoveSelection(delta);
			_model.Address = code.SelectedAddress?.ToString("X8") ?? "";
			e.Handled = true;
		}
	}
}
