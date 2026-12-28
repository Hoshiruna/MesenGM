using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using Mesen.ViewModels;
using System;
using System.Linq;

namespace Mesen.Debugger.StatusViews;

public record Pc98Register(string Name, string Value, bool Changed);
public record Pc98Flag(string Name, bool Set);

public partial class Pc98StatusViewModel : ViewModelBase
{
	private static readonly (string Name, int Bit)[] FlagBits = {
		("CF", 0),
		("PF", 2),
		("AF", 4),
		("ZF", 6),
		("SF", 7),
		("TF", 8),
		("IF", 9),
		("DF", 10),
		("OF", 11)
	};

	[ObservableProperty]
	public partial Pc98Register[] Registers { get; private set; } = Array.Empty<Pc98Register>();
	[ObservableProperty]
	public partial Pc98Flag[] Flags { get; private set; } = Array.Empty<Pc98Flag>();

	public void Update(Pc98CpuState cpu)
	{
		Pc98Register Reg(string name, uint value, string format = "X8")
		{
			string text = value.ToString(format);
			Pc98Register? previous = Registers.FirstOrDefault(reg => reg.Name == name);
			return new Pc98Register(name, text, previous != null && previous.Value != text);
		}

		Registers = [
			Reg("EAX", cpu.Eax),
			Reg("EBX", cpu.Ebx),
			Reg("ECX", cpu.Ecx),
			Reg("EDX", cpu.Edx),
			Reg("ESI", cpu.Esi),
			Reg("EDI", cpu.Edi),
			Reg("ESP", cpu.Esp),
			Reg("EBP", cpu.Ebp),
			Reg("EIP", cpu.Eip),
			Reg("EFLAGS", cpu.Eflags),
			Reg("CR0", cpu.Cr0),
			Reg("PC", cpu.Pc),
			Reg("CS", cpu.Cs, "X4"),
			Reg("DS", cpu.Ds, "X4"),
			Reg("ES", cpu.Es, "X4"),
			Reg("FS", cpu.Fs, "X4"),
			Reg("GS", cpu.Gs, "X4"),
			Reg("SS", cpu.Ss, "X4")
		];
		Flags = FlagBits.Select(flag => new Pc98Flag(flag.Name, (cpu.Eflags & (1u << flag.Bit)) != 0)).ToArray();
	}
}
