using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Debugger.Disassembly;
using Mesen.Interop;
using Mesen.ViewModels;
using System;
using System.Linq;

namespace Mesen.Debugger.ViewModels;

public partial class Pc98DisassemblyViewModel : ViewModelBase
{
	private sealed class ListingStyle : BaseStyleProvider
	{
		public uint? ProgramCounter { get; set; }
		public uint? Selection { get; set; }

		public ListingStyle() : base(CpuType.I386) { }

		public void SetByteWidth(int bytes) => ByteCodeStringLength = Math.Max(6, bytes) * 3 - 1;
		public override bool IsLineActive(CodeLineData line, int lineIndex) => (uint)line.Address == ProgramCounter;
		public override bool IsLineFocused(CodeLineData line, int lineIndex) => (uint)line.Address == Selection;
		public override bool IsLineSelected(CodeLineData line, int lineIndex) => IsLineFocused(line, lineIndex);
	}

	private readonly ListingStyle _style = new();
	private CodeLineData[] _listing = Array.Empty<CodeLineData>();

	public BaseStyleProvider StyleProvider => _style;
	public DebuggerConfig Config => ConfigManager.Config.Debug.Debugger;
	public uint? SelectedAddress => _style.Selection;
	public bool IsEmpty => _listing.Length == 0;
	public int MaxScroll => Math.Max(0, _listing.Length - Math.Max(1, VisibleRows - 1));

	[ObservableProperty]
	public partial CodeLineData[] Lines { get; private set; } = Array.Empty<CodeLineData>();
	[ObservableProperty]
	public partial int VisibleRows { get; set; }
	[ObservableProperty]
	public partial int ScrollPosition { get; set; }

	partial void OnVisibleRowsChanged(int value)
	{
		OnPropertyChanged(nameof(MaxScroll));
		ScrollPosition = Math.Min(ScrollPosition, MaxScroll);
	}

	partial void OnScrollPositionChanged(int value) => RefreshLines();

	private static CodeLineData ToCodeLine(Pc98DebugApi.Line row)
	{
		int address = unchecked((int)row.Address);
		return new CodeLineData(CpuType.I386) {
			Address = address,
			AbsoluteAddress = new AddressInfo { Address = address, Type = MemoryType.Pc98Memory },
			ByteCode = row.ByteCode,
			OpSize = row.Size,
			Text = row.Text,
			Flags = LineFlags.VerifiedCode
		};
	}

	public Pc98CpuState Read(long address, bool paused)
	{
		// Decode once per snapshot so scrolling keeps the same CS descriptor and page tables.
		var rows = Pc98DebugApi.Read(out Pc98CpuState cpu, address, 100);
		_listing = Array.ConvertAll(rows, ToCodeLine);

		_style.ProgramCounter = paused ? cpu.Pc : null;
		_style.Selection = rows.Length > 0 ? rows[0].Address : null;
		_style.SetByteWidth(rows.Length > 0 ? rows.Max(row => row.Size) : 0);
		OnPropertyChanged(nameof(IsEmpty));
		OnPropertyChanged(nameof(MaxScroll));
		ScrollPosition = 0;
		RefreshLines();
		return cpu;
	}

	public void ClearProgramCounter()
	{
		_style.ProgramCounter = null;
		RefreshLines();
	}

	public void RefreshLines() => Lines = _listing[Math.Clamp(ScrollPosition, 0, MaxScroll)..];

	public void Select(uint address)
	{
		_style.Selection = address;
		RefreshLines();
	}

	public void MoveSelection(int delta)
	{
		if(IsEmpty) {
			return;
		}

		int index = Array.FindIndex(_listing, line => (uint)line.Address == SelectedAddress);
		index = Math.Clamp(index + delta, 0, _listing.Length - 1);
		int pageSize = Math.Max(1, VisibleRows - 1);
		ScrollPosition = Math.Clamp(ScrollPosition, Math.Max(0, index - pageSize + 1), index);
		Select((uint)_listing[index].Address);
	}

	public static void ToggleBreakpoint(uint address, MemoryType memory, BreakpointTypeFlags type)
	{
		foreach(Breakpoint bp in BreakpointManager.GetBreakpoints(CpuType.I386)) {
			if(!bp.IsSingleAddress || bp.AnyAddress || !String.IsNullOrEmpty(bp.Condition)) {
				continue;
			}
			if(bp.MemoryType == memory && bp.StartAddress == address && bp.Type == type) {
				BreakpointManager.RemoveBreakpoint(bp);
				return;
			}
		}

		BreakpointManager.AddBreakpoint(new Breakpoint {
			CpuType = CpuType.I386,
			MemoryType = memory,
			StartAddress = address,
			EndAddress = address,
			BreakOnExec = type == BreakpointTypeFlags.Execute,
			BreakOnRead = type == BreakpointTypeFlags.Read,
			BreakOnWrite = type == BreakpointTypeFlags.Write
		});
	}
}
