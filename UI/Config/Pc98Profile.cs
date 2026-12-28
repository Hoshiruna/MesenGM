using CommunityToolkit.Mvvm.ComponentModel;
using System;

namespace Mesen.Config;

public partial class Pc98Profile : BaseConfig<Pc98Profile>
{
	public Guid Id { get; set; } = Guid.NewGuid();
	public string SessionFileName => $"PC-98-{Id:N}.pc98";
	[ObservableProperty] public partial string Name { get; set; } = "";
	public Pc98Config Settings { get; set; } = new();
	public Pc98Drives Drives { get; set; } = new();
}
