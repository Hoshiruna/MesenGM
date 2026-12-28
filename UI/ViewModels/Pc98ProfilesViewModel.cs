using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using System;
using System.Collections.ObjectModel;
using System.Linq;

namespace Mesen.ViewModels;

public partial class Pc98ProfilesViewModel : DisposableViewModel
{
	public ObservableCollection<Pc98Profile> Profiles { get; } = new();
	[ObservableProperty] public partial Pc98Profile? Selected { get; set; }
	[ObservableProperty] public partial Pc98ConfigViewModel? Editor { get; private set; }
	public bool CanImport => MainWindowViewModel.Instance.IsPc98;

	public Pc98ProfilesViewModel()
	{
		foreach(Pc98Profile profile in ConfigManager.Config.Pc98Profiles) {
			Profiles.Add(profile.Clone());
		}

		Guid? active = MainWindowViewModel.Instance.ActivePc98Profile?.Id;
		Selected = Profiles.FirstOrDefault(p => p.Id == active) ?? Profiles.FirstOrDefault();
		if(Selected == null) {
			AddMachine();
		}
	}

	partial void OnSelectedChanged(Pc98Profile? value)
	{
		Editor?.Dispose();
		Editor = value == null ? null : new Pc98ConfigViewModel(value);
	}

	public void AddMachine()
	{
		int index = 1;
		while(Profiles.Any(p => p.Name == $"PC-98 {index}")) {
			index++;
		}
		var profile = new Pc98Profile {
			Name = $"PC-98 {index}",
			Settings = ConfigManager.Config.Pc98.Clone()
		};
		profile.Settings.DiskOverlay = true;
		Profiles.Add(profile);
		Selected = profile;
	}

	public void ImportMachine()
	{
		if(Selected == null || !CanImport) {
			return;
		}
		Selected.Settings = MainWindowViewModel.Instance.Pc98Settings.Clone();
		Selected.Settings.DiskOverlay = true;
		Selected.Drives = Pc98Drives.FromMachine();
		Editor?.Dispose();
		Editor = new Pc98ConfigViewModel(Selected);
	}

	public void RemoveMachine()
	{
		if(Selected != null) {
			int index = Profiles.IndexOf(Selected);
			Profiles.RemoveAt(index);
			Selected = Profiles.Count == 0 ? null : Profiles[Math.Min(index, Profiles.Count - 1)];
		}
	}

	public bool Save()
	{
		var names = new System.Collections.Generic.HashSet<string>(StringComparer.OrdinalIgnoreCase);
		foreach(Pc98Profile profile in Profiles) {
			profile.Name = profile.Name.Trim();
			if(profile.Name.Length == 0 || !names.Add(profile.Name)) {
				Selected = profile;
				return false;
			}
		}
		ConfigManager.Config.Pc98Profiles = Profiles.ToList();
		ConfigManager.Config.Save();
		return true;
	}

	protected override void DisposeView()
	{
		Editor?.Dispose();
		base.DisposeView();
	}
}
