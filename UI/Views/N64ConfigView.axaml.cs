using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Mesen.Config;
using Mesen.ViewModels;

namespace Mesen.Views;

public class N64ConfigView : UserControl
{
	public N64ConfigView()
	{
		AvaloniaXamlLoader.Load(this);
	}

	private void UseNative(object sender, RoutedEventArgs e)
	{
		(DataContext as N64ConfigViewModel)?.ApplyVideoPreset(N64ResolutionScale.Native);
	}

	private void UseHd(object sender, RoutedEventArgs e)
	{
		(DataContext as N64ConfigViewModel)?.ApplyVideoPreset(N64ResolutionScale.Quadruple);
	}
}
