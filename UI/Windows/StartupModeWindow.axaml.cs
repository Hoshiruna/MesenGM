using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using System;

namespace Mesen.Windows;

public class StartupModeWindow : MesenWindow
{
	public event Action<StartupMode>? ModeSelected;

	public StartupModeWindow()
	{
		AvaloniaXamlLoader.Load(this);
	}

	private void StartConsole(object? sender, RoutedEventArgs e) => ModeSelected?.Invoke(StartupMode.Console);
	private void StartPc98(object? sender, RoutedEventArgs e) => ModeSelected?.Invoke(StartupMode.Pc98);
}
