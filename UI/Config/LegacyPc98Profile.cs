using System;

namespace Mesen.Config;

public class LegacyPc98Profile
{
	public Guid Id { get; set; }
	public string Name { get; set; } = "";
	public Pc98Config Settings { get; set; } = new();
	public Pc98Drives Drives { get; set; } = new();
}
