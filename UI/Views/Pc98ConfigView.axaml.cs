using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Mesen.Config;
using Mesen.Utilities;
using Mesen.ViewModels;

namespace Mesen.Views;

public class Pc98ConfigView : UserControl
{
	private async void BrowseDisk(object? sender, RoutedEventArgs e)
	{
		if(sender is Button { Tag: string tag } && int.TryParse(tag, out int slot) && DataContext is Pc98ConfigViewModel { Drives: { } drives }) {
			string? path = await FileDialogHelper.OpenGameFile(this.GetWindow(), Pc98Drives.GetFormats(slot));
			if(path != null) {
				SetDisk(drives, slot, path);
			}
		}
	}

	private void ClearDisk(object? sender, RoutedEventArgs e)
	{
		if(sender is Button { Tag: string tag } && int.TryParse(tag, out int slot) && DataContext is Pc98ConfigViewModel { Drives: { } drives }) {
			SetDisk(drives, slot, "");
		}
	}

	private static void SetDisk(Pc98Drives drives, int slot, string path)
	{
		switch(slot) {
			case 0: drives.Floppy1 = path; break;
			case 1: drives.Floppy2 = path; break;
			case 2: drives.Cd = path; break;
			case 3: drives.HardDisk = path; break;
		}
	}

	public Pc98ConfigView()
	{
		AvaloniaXamlLoader.Load(this);
	}
}
