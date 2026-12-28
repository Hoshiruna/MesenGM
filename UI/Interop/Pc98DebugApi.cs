using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

[StructLayout(LayoutKind.Sequential)]
public struct Pc98CpuState : BaseState
{
	public uint Eax, Ebx, Ecx, Edx, Esi, Edi, Esp, Ebp, Eip;
	public uint Cs, Ds, Es, Fs, Gs, Ss, Eflags, CsBase, Cr0, Cycles;
	public readonly uint Pc => unchecked(CsBase + Eip);
}

internal static class Pc98DebugApi
{
	[StructLayout(LayoutKind.Sequential)]
	private unsafe struct NativeLine
	{
		public uint Address;
		public byte Size;
		public fixed byte Bytes[15];
		public fixed byte Text[256];
	}

	internal readonly record struct Line(uint Address, byte[] ByteCode, string Text)
	{
		public byte Size => (byte)ByteCode.Length;
		public string Bytes => BitConverter.ToString(ByteCode).Replace('-', ' ');
	}

	[DllImport(EmuApi.DllName)]
	private static extern unsafe int ReadPc98Listing(out Pc98CpuState state, long address, NativeLine* lines, int count);

	internal static unsafe Line[] Read(out Pc98CpuState state, long address = -1, int count = 0)
	{
		NativeLine[] buffer = new NativeLine[Math.Clamp(count, 0, 100)];
		fixed(NativeLine* rows = buffer) {
			int length = ReadPc98Listing(out state, address, rows, buffer.Length);
			if(length <= 0) {
				return Array.Empty<Line>();
			}
			Line[] lines = new Line[length];
			for(int i = 0; i < length; i++) {
				NativeLine* row = rows + i;
				byte[] bytes = new ReadOnlySpan<byte>(row->Bytes, row->Size).ToArray();
				string text = Marshal.PtrToStringUTF8((IntPtr)row->Text) ?? "";
				lines[i] = new Line(row->Address, bytes, text);
			}
			return lines;
		}
	}
}
