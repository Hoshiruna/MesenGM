using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Mesen.Utilities;
using Mesen.ViewModels;

namespace Mesen.Windows;

public class Pc98ProfilesWindow : MesenWindow
{
	private readonly Pc98ProfilesViewModel _model = new();

	public Pc98ProfilesWindow()
	{
		AvaloniaXamlLoader.Load(this);
		DataContext = _model;
	}

	private void AddMachine(object? sender, RoutedEventArgs e) => _model.AddMachine();
	private void Cancel(object? sender, RoutedEventArgs e) => Close();
	private void Save(object? sender, RoutedEventArgs e) => Finish(false);
	private void SaveAndStart(object? sender, RoutedEventArgs e) => Finish(true);

	private async void ImportMachine(object? sender, RoutedEventArgs e)
	{
		if(await MesenMsgBox.Show(this, "Pc98Import", MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes) {
			_model.ImportMachine();
		}
	}

	private async void RemoveMachine(object? sender, RoutedEventArgs e)
	{
		if(_model.Selected != null && await MesenMsgBox.Show(this, "Pc98Remove", MessageBoxButtons.YesNo, MessageBoxIcon.Question, _model.Selected.Name) == DialogResult.Yes) {
			_model.RemoveMachine();
		}
	}

	private async void Finish(bool start)
	{
		if(!_model.Save()) {
			await MesenMsgBox.Show(this, "Pc98Name", MessageBoxButtons.OK, MessageBoxIcon.Warning);
			return;
		}
		Close(start ? _model.Selected?.Clone() : null);
	}
}
