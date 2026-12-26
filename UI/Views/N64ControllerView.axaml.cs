using Avalonia.Controls;
using Avalonia.Markup.Xaml;

namespace Mesen.Views;

public class N64ControllerView : UserControl
{
	public N64ControllerView()
	{
		AvaloniaXamlLoader.Load(this);
	}
}
