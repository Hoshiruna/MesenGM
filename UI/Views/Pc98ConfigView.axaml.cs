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
		if(sender is Button { Tag: string tag } && int.TryParse(tag, out int slot) && DataContext is Pc98ConfigViewModel model) {
			string? path = await FileDialogHelper.OpenGameFile(this.GetWindow(), Pc98Drives.GetFormats(slot));
			if(path != null) {
				model.Config.Drives.SetDisk(slot, path);
			}
		}
	}

	private void ClearDisk(object? sender, RoutedEventArgs e)
	{
		if(sender is Button { Tag: string tag } && int.TryParse(tag, out int slot) && DataContext is Pc98ConfigViewModel model) {
			model.Config.Drives.SetDisk(slot, "");
		}
	}

	private void ImportDrives(object? sender, RoutedEventArgs e)
	{
		if(DataContext is Pc98ConfigViewModel model && model.CanImportDrives) {
			model.Config.Drives = Pc98Drives.FromMachine();
		}
	}

	public Pc98ConfigView()
	{
		AvaloniaXamlLoader.Load(this);
	}
}
