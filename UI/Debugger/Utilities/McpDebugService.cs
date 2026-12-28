using Mesen.Debugger.Disassembly;
using Mesen.Interop;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Mesen.Debugger.Utilities
{
	internal sealed class McpDebugService
	{
		private const string ServerName = "Mesen2-MCP";
		private const string LatestProtocolVersion = "2025-06-18";
		private const int MaxMemoryTransfer = 4096;
		private const int MaxTraceRows = 1000;
		private const int MaxBreakpoints = 1000;
		private const int MaxSearchResults = 1000;
		private const int MaxSearchPattern = 256;

		// Searches read the region in overlapping chunks instead of one buffer so a
		// multi-megabyte ROM does not need a matching managed allocation.
		private const int SearchChunkSize = 65536;

		// Debugger calls run on a worker so a request that blocks inside the
		// emulator cannot wedge the connection for the rest of the session.
		private const int ToolTimeoutMs = 10000;
		private const int ToolQueueTimeoutMs = 15000;

		private static readonly HashSet<string> SupportedProtocolVersions = new(StringComparer.Ordinal) {
			"2024-11-05",
			"2025-03-26",
			LatestProtocolVersion
		};

		private readonly SemaphoreSlim _toolGate = new(1, 1);

		public string HandleRequest(string body)
		{
			JsonObject? request;
			try {
				request = JsonNode.Parse(body) as JsonObject;
			} catch {
				return MakeJsonRpcError(null, -32700, "Parse error");
			}

			if(request == null || request["jsonrpc"] is not JsonValue jsonRpc || !jsonRpc.TryGetValue(out string? version) || version != "2.0") {
				return MakeJsonRpcError(null, -32600, "Invalid JSON-RPC request");
			}

			if(!request.ContainsKey("id")) {
				return "{}";
			}

			JsonNode? id = request["id"]?.DeepClone();
			if(id == null) {
				return MakeJsonRpcError(null, -32600, "JSON-RPC request IDs cannot be null");
			}

			try {
				string? method = request["method"]?.GetValue<string>();
				JsonObject? parameters = request["params"] as JsonObject;

				// initialize, ping, and tools/list never touch the debugger, so they
				// stay outside the gate and always answer immediately.
				return method switch {
					"initialize" => HandleInitialize(id, parameters),
					"ping" => MakeJsonRpcResult(id, new JsonObject()),
					"tools/list" => HandleToolsList(id),
					"tools/call" => RunToolCall(id, parameters),
					_ => MakeJsonRpcError(id, -32601, $"Unknown method: {method}")
				};
			} catch(Exception ex) {
				return MakeJsonRpcError(id, -32603, $"Internal error: {ex.Message}");
			}
		}

		// Runs one tool call with a timeout. Concurrent bridges are serialized here
		// because Mesen's debugger state is global.
		private string RunToolCall(JsonNode id, JsonObject? parameters)
		{
			if(!_toolGate.Wait(ToolQueueTimeoutMs)) {
				return MakeJsonRpcError(id, -32603, "Another debugger tool call is still running. Try again in a moment.");
			}

			// The worker gets its own copy of the id because a JsonNode cannot be
			// attached to two response objects.
			JsonNode workerId = id.DeepClone();
			Task<string> call = Task.Run(() => HandleToolsCall(workerId, parameters));
			if(call.Wait(ToolTimeoutMs)) {
				_toolGate.Release();
				try {
					return call.Result;
				} catch(Exception ex) {
					return MakeJsonRpcError(id, -32603, $"Internal error: {ex.Message}");
				}
			}

			// The call is stuck inside the emulator. Hold the gate until it finishes
			// so later requests fail fast instead of piling up behind it.
			call.ContinueWith(_ => _toolGate.Release(), TaskScheduler.Default);
			return MakeJsonRpcError(id, -32603, $"Mesen did not answer within {ToolTimeoutMs / 1000} seconds. The emulator may be paused in the debugger or busy; check Mesen, then try again.");
		}

		private static string HandleInitialize(JsonNode id, JsonObject? parameters)
		{
			string requestedVersion = parameters?["protocolVersion"]?.GetValue<string>() ?? LatestProtocolVersion;
			string protocolVersion = SupportedProtocolVersions.Contains(requestedVersion) ? requestedVersion : LatestProtocolVersion;

			return MakeJsonRpcResult(id, new JsonObject {
				["protocolVersion"] = protocolVersion,
				["capabilities"] = new JsonObject {
					["tools"] = new JsonObject { ["listChanged"] = false }
				},
				["serverInfo"] = new JsonObject {
					["name"] = ServerName,
					["version"] = "1.4.0"
				},
				["instructions"] = "Use get_rom_info first to discover the loaded system, CPU type identifiers, and memory region identifiers."
			});
		}

		private static string HandleToolsList(JsonNode id)
		{
			JsonArray tools = new() {
				(JsonNode)MakeToolDef(
					"debugger_status",
					"Report the Mesen emulator and debugger state.",
					EmptySchema(),
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_rom_info",
					"Get information about the loaded ROM plus the CPU and memory region identifiers available to debugger tools.",
					EmptySchema(),
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_cpu_state",
					"Read CPU registers for SNES, NES, Game Boy, Mega Drive, or PC-98. Other CPUs return the program counter.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU.")
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_ppu_state",
					"Read current video timing for SNES, NES, Game Boy, or Mega Drive. On Mega Drive, scanline and cycle are raw VDP counters.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU.")
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_genesis_vdp_state",
					"Read the last submitted Mega Drive frame's VDP state, sprite table, and sprite cache. Set scanline for sprite mappings and horizontal scroll fetches. Set include_hscroll_writes to trace changes to that line's scroll words.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["scanline"] = IntegerProperty("Active-display VDP scanline. Omit it to skip sprite mapping and horizontal scroll fetches.", minimum: 0, maximum: GenesisVdpDebugApi.MaxScanline),
							["include_hscroll_writes"] = BooleanProperty("Include VRAM changes to the two horizontal scroll words fetched on scanline. Requires scanline.", defaultValue: false),
							["sprite_offset"] = IntegerProperty("First sprite table index to return.", minimum: 0, maximum: GenesisVdpDebugApi.MaxSprites - 1, defaultValue: 0),
							["sprite_count"] = IntegerProperty("Maximum number of sprite table entries to return. Use zero for only VDP state or scanline fetches.", minimum: 0, maximum: GenesisVdpDebugApi.MaxSprites, defaultValue: 20)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_screen",
					"Capture the most recently rendered frame as a PNG image. The result contains an image content block plus width, height, and frame count. By default the image is the console's native output; set apply_video_filter to include the user's scale/NTSC filter.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["apply_video_filter"] = BooleanProperty("Apply the emulator's current video filter (scale filters, NTSC, etc.) before encoding. False returns the native-resolution frame.", defaultValue: false),
							["include_base64"] = BooleanProperty("Also place the base64 PNG in the structured result for clients that ignore image content blocks.", defaultValue: false)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_memory_range",
					$"Read up to {MaxMemoryTransfer} bytes from a Mesen memory region.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("memory_type", "start_address", "length"),
						["properties"] = new JsonObject {
							["memory_type"] = IntegerProperty("MemoryType identifier."),
							["start_address"] = IntegerProperty("First byte address.", minimum: 0),
							["length"] = IntegerProperty("Number of bytes to read.", minimum: 1, maximum: MaxMemoryTransfer),
							["format"] = StringProperty(
								"How to encode the bytes. \"hex\" returns an unspaced uppercase hex string, \"base64\" is the most compact, and \"bytes\" returns a JSON array of integers.",
								defaultValue: "hex",
								allowedValues: new[] { "hex", "base64", "bytes" }
							)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"search_memory",
					$"Find a byte pattern in a Mesen memory region. The pattern is hex bytes with ?? as a single-byte wildcard, for example \"A9 00 8D ?? 20\". Whitespace is optional, so \"A9008D\" works too.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("memory_type", "pattern"),
						["properties"] = new JsonObject {
							["memory_type"] = IntegerProperty("MemoryType identifier."),
							["pattern"] = StringProperty($"Hex byte pattern, up to {MaxSearchPattern} bytes, using ?? for any byte."),
							["start_address"] = IntegerProperty("First address to search. Defaults to 0.", minimum: 0, defaultValue: 0),
							["end_address"] = IntegerProperty("Last address to search. Defaults to the end of the region."),
							["max_results"] = IntegerProperty("Maximum match addresses to return.", minimum: 1, maximum: MaxSearchResults, defaultValue: 100)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"set_memory",
					$"Write up to {MaxMemoryTransfer} bytes to a Mesen memory region. Supply the bytes as either hex or data.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("memory_type", "address"),
						["properties"] = new JsonObject {
							["memory_type"] = IntegerProperty("MemoryType identifier."),
							["address"] = IntegerProperty("First byte address.", minimum: 0),
							["hex"] = StringProperty("Bytes to write as a hex string, for example \"A9 00 8D\" or \"A9008D\". Use this or data, not both."),
							["data"] = new JsonObject {
								["type"] = "array",
								["minItems"] = 1,
								["maxItems"] = MaxMemoryTransfer,
								["items"] = IntegerProperty("Byte value.", minimum: 0, maximum: 255)
							}
						}
					},
					readOnly: false,
					destructive: true,
					idempotent: true
				),
				(JsonNode)MakeToolDef(
					"get_disassembly",
					"Disassemble code around an address, defaulting to the program counter. PC-98 decodes forward from the linear address in the current code segment.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU."),
							["address"] = IntegerProperty("Address to disassemble.", minimum: 0),
							["line_count"] = IntegerProperty("Maximum disassembly rows.", minimum: 1, maximum: 100, defaultValue: 20)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_address_mapping",
					"Translate a Mega Drive CPU address to its current ROM or RAM offset. Pass a physical memory_type to translate in the other direction.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("address"),
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Defaults to the 68000."),
							["memory_type"] = IntegerProperty("Source memory type. Defaults to the selected CPU bus."),
							["address"] = IntegerProperty("Source address or physical offset.", minimum: 0)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_callstack",
					"Read the selected CPU's tracked calls and interrupts.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Defaults to the main CPU."),
							["max_count"] = IntegerProperty("Maximum frames to return, keeping the newest.", minimum: 1, maximum: DebugApi.CallstackBufferSize, defaultValue: 64)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"set_trace_enabled",
					"Enable or disable execution tracing for one CPU. Recorded rows are retained.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("enabled"),
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Defaults to the main CPU."),
							["enabled"] = new JsonObject { ["type"] = "boolean" }
						}
					},
					readOnly: false,
					idempotent: true
				),
				(JsonNode)MakeToolDef(
					"get_trace_tail",
					"Read recent execution trace rows. Select a CPU to read its buffer, including rows recorded before tracing was disabled.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to read the combined trace of enabled CPUs."),
							["count"] = IntegerProperty("Maximum rows to return.", minimum: 1, maximum: MaxTraceRows, defaultValue: 100),
							["offset"] = IntegerProperty("Row offset from the newest entry in the selected trace.", minimum: 0, defaultValue: 0)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"get_debug_events",
					"Get recent debugger events for one CPU when an event log is available.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU."),
							["max_count"] = IntegerProperty("Maximum events to return.", minimum: 1, maximum: MaxTraceRows, defaultValue: 100)
						}
					},
					readOnly: true
				),
				(JsonNode)MakeToolDef(
					"set_breakpoints",
					"Replace all debugger breakpoints. Breakpoint flags are Read=1, Write=2, Execute=4, and Forbid=8.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("breakpoints"),
						["properties"] = new JsonObject {
							["breakpoints"] = new JsonObject {
								["type"] = "array",
								["maxItems"] = MaxBreakpoints,
								["items"] = new JsonObject {
									["type"] = "object",
									["required"] = StringArray("address"),
									["properties"] = new JsonObject {
										["type"] = IntegerProperty("BreakpointTypeFlags value.", minimum: 1, maximum: 15, defaultValue: (int)BreakpointTypeFlags.Execute),
										["address"] = IntegerProperty("First address.", minimum: 0),
										["end_address"] = IntegerProperty("Last address. Omit it for a single-address breakpoint.", minimum: 0),
										["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU."),
										["memory_type"] = IntegerProperty("MemoryType identifier. Omit it to use the CPU's relative memory."),
										["enabled"] = new JsonObject { ["type"] = "boolean", ["default"] = true },
										["condition"] = new JsonObject { ["type"] = "string", ["maxLength"] = 999 }
									}
								}
							}
						}
					},
					readOnly: false,
					idempotent: true
				),
				(JsonNode)MakeToolDef(
					"step",
					"Step debugger execution. Step types: Step=0, StepOut=1, StepOver=2, CpuCycleStep=3, PpuStep=4, PpuScanline=5, PpuFrame=6, SpecificScanline=7, RunToNmi=8, RunToIrq=9, StepBack=10.",
					new JsonObject {
						["type"] = "object",
						["properties"] = new JsonObject {
							["cpu_type"] = IntegerProperty("CPU type identifier. Omit it to use the loaded system's main CPU."),
							["count"] = IntegerProperty("Instruction count or step-specific value.", minimum: 0, maximum: 1000000, defaultValue: 1),
							["step_type"] = IntegerProperty("StepType identifier.", minimum: 0, maximum: 10, defaultValue: 0)
						}
					},
					readOnly: false
				),
				(JsonNode)MakeToolDef("resume", "Resume debugger execution.", EmptySchema(), readOnly: false, idempotent: true),
				(JsonNode)MakeToolDef("pause", "Break debugger execution after the current instruction.", EmptySchema(), readOnly: false),
				(JsonNode)MakeToolDef(
					"save_rom",
					"Write the loaded ROM, including any set_memory edits to its ROM regions, to a file. This is the only tool that writes outside the emulator.",
					new JsonObject {
						["type"] = "object",
						["required"] = StringArray("path"),
						["properties"] = new JsonObject {
							["path"] = StringProperty("Absolute path of the file to write. There is no default; an existing file is only replaced when overwrite is true."),
							["as_ips"] = BooleanProperty("Write an IPS patch containing only the edits instead of a full ROM.", defaultValue: false),
							["overwrite"] = BooleanProperty("Allow replacing an existing file.", defaultValue: false),
							["cdl_strip_option"] = IntegerProperty("CdlStripOption value: StripNone=0, StripUnused=1, StripUsed=2.", minimum: 0, maximum: 2, defaultValue: 0)
						}
					},
					readOnly: false,
					destructive: true,
					idempotent: true
				)
			};

			return MakeJsonRpcResult(id, new JsonObject { ["tools"] = tools });
		}

		private static string HandleToolsCall(JsonNode id, JsonObject? parameters)
		{
			string? toolName = parameters?["name"]?.GetValue<string>();
			JsonObject? arguments = parameters?["arguments"] as JsonObject;
			if(string.IsNullOrWhiteSpace(toolName)) {
				return MakeJsonRpcError(id, -32602, "Missing tool name");
			}

			try {
				RomInfo romInfo = EnsureRomLoaded();
				return toolName switch {
					"debugger_status" => ToolSuccess(id, GetDebuggerStatus()),
					"get_rom_info" => ToolSuccess(id, GetRomInfo(romInfo)),
					"get_screen" => GetScreen(id, arguments),
					_ when romInfo.SupportsDebugger == false => ToolError(id, $"The debugger is disabled for {romInfo.ConsoleType}."),
					"get_cpu_state" => ToolSuccess(id, GetCpuState(arguments)),
					"get_ppu_state" => ToolSuccess(id, GetPpuState(arguments)),
					"get_genesis_vdp_state" => ToolSuccess(id, GetGenesisVdpState(romInfo.ConsoleType, arguments)),
					"get_memory_range" => ToolSuccess(id, GetMemoryRange(arguments)),
					"search_memory" => ToolSuccess(id, SearchMemory(arguments)),
					"set_memory" => ToolSuccess(id, SetMemory(arguments)),
					"get_disassembly" => ToolSuccess(id, GetDisassembly(arguments)),
					"get_address_mapping" => ToolSuccess(id, GetAddressMapping(arguments)),
					"get_callstack" => ToolSuccess(id, GetCallstack(arguments)),
					"set_trace_enabled" => ToolSuccess(id, SetTraceEnabled(arguments)),
					"get_trace_tail" => ToolSuccess(id, GetTraceTail(arguments)),
					"get_debug_events" => ToolSuccess(id, GetDebugEvents(arguments)),
					"set_breakpoints" => ToolSuccess(id, SetBreakpoints(arguments)),
					"step" => ToolSuccess(id, Step(arguments)),
					"resume" => ToolSuccess(id, Resume()),
					"pause" => ToolSuccess(id, Pause()),
					"save_rom" => ToolSuccess(id, SaveRom(arguments)),
					_ => MakeJsonRpcError(id, -32602, $"Unknown tool: {toolName}")
				};
			} catch(Exception ex) {
				return ToolError(id, ex.Message);
			}
		}

		private static JsonObject GetDebuggerStatus()
		{
			bool debuggerRunning = DebugApi.IsDebuggerRunning();
			return new JsonObject {
				["debugger_running"] = debuggerRunning,
				["emulation_running"] = EmuApi.IsRunning(),
				["execution_stopped"] = debuggerRunning && DebugApi.IsExecutionStopped(),
				["emulation_paused"] = EmuApi.IsPaused(),
				["mesen_version"] = EmuApi.GetMesenVersion().ToString()
			};
		}

		private static JsonObject GetRomInfo(RomInfo romInfo)
		{
			JsonArray cpuTypes = new();
			foreach(CpuType cpuType in romInfo.CpuTypes) {
				cpuTypes.Add((JsonNode)new JsonObject {
					["id"] = (int)cpuType,
					["name"] = cpuType.ToString(),
					["memory_type"] = (int)cpuType.ToMemoryType()
				});
			}

			JsonArray memoryTypes = new();
			if(romInfo.SupportsDebugger) {
				foreach(MemoryType memoryType in Enum.GetValues<MemoryType>()) {
					int size = memoryType == MemoryType.None ? 0 : DebugApi.GetMemorySize(memoryType);
					if(size > 0) {
						memoryTypes.Add((JsonNode)new JsonObject {
							["id"] = (int)memoryType,
							["name"] = memoryType.ToString(),
							["size"] = size
						});
					}
				}
			}

			return new JsonObject {
				["console_type"] = (int)romInfo.ConsoleType,
				["console_type_name"] = romInfo.ConsoleType.ToString(),
				["rom_path"] = romInfo.RomPath,
				["format"] = romInfo.Format.ToString(),
				["cpu_types"] = cpuTypes,
				["memory_types"] = memoryTypes
			};
		}

		private static JsonObject GetCpuState(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			switch(cpuType) {
				case CpuType.I386: {
					Pc98DebugApi.Read(out Pc98CpuState state);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["EAX"] = state.Eax,
						["EBX"] = state.Ebx,
						["ECX"] = state.Ecx,
						["EDX"] = state.Edx,
						["ESI"] = state.Esi,
						["EDI"] = state.Edi,
						["ESP"] = state.Esp,
						["EBP"] = state.Ebp,
						["EIP"] = state.Eip,
						["CS"] = state.Cs,
						["DS"] = state.Ds,
						["ES"] = state.Es,
						["FS"] = state.Fs,
						["GS"] = state.Gs,
						["SS"] = state.Ss,
						["EFLAGS"] = state.Eflags,
						["CS_BASE"] = state.CsBase,
						["CR0"] = state.Cr0,
						["PC"] = state.Pc,
						["cycle_count"] = state.Cycles
					};
				}

				case CpuType.Snes: {
					SnesCpuState state = DebugApi.GetCpuState<SnesCpuState>(cpuType);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["PC"] = state.PC,
						["K"] = state.K,
						["A"] = state.A,
						["X"] = state.X,
						["Y"] = state.Y,
						["SP"] = state.SP,
						["D"] = state.D,
						["DBR"] = state.DBR,
						["PS"] = (int)state.PS,
						["emulation_mode"] = state.EmulationMode,
						["cycle_count"] = state.CycleCount
					};
				}
				case CpuType.Gameboy: {
					GbCpuState state = DebugApi.GetCpuState<GbCpuState>(cpuType);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["PC"] = state.PC,
						["SP"] = state.SP,
						["A"] = state.A,
						["flags"] = state.Flags,
						["B"] = state.B,
						["C"] = state.C,
						["D"] = state.D,
						["E"] = state.E,
						["H"] = state.H,
						["L"] = state.L,
						["halt_counter"] = state.HaltCounter,
						["cycle_count"] = state.CycleCount
					};
				}
				case CpuType.GenesisM68K: {
					var state = DebugApi.GetCpuState<GenesisM68KState>(cpuType);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["PC"] = state.PC,
						["SR"] = state.SR,
						["SP"] = state.A[7],
						["SSP"] = state.SSP,
						["D"] = new JsonArray(state.D.Select(value => (JsonNode?)JsonValue.Create(value)).ToArray()),
						["A"] = new JsonArray(state.A.Select(value => (JsonNode?)JsonValue.Create(value)).ToArray()),
						["cycle_count"] = state.CycleCount,
						["stopped"] = state.Stopped
					};
				}
				case CpuType.GenesisZ80: {
					var state = DebugApi.GetCpuState<GenesisZ80State>(cpuType);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["PC"] = state.PC,
						["SP"] = state.SP,
						["AF"] = state.AF,
						["BC"] = state.BC,
						["DE"] = state.DE,
						["HL"] = state.HL,
						["IX"] = state.IX,
						["IY"] = state.IY,
						["I"] = state.I,
						["R"] = state.R,
						["cycle_count"] = state.CycleCount,
						["halted"] = state.Halted
					};
				}
				case CpuType.Nes: {
					NesCpuState state = DebugApi.GetCpuState<NesCpuState>(cpuType);
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["PC"] = state.PC,
						["SP"] = state.SP,
						["A"] = state.A,
						["X"] = state.X,
						["Y"] = state.Y,
						["PS"] = state.PS,
						["cycle_count"] = state.CycleCount
					};
				}
				default:
					return new JsonObject {
						["cpu_type"] = (int)cpuType,
						["cpu_type_name"] = cpuType.ToString(),
						["program_counter"] = DebugApi.GetProgramCounter(cpuType, false)
					};
			}
		}

		private static JsonObject GetPpuState(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			return cpuType switch {
				CpuType.Snes => MakePpuState(cpuType, DebugApi.GetPpuState<SnesPpuState>(cpuType)),
				CpuType.Gameboy => MakePpuState(cpuType, DebugApi.GetPpuState<GbPpuState>(cpuType)),
				CpuType.Nes => MakePpuState(cpuType, DebugApi.GetPpuState<NesPpuState>(cpuType)),
				CpuType.GenesisM68K or CpuType.GenesisZ80 => GetGenesisPpuState(cpuType),
				_ => throw new ArgumentException($"Structured PPU state is not available for {cpuType}.")
			};
		}

		private static JsonObject GetGenesisPpuState(CpuType cpuType)
		{
			var state = DebugApi.GetPpuState<GenesisVdpTimingState>(cpuType);
			JsonObject result = PpuStateObject(cpuType, state.VCounter, state.HCounter, state.FrameCount);
			result["first_scanline"] = state.FirstScanline;
			result["last_scanline"] = state.LastScanline;
			result["vblank"] = state.VBlank;
			result["hblank"] = state.HBlank;
			result["display_enabled"] = state.DisplayEnable;
			return result;
		}

		private static JsonObject MakePpuState(CpuType cpuType, BaseState state)
		{
			return state switch {
				SnesPpuState snes => PpuStateObject(cpuType, snes.Scanline, snes.Cycle, snes.FrameCount),
				GbPpuState gameboy => PpuStateObject(cpuType, gameboy.Scanline, gameboy.Cycle, gameboy.FrameCount),
				NesPpuState nes => PpuStateObject(cpuType, nes.Scanline, nes.Cycle, nes.FrameCount),
				_ => throw new ArgumentException($"Structured PPU state is not available for {cpuType}.")
			};
		}

		private static JsonObject PpuStateObject(CpuType cpuType, int scanline, uint cycle, uint frameCount)
		{
			return new JsonObject {
				["cpu_type"] = (int)cpuType,
				["cpu_type_name"] = cpuType.ToString(),
				["scanline"] = scanline,
				["cycle"] = cycle,
				["frame_count"] = frameCount
			};
		}

		private static JsonObject GetGenesisVdpState(ConsoleType consoleType, JsonObject? arguments)
		{
			if(consoleType != ConsoleType.Genesis) {
				throw new InvalidOperationException("Load a Mega Drive game before calling get_genesis_vdp_state.");
			}

			int scanline = OptionalInt(arguments, "scanline", -1, 0, GenesisVdpDebugApi.MaxScanline);
			bool includeHscrollWrites = OptionalBool(arguments, "include_hscroll_writes", false);
			if(includeHscrollWrites && scanline < 0) {
				throw new InvalidOperationException("Specify scanline when requesting horizontal scroll writes.");
			}
			int offset = OptionalInt(arguments, "sprite_offset", 0, 0, GenesisVdpDebugApi.MaxSprites - 1);
			int count = OptionalInt(arguments, "sprite_count", 20, 0, GenesisVdpDebugApi.MaxSprites);
			var snapshot = GenesisVdpDebugApi.ReadSnapshot(scanline, includeHscrollWrites)
				?? throw new InvalidOperationException("No Mega Drive VDP snapshot is ready. Let the game render a frame and try again.");
			var state = snapshot.State;

			JsonArray sprites = new();
			int end = Math.Min(offset + count, snapshot.Sprites.Length);
			for(int i = offset; i < end; i++) {
				var sprite = snapshot.Sprites.Span[i];
				JsonObject entry = MakeGenesisVdpSprite(i, sprite.Y, sprite.SizeLink, sprite.Attributes, sprite.X);
				entry["cache"] = new JsonObject {
					["y_raw"] = sprite.CachedY,
					["width_tiles"] = GenesisVdpSpriteFields.WidthTiles(sprite.CachedSizeLink),
					["height_tiles"] = GenesisVdpSpriteFields.HeightTiles(sprite.CachedSizeLink),
					["link"] = GenesisVdpSpriteFields.Link(sprite.CachedSizeLink)
				};
				sprites.Add((JsonNode)entry);
			}

			JsonObject result = new() {
				["frame_count"] = state.FrameCount,
				["width"] = state.Width,
				["height"] = state.Height,
				["h_counter"] = state.HCounter,
				["v_counter"] = state.VCounter,
				["sat_address"] = state.SatAddress,
				["interlace_mode"] = state.InterlaceMode,
				["total_sprites"] = state.SpriteCount,
				["sprite_offset"] = offset,
				["next_sprite_offset"] = count > 0 && end < snapshot.Sprites.Length ? JsonValue.Create(end) : null,
				["sprites"] = sprites
			};
			if(scanline >= 0) {
				JsonArray mappings = new();
				foreach(var mapping in snapshot.Mappings.Span) {
					JsonObject entry = MakeGenesisVdpSprite(mapping.Index, mapping.Y, mapping.SizeLink, mapping.Attributes, mapping.X);
					entry["sat_address"] = mapping.SatAddress;
					mappings.Add((JsonNode)entry);
				}
				result["scanline"] = scanline;
				result["mapping_fetches"] = mappings;
				var hscroll = snapshot.Hscroll;
				result["hscroll_fetch"] = hscroll.Captured != 0 ? new JsonObject {
					["mode"] = hscroll.Mode,
					["vram_mode"] = hscroll.VramMode,
					["h_counter"] = hscroll.HCounter,
					["table_address"] = hscroll.TableAddress,
					["bg_a_address"] = hscroll.EntryAddress,
					["bg_b_address"] = hscroll.EntryAddress + 2,
					["bg_a_raw"] = hscroll.RawA,
					["bg_b_raw"] = hscroll.RawB,
					["bg_a_frame_end_raw"] = hscroll.FrameEndRawA,
					["bg_b_frame_end_raw"] = hscroll.FrameEndRawB
				} : null;
			}
			if(includeHscrollWrites) {
				JsonArray changes = new();
				foreach(var change in snapshot.HscrollWrites.Span) {
					changes.Add((JsonNode)MakeGenesisHscrollWrite(change));
				}
				result["hscroll_writes"] = changes;
				result["hscroll_writes_truncated"] = snapshot.HscrollWritesTruncated;
			}
			return result;
		}

		private static JsonObject MakeGenesisHscrollWrite(GenesisVdpDebugHscrollWrite change)
		{
			JsonObject entry = new() {
				["address"] = change.Address,
				["before_raw"] = change.Before,
				["after_raw"] = change.After,
				["v_counter"] = change.VCounter,
				["h_counter"] = change.HCounter,
				["during_vdp_scanline"] = change.InScanline != 0,
				["before_fetch"] = change.BeforeFetch != 0,
				["source"] = change.Source switch {
					GenesisVdpDebugWriteSource.CpuDataPort => "cpu_data_port",
					GenesisVdpDebugWriteSource.DmaLoad => "dma_load",
					GenesisVdpDebugWriteSource.DmaFill => "dma_fill",
					GenesisVdpDebugWriteSource.DmaCopy => "dma_copy",
					_ => "unknown_fifo"
				}
			};
			if(change.Source is GenesisVdpDebugWriteSource.DmaLoad or GenesisVdpDebugWriteSource.DmaCopy) {
				entry["source_address"] = change.SourceAddress;
			}
			return entry;
		}

		private static JsonObject MakeGenesisVdpSprite(int index, ushort y, ushort sizeLink, ushort attributes, ushort x)
		{
			return new JsonObject {
				["index"] = index,
				["x"] = GenesisVdpSpriteFields.XOnScreen(x),
				["x_raw"] = x,
				["y_raw"] = y,
				["size_link_raw"] = sizeLink,
				["attributes_raw"] = attributes,
				["width_tiles"] = GenesisVdpSpriteFields.WidthTiles(sizeLink),
				["height_tiles"] = GenesisVdpSpriteFields.HeightTiles(sizeLink),
				["link"] = GenesisVdpSpriteFields.Link(sizeLink),
				["tile"] = GenesisVdpSpriteFields.Tile(attributes),
				["palette"] = GenesisVdpSpriteFields.Palette(attributes),
				["priority"] = GenesisVdpSpriteFields.Priority(attributes)
			};
		}

		private static string GetScreen(JsonNode id, JsonObject? arguments)
		{
			bool applyVideoFilter = OptionalBool(arguments, "apply_video_filter", false);
			bool includeBase64 = OptionalBool(arguments, "include_base64", false);

			byte[]? png = EmuApi.GetScreenshotPng(applyVideoFilter);
			if(png == null) {
				throw new InvalidOperationException("No rendered frame is available yet. Let the emulator run at least one frame, then try again.");
			}

			(int width, int height) = ReadPngDimensions(png);
			CpuType cpuType = GetCpuType(null);
			JsonObject data = new() {
				["width"] = width,
				["height"] = height,
				["mime_type"] = "image/png",
				["byte_length"] = png.Length,
				["video_filter_applied"] = applyVideoFilter,
				["frame_count"] = EmuApi.GetTimingInfo(cpuType).FrameCount,
				["emulation_paused"] = EmuApi.IsPaused()
			};

			string base64 = Convert.ToBase64String(png);
			if(includeBase64) {
				data["png_base64"] = base64;
			}
			return ToolSuccessWithImage(id, data, base64, "image/png");
		}

		// PNG files start with an 8-byte signature followed by the IHDR chunk, whose
		// data holds the big-endian width and height.
		private static (int Width, int Height) ReadPngDimensions(byte[] png)
		{
			if(png.Length < 24) {
				throw new InvalidOperationException("The screenshot data is not a valid PNG.");
			}
			int width = (png[16] << 24) | (png[17] << 16) | (png[18] << 8) | png[19];
			int height = (png[20] << 24) | (png[21] << 16) | (png[22] << 8) | png[23];
			return (width, height);
		}

		private static JsonObject GetMemoryRange(JsonObject? arguments)
		{
			MemoryType memoryType = GetMemoryType(arguments, "memory_type");
			int startAddress = RequiredInt(arguments, "start_address", 0, Int32.MaxValue);
			int length = RequiredInt(arguments, "length", 1, MaxMemoryTransfer);
			string format = OptionalString(arguments, "format", "hex");
			if(format != "hex" && format != "base64" && format != "bytes") {
				throw new ArgumentException("format must be hex, base64, or bytes.");
			}
			ValidateMemoryRange(memoryType, startAddress, length);

			byte[] bytes = DebugApi.GetMemoryValues(memoryType, (uint)startAddress, (uint)(startAddress + length - 1));
			JsonObject result = new() {
				["memory_type"] = (int)memoryType,
				["memory_type_name"] = memoryType.ToString(),
				["start_address"] = startAddress,
				["length"] = bytes.Length,
				["format"] = format
			};

			// Only one encoding is emitted. Returning several costs a large multiple
			// of the data size for no extra information.
			if(format == "hex") {
				result["hex"] = Convert.ToHexString(bytes);
			} else if(format == "base64") {
				result["base64"] = Convert.ToBase64String(bytes);
			} else {
				JsonArray values = new();
				foreach(byte value in bytes) {
					values.Add((JsonNode)value);
				}
				result["bytes"] = values;
			}
			return result;
		}

		private static JsonObject SearchMemory(JsonObject? arguments)
		{
			MemoryType memoryType = GetMemoryType(arguments, "memory_type");
			int memorySize = DebugApi.GetMemorySize(memoryType);
			(byte[] pattern, bool[] mask) = ParseSearchPattern(RequiredString(arguments, "pattern"));
			int startAddress = OptionalInt(arguments, "start_address", 0, 0, Int32.MaxValue);
			int endAddress = OptionalInt(arguments, "end_address", memorySize - 1, 0, Int32.MaxValue);
			int maxResults = OptionalInt(arguments, "max_results", 100, 1, MaxSearchResults);

			endAddress = Math.Min(endAddress, memorySize - 1);
			if(startAddress > endAddress) {
				throw new ArgumentException($"start_address must not be past end_address ({endAddress}).");
			}

			JsonArray addresses = new();
			bool truncated = false;
			int lastStart = endAddress - pattern.Length + 1;
			int chunkStart = startAddress;
			while(chunkStart <= lastStart && !truncated) {
				// Chunks overlap by pattern.Length - 1 bytes so a match straddling a
				// chunk boundary is still found.
				int chunkEnd = (int)Math.Min((long)chunkStart + SearchChunkSize - 1, endAddress);
				byte[] chunk = DebugApi.GetMemoryValues(memoryType, (uint)chunkStart, (uint)chunkEnd);
				int limit = chunk.Length - pattern.Length;
				for(int offset = 0; offset <= limit; offset++) {
					if(MatchesPattern(chunk, offset, pattern, mask)) {
						addresses.Add((JsonNode)(chunkStart + offset));
						if(addresses.Count >= maxResults) {
							truncated = true;
							break;
						}
					}
				}
				chunkStart = chunkEnd - pattern.Length + 2;
			}

			return new JsonObject {
				["memory_type"] = (int)memoryType,
				["memory_type_name"] = memoryType.ToString(),
				["pattern_length"] = pattern.Length,
				["searched_start"] = startAddress,
				["searched_end"] = endAddress,
				["match_count"] = addresses.Count,
				["truncated"] = truncated,
				["addresses"] = addresses
			};
		}

		private static JsonObject SetMemory(JsonObject? arguments)
		{
			MemoryType memoryType = GetMemoryType(arguments, "memory_type");
			int address = RequiredInt(arguments, "address", 0, Int32.MaxValue);
			byte[] bytes = ReadWriteBytes(arguments);
			ValidateMemoryRange(memoryType, address, bytes.Length);

			DebugApi.SetMemoryValues(memoryType, (uint)address, bytes, bytes.Length);
			return new JsonObject {
				["success"] = true,
				["bytes_written"] = bytes.Length
			};
		}

		private static JsonObject SaveRom(JsonObject? arguments)
		{
			RomInfo romInfo = EnsureRomLoaded();
			// The format list is duplicated from SaveRomActionHelper rather than shared
			// because that helper reads MainWindowViewModel, and tool calls run on a
			// worker thread.
			if(!IsSaveRomSupported(romInfo.Format)) {
				throw new InvalidOperationException($"Saving is not supported for {romInfo.Format} ROMs.");
			}

			string path = RequiredString(arguments, "path");
			if(!Path.IsPathRooted(path)) {
				throw new ArgumentException("path must be an absolute path.");
			}
			bool asIps = OptionalBool(arguments, "as_ips", false);
			bool overwrite = OptionalBool(arguments, "overwrite", false);
			CdlStripOption stripOption = (CdlStripOption)OptionalInt(arguments, "cdl_strip_option", 0, 0, 2);

			string? directory = Path.GetDirectoryName(path);
			if(string.IsNullOrEmpty(directory) || !Directory.Exists(directory)) {
				throw new ArgumentException($"Directory does not exist: {directory}");
			}
			// Refusing to clobber also stops this from replacing the ROM that is
			// currently loaded unless the caller explicitly asks for it.
			if(File.Exists(path) && !overwrite) {
				throw new ArgumentException($"{path} already exists. Pass overwrite=true to replace it.");
			}

			if(!DebugApi.SaveRomToDisk(path, asIps, stripOption)) {
				throw new InvalidOperationException("Mesen could not write the file. Check the path and its permissions.");
			}

			return new JsonObject {
				["success"] = true,
				["path"] = path,
				["as_ips"] = asIps,
				["bytes_written"] = new FileInfo(path).Length
			};
		}

		private static bool IsSaveRomSupported(RomFormat format)
		{
			return format switch {
				RomFormat.Sfc => true,
				RomFormat.Gb => true,
				RomFormat.Gbs => true,
				RomFormat.iNes => true,
				RomFormat.VsDualSystem => true,
				RomFormat.VsSystem => true,
				RomFormat.Pce => true,
				RomFormat.Sms => true,
				RomFormat.Sg => true,
				RomFormat.ColecoVision => true,
				RomFormat.Gba => true,
				RomFormat.Ws => true,
				_ => false
			};
		}

		private static JsonObject GetDisassembly(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			int lineCount = OptionalInt(arguments, "line_count", 20, 1, 100);
			if(cpuType == CpuType.I386) {
				long start = arguments?["address"]?.GetValue<long>() ?? -1;
				if(start < -1 || start > UInt32.MaxValue) {
					throw new ArgumentException("Address is outside the 32-bit address space.");
				}
				Pc98DebugApi.Line[] listing = Pc98DebugApi.Read(out Pc98CpuState state, start, lineCount);
				JsonArray rows = new();
				foreach(var row in listing) {
					rows.Add((JsonNode)new JsonObject {
						["address"] = row.Address,
						["text"] = row.Text,
						["bytes"] = row.Bytes,
						["size"] = row.Size
					});
				}
				return new JsonObject {
					["cpu_type"] = (int)cpuType,
					["current_pc"] = state.Pc,
					["lines"] = rows
				};
			}
			uint currentPc = DebugApi.GetProgramCounter(cpuType, IsGenesisCpu(cpuType));
			uint address = arguments?["address"] == null
				? currentPc
				: (uint)RequiredInt(arguments, "address", 0, Int32.MaxValue);
			if(IsGenesisCpu(cpuType)) {
				ValidateMemoryRange(cpuType.ToMemoryType(), (int)address, 1);
			}

			int startAddress = DebugApi.GetDisassemblyRowAddress(cpuType, address, -(lineCount / 2));
			if(startAddress < 0) {
				throw new ArgumentException("The requested address cannot be disassembled.");
			}

			CodeLineData[] lines = DebugApi.GetDisassemblyOutput(cpuType, (uint)startAddress, (uint)lineCount);
			JsonArray output = new();
			foreach(CodeLineData line in lines) {
				if(line.Address < 0) {
					continue;
				}
				output.Add((JsonNode)new JsonObject {
					["address"] = line.Address,
					["text"] = line.Text.Trim(),
					["bytes"] = line.ByteCodeStr.Trim(),
					["size"] = line.OpSize
				});
			}

			return new JsonObject {
				["cpu_type"] = (int)cpuType,
				["current_pc"] = currentPc,
				["lines"] = output
			};
		}

		private static JsonObject GetAddressMapping(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			if(!IsGenesisCpu(cpuType)) {
				throw new InvalidOperationException("Load a Mega Drive game before calling get_address_mapping.");
			}

			MemoryType bus = cpuType.ToMemoryType();
			MemoryType sourceType = arguments?["memory_type"] == null ? bus : GetMemoryType(arguments, "memory_type");
			int address = RequiredInt(arguments, "address", 0, Int32.MaxValue);
			ValidateMemoryRange(sourceType, address, 1);
			if(sourceType.IsRelativeMemory() && sourceType != bus) {
				throw new ArgumentException($"Use {bus} for a {cpuType} bus address.");
			}

			AddressInfo source = new() { Type = sourceType, Address = address };
			bool toPhysical = sourceType == bus;
			AddressInfo target = toPhysical ? DebugApi.GetAbsoluteAddress(source) : DebugApi.GetRelativeAddress(source, cpuType);
			bool mapped = target.Address >= 0 && (toPhysical ? target.Type != MemoryType.None && !target.Type.IsRelativeMemory() : target.Type == bus);
			return new JsonObject {
				["cpu_type"] = (int)cpuType,
				["source"] = AddressObject(source),
				["mapping"] = mapped ? AddressObject(target) : null
			};
		}

		private static JsonObject AddressObject(AddressInfo address)
		{
			return new JsonObject {
				["memory_type"] = (int)address.Type,
				["memory_type_name"] = address.Type.ToString(),
				["address"] = address.Address
			};
		}

		private static JsonObject GetCallstack(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			int maxCount = OptionalInt(arguments, "max_count", 64, 1, DebugApi.CallstackBufferSize);
			if(!DebugApi.GetDebuggerFeatures(cpuType).CallStack) {
				throw new InvalidOperationException($"Call stack tracking is unavailable for {cpuType}.");
			}

			JsonArray output = new();
			foreach(StackFrameInfo frame in DebugApi.GetCallstack(cpuType).TakeLast(maxCount)) {
				output.Add(item: new JsonObject {
					["source"] = frame.Source,
					["target"] = frame.Target,
					["return_address"] = frame.Return,
					["return_stack_pointer"] = frame.ReturnStackPointer,
					["flags"] = frame.Flags.ToString()
				});
			}

			return new JsonObject { ["cpu_type"] = (int)cpuType, ["frames"] = output };
		}

		private static JsonObject SetTraceEnabled(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			bool enabled = arguments?["enabled"]?.GetValue<bool>() ?? throw new ArgumentException("Missing enabled flag.");
			if(!DebugApi.SetTraceEnabled(cpuType, enabled)) {
				throw new InvalidOperationException($"Execution tracing is unavailable for {cpuType}.");
			}
			return new JsonObject { ["cpu_type"] = (int)cpuType, ["enabled"] = enabled };
		}

		private static JsonObject GetTraceTail(JsonObject? arguments)
		{
			int count = OptionalInt(arguments, "count", 100, 1, MaxTraceRows);
			int offset = OptionalInt(arguments, "offset", 0, 0, Int32.MaxValue);
			CpuType? cpuType = arguments?["cpu_type"] == null ? null : GetCpuType(arguments);
			TraceRow[] rows = DebugApi.GetExecutionTrace((uint)offset, (uint)count, cpuType);
			JsonArray lines = new();
			foreach(TraceRow row in rows) {
				byte[] byteCode = row.GetByteCode();
				StringBuilder hex = new();
				for(int index = 0; index < byteCode.Length; index++) {
					if(index > 0) {
						hex.Append(' ');
					}
					hex.Append(byteCode[index].ToString("X2"));
				}
				lines.Add((JsonNode)new JsonObject {
					["cpu_type"] = (int)row.Type,
					["pc"] = row.ProgramCounter,
					["text"] = row.GetOutput(),
					["bytes"] = hex.ToString()
				});
			}

			return new JsonObject {
				["count"] = lines.Count,
				["lines"] = lines
			};
		}

		private static JsonObject GetDebugEvents(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			int maxCount = OptionalInt(arguments, "max_count", 100, 1, MaxTraceRows);
			if(IsGenesisCpu(cpuType)) {
				throw new InvalidOperationException("The Mega Drive event log is unavailable. Use get_trace_tail for CPU execution or get_genesis_vdp_state for VDP activity.");
			}
			DebugEventInfo[] events = DebugApi.GetDebugEvents(cpuType);
			JsonArray output = new();
			for(int index = 0; index < Math.Min(events.Length, maxCount); index++) {
				DebugEventInfo debugEvent = events[index];
				output.Add((JsonNode)new JsonObject {
					["type"] = debugEvent.Type.ToString(),
					["pc"] = debugEvent.ProgramCounter,
					["scanline"] = debugEvent.Scanline,
					["cycle"] = debugEvent.Cycle,
					["breakpoint_id"] = debugEvent.BreakpointId
				});
			}

			return new JsonObject {
				["cpu_type"] = (int)cpuType,
				["count"] = output.Count,
				["events"] = output
			};
		}

		private static JsonObject SetBreakpoints(JsonObject? arguments)
		{
			JsonArray values = arguments?["breakpoints"] as JsonArray ?? throw new ArgumentException("Missing breakpoints array.");
			if(values.Count > MaxBreakpoints) {
				throw new ArgumentException($"At most {MaxBreakpoints} breakpoints can be set at once.");
			}

			InteropBreakpoint[] breakpoints = new InteropBreakpoint[values.Count];
			for(int index = 0; index < values.Count; index++) {
				JsonObject value = values[index] as JsonObject ?? throw new ArgumentException($"Breakpoint {index} is not an object.");
				CpuType cpuType = GetCpuType(value);
				MemoryType memoryType = value["memory_type"] == null
					? cpuType.ToMemoryType()
					: GetMemoryType(value, "memory_type");
				if(IsGenesisCpu(cpuType)) {
					if(memoryType.IsRelativeMemory() && memoryType != cpuType.ToMemoryType()) {
						throw new ArgumentException($"Breakpoint {index} uses the wrong bus for {cpuType}.");
					}
					if(memoryType == MemoryType.GenesisVdpVram) {
						throw new ArgumentException($"Breakpoint {index}: Mega Drive VRAM breakpoints are unavailable. A CPU bus breakpoint can watch the VDP ports.");
					}
				}
				int startAddress = RequiredInt(value, "address", 0, Int32.MaxValue);
				int endAddress = OptionalInt(value, "end_address", startAddress, startAddress, Int32.MaxValue);
				long breakpointLength = (long)endAddress - startAddress + 1;
				int typeValue = OptionalInt(value, "type", (int)BreakpointTypeFlags.Execute, 1, 15);
				BreakpointTypeFlags type = (BreakpointTypeFlags)typeValue;
				BreakpointTypeFlags allowed = BreakpointTypeFlags.Read | BreakpointTypeFlags.Write | BreakpointTypeFlags.Execute | BreakpointTypeFlags.Forbid;
				if((type & ~allowed) != 0) {
					throw new ArgumentException($"Breakpoint {index} has unsupported type flags.");
				}

				if(cpuType == CpuType.I386 && memoryType != MemoryType.Pc98Memory && memoryType != MemoryType.Pc98Port) {
					throw new ArgumentException("Use the PC-98 low-memory or port region for breakpoints.");
				}
				if(memoryType == MemoryType.Pc98Port && (type & BreakpointTypeFlags.Execute) != 0) {
					throw new ArgumentException("An I/O port cannot have an execution breakpoint.");
				}
				// Execute addresses are linear. Data watchpoints are limited to the exposed physical region.
				if(memoryType != MemoryType.Pc98Memory || type != BreakpointTypeFlags.Execute) {
					ValidateMemoryRange(memoryType, startAddress, breakpointLength);
				}

				byte[] conditionBuffer = new byte[1000];
				string condition = value["condition"]?.GetValue<string>()?.Replace('\r', ' ').Replace('\n', ' ').Trim() ?? "";
				byte[] conditionBytes = Encoding.UTF8.GetBytes(condition);
				if(conditionBytes.Length >= conditionBuffer.Length) {
					throw new ArgumentException($"Breakpoint {index} condition is too long after UTF-8 encoding.");
				}
				Array.Copy(conditionBytes, conditionBuffer, conditionBytes.Length);

				breakpoints[index] = new InteropBreakpoint {
					Id = index,
					CpuType = cpuType,
					MemoryType = memoryType,
					Type = type,
					StartAddress = startAddress,
					EndAddress = endAddress,
					Enabled = value["enabled"]?.GetValue<bool>() ?? true,
					MarkEvent = false,
					IgnoreDummyOperations = false,
					Condition = conditionBuffer
				};
			}

			DebugApi.SetBreakpoints(breakpoints, (uint)breakpoints.Length);
			return new JsonObject {
				["success"] = true,
				["breakpoints_set"] = breakpoints.Length
			};
		}

		private static JsonObject Step(JsonObject? arguments)
		{
			CpuType cpuType = GetCpuType(arguments);
			int count = OptionalInt(arguments, "count", 1, 0, 1000000);
			int stepTypeValue = OptionalInt(arguments, "step_type", 0, 0, 10);
			StepType stepType = (StepType)stepTypeValue;
			if(!Enum.IsDefined(stepType)) {
				throw new ArgumentException($"Unknown step_type value: {stepTypeValue}.");
			}

			if(IsGenesisCpu(cpuType)) {
				ValidateGenesisStep(cpuType, stepType, count);
			}
			if(cpuType == CpuType.I386 && stepType != StepType.Step && stepType != StepType.PpuFrame) {
				throw new ArgumentException("PC-98 supports instruction and frame stepping.");
			}
			DebugApi.Step(cpuType, count, stepType);
			return new JsonObject {
				["success"] = true,
				["cpu_type"] = (int)cpuType,
				["step_type"] = (int)stepType,
				["count"] = count
			};
		}

		private static JsonObject Resume()
		{
			EnsureRomLoaded();
			DebugApi.InitializeDebugger();
			DebugApi.ResumeExecution();
			return new JsonObject { ["success"] = true };
		}

		private static JsonObject Pause()
		{
			CpuType cpuType = GetCpuType(null);
			DebugApi.Step(cpuType, 1, StepType.Step);
			return new JsonObject {
				["success"] = true,
				["cpu_type"] = (int)cpuType
			};
		}

		private static void ValidateGenesisStep(CpuType cpuType, StepType stepType, int count)
		{
			DebuggerFeatures features = DebugApi.GetDebuggerFeatures(cpuType);
			bool supported = stepType switch {
				StepType.CpuCycleStep => features.CpuCycleStep,
				StepType.RunToNmi => features.RunToNmi,
				StepType.RunToIrq => features.RunToIrq,
				StepType.StepBack => features.StepBack,
				StepType.StepOver => features.StepOver,
				StepType.StepOut => features.StepOut,
				_ => true
			};
			if(!supported) {
				throw new ArgumentException($"{stepType} is unavailable for {cpuType}.");
			}
			if(stepType is (StepType.Step or StepType.PpuStep or StepType.PpuScanline or StepType.PpuFrame) && count == 0) {
				throw new ArgumentException($"{stepType} requires a positive count.");
			}
			if(stepType == StepType.SpecificScanline) {
				var state = DebugApi.GetPpuState<GenesisVdpTimingState>(cpuType);
				bool inRange = state.FirstScanline <= state.LastScanline
					? count >= state.FirstScanline && count <= state.LastScanline
					: count <= state.LastScanline || (count >= state.FirstScanline && count <= 0x1FF);
				if(!inRange) {
					throw new ArgumentException("The VDP cannot reach that scanline in its current mode. See first_scanline and last_scanline in get_ppu_state.");
				}
			}
		}

		private static bool IsGenesisCpu(CpuType cpuType) => cpuType is CpuType.GenesisM68K or CpuType.GenesisZ80;

		private static CpuType GetCpuType(JsonObject? arguments)
		{
			RomInfo romInfo = EnsureRomLoaded();
			CpuType cpuType = arguments?["cpu_type"] == null
				? romInfo.ConsoleType.GetMainCpuType()
				: (CpuType)RequiredInt(arguments, "cpu_type", Byte.MinValue, Byte.MaxValue);
			if(!Enum.IsDefined(cpuType)) {
				throw new ArgumentException($"Unknown CPU type: {(int)cpuType}.");
			}
			if(!romInfo.CpuTypes.Contains(cpuType)) {
				throw new ArgumentException($"CPU type {cpuType} is not available for the loaded ROM.");
			}
			return cpuType;
		}

		private static MemoryType GetMemoryType(JsonObject? arguments, string name)
		{
			EnsureRomLoaded();
			int value = RequiredInt(arguments, name, 0, Int32.MaxValue);
			MemoryType memoryType = (MemoryType)value;
			if(!Enum.IsDefined(memoryType) || memoryType == MemoryType.None) {
				throw new ArgumentException($"Unknown memory type: {value}.");
			}
			if(DebugApi.GetMemorySize(memoryType) <= 0) {
				throw new ArgumentException($"Memory type {memoryType} is not available for the loaded ROM.");
			}
			return memoryType;
		}

		private static RomInfo EnsureRomLoaded()
		{
			RomInfo romInfo = EmuApi.GetRomInfo();
			if(romInfo.Format == RomFormat.Unknown) {
				throw new InvalidOperationException("No ROM is loaded.");
			}
			return romInfo;
		}

		private static void ValidateMemoryRange(MemoryType memoryType, int startAddress, long length)
		{
			int memorySize = DebugApi.GetMemorySize(memoryType);
			long endAddress = (long)startAddress + length;
			if(startAddress < 0 || length < 1 || endAddress > memorySize) {
				throw new ArgumentException($"Memory range exceeds {memoryType} (size {memorySize}).");
			}
		}

		private static byte[] ReadWriteBytes(JsonObject? arguments)
		{
			JsonArray? data = arguments?["data"] as JsonArray;
			string? hex = arguments?["hex"]?.GetValue<string>();
			if(data != null && !string.IsNullOrWhiteSpace(hex)) {
				throw new ArgumentException("Provide either hex or data, not both.");
			}

			byte[] bytes;
			if(!string.IsNullOrWhiteSpace(hex)) {
				bytes = ParseHexBytes(hex);
			} else if(data != null) {
				bytes = new byte[data.Count];
				for(int index = 0; index < data.Count; index++) {
					int value = data[index]?.GetValue<int>() ?? throw new ArgumentException($"Data item {index} is missing.");
					if(value < 0 || value > 255) {
						throw new ArgumentException($"Data item {index} is outside the byte range.");
					}
					bytes[index] = (byte)value;
				}
			} else {
				throw new ArgumentException("Missing hex or data argument.");
			}

			if(bytes.Length < 1 || bytes.Length > MaxMemoryTransfer) {
				throw new ArgumentException($"Between 1 and {MaxMemoryTransfer} bytes must be written.");
			}
			return bytes;
		}

		private static byte[] ParseHexBytes(string hex)
		{
			string packed = new(hex.Where(character => !Char.IsWhiteSpace(character)).ToArray());
			if(packed.Length % 2 != 0) {
				throw new ArgumentException("hex must contain an even number of hex digits.");
			}
			try {
				return Convert.FromHexString(packed);
			} catch(FormatException) {
				throw new ArgumentException("hex contains a character that is not a hex digit.");
			}
		}

		// Returns the pattern bytes plus a mask where false means "any byte here".
		private static (byte[] Pattern, bool[] Mask) ParseSearchPattern(string pattern)
		{
			List<byte> bytes = new();
			List<bool> mask = new();
			string packed = new(pattern.Where(character => !Char.IsWhiteSpace(character)).ToArray());
			if(packed.Length % 2 != 0) {
				throw new ArgumentException("pattern must contain an even number of characters per byte.");
			}

			for(int index = 0; index < packed.Length; index += 2) {
				string pair = packed.Substring(index, 2);
				if(pair == "??" || pair == "**") {
					bytes.Add(0);
					mask.Add(false);
				} else if(Byte.TryParse(pair, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out byte value)) {
					bytes.Add(value);
					mask.Add(true);
				} else {
					throw new ArgumentException($"'{pair}' is not a hex byte or a ?? wildcard.");
				}
			}

			if(bytes.Count < 1) {
				throw new ArgumentException("pattern is empty.");
			}
			if(bytes.Count > MaxSearchPattern) {
				throw new ArgumentException($"pattern must be {MaxSearchPattern} bytes or fewer.");
			}
			if(!mask.Contains(true)) {
				throw new ArgumentException("pattern must contain at least one non-wildcard byte.");
			}
			return (bytes.ToArray(), mask.ToArray());
		}

		private static bool MatchesPattern(byte[] buffer, int offset, byte[] pattern, bool[] mask)
		{
			for(int index = 0; index < pattern.Length; index++) {
				if(mask[index] && buffer[offset + index] != pattern[index]) {
					return false;
				}
			}
			return true;
		}

		private static string RequiredString(JsonObject? arguments, string name)
		{
			string? value = arguments?[name]?.GetValue<string>();
			if(string.IsNullOrWhiteSpace(value)) {
				throw new ArgumentException($"Missing required argument: {name}.");
			}
			return value;
		}

		private static string OptionalString(JsonObject? arguments, string name, string defaultValue)
		{
			string? value = arguments?[name]?.GetValue<string>();
			return string.IsNullOrWhiteSpace(value) ? defaultValue : value;
		}

		private static bool OptionalBool(JsonObject? arguments, string name, bool defaultValue)
		{
			return arguments?[name] == null ? defaultValue : arguments[name]!.GetValue<bool>();
		}

		private static int RequiredInt(JsonObject? arguments, string name, int minimum, int maximum)
		{
			if(arguments?[name] == null) {
				throw new ArgumentException($"Missing required argument: {name}.");
			}
			return RangedInt(arguments[name]!.GetValue<int>(), name, minimum, maximum);
		}

		private static int OptionalInt(JsonObject? arguments, string name, int defaultValue, int minimum, int maximum)
		{
			return arguments?[name] == null
				? defaultValue
				: RangedInt(arguments[name]!.GetValue<int>(), name, minimum, maximum);
		}

		private static int RangedInt(int value, string name, int minimum, int maximum)
		{
			if(value < minimum || value > maximum) {
				throw new ArgumentException($"{name} must be between {minimum} and {maximum}.");
			}
			return value;
		}

		private static JsonObject MakeToolDef(
			string name,
			string description,
			JsonObject inputSchema,
			bool readOnly,
			bool destructive = false,
			bool idempotent = false
		)
		{
			return new JsonObject {
				["name"] = name,
				["description"] = description,
				["inputSchema"] = inputSchema,
				["outputSchema"] = new JsonObject {
					["type"] = "object",
					["additionalProperties"] = true
				},
				["annotations"] = new JsonObject {
					["readOnlyHint"] = readOnly,
					["destructiveHint"] = destructive,
					["idempotentHint"] = idempotent,
					["openWorldHint"] = false
				}
			};
		}

		private static JsonObject EmptySchema()
		{
			return new JsonObject {
				["type"] = "object",
				["properties"] = new JsonObject()
			};
		}

		private static JsonObject IntegerProperty(
			string description,
			int? minimum = null,
			int? maximum = null,
			int? defaultValue = null
		)
		{
			JsonObject property = new() {
				["type"] = "integer",
				["description"] = description
			};
			if(minimum.HasValue) {
				property["minimum"] = minimum.Value;
			}
			if(maximum.HasValue) {
				property["maximum"] = maximum.Value;
			}
			if(defaultValue.HasValue) {
				property["default"] = defaultValue.Value;
			}
			return property;
		}

		private static JsonObject StringProperty(
			string description,
			string? defaultValue = null,
			string[]? allowedValues = null
		)
		{
			JsonObject property = new() {
				["type"] = "string",
				["description"] = description
			};
			if(defaultValue != null) {
				property["default"] = defaultValue;
			}
			if(allowedValues != null) {
				property["enum"] = StringArray(allowedValues);
			}
			return property;
		}

		private static JsonObject BooleanProperty(string description, bool defaultValue)
		{
			return new JsonObject {
				["type"] = "boolean",
				["description"] = description,
				["default"] = defaultValue
			};
		}

		private static JsonArray StringArray(params string[] values)
		{
			JsonArray array = new();
			foreach(string value in values) {
				array.Add((JsonNode)value);
			}
			return array;
		}

		private static string ToolSuccess(JsonNode id, JsonObject data)
		{
			string text = data.ToJsonString();
			return MakeJsonRpcResult(id, new JsonObject {
				["content"] = new JsonArray {
					(JsonNode)new JsonObject {
						["type"] = "text",
						["text"] = text
					}
				},
				["structuredContent"] = data,
				["isError"] = false
			});
		}

		// Like ToolSuccess, but the image travels as an MCP image content block so
		// clients can display it, while the JSON text block keeps the metadata.
		private static string ToolSuccessWithImage(JsonNode id, JsonObject data, string base64Image, string mimeType)
		{
			string text = data.ToJsonString();
			return MakeJsonRpcResult(id, new JsonObject {
				["content"] = new JsonArray {
					(JsonNode)new JsonObject {
						["type"] = "image",
						["data"] = base64Image,
						["mimeType"] = mimeType
					},
					(JsonNode)new JsonObject {
						["type"] = "text",
						["text"] = text
					}
				},
				["structuredContent"] = data,
				["isError"] = false
			});
		}

		private static string ToolError(JsonNode id, string message)
		{
			return MakeJsonRpcResult(id, new JsonObject {
				["content"] = new JsonArray {
					(JsonNode)new JsonObject {
						["type"] = "text",
						["text"] = message
					}
				},
				["isError"] = true
			});
		}

		private static string MakeJsonRpcResult(JsonNode id, JsonObject result)
		{
			return new JsonObject {
				["jsonrpc"] = "2.0",
				["id"] = id,
				["result"] = result
			}.ToJsonString();
		}

		private static string MakeJsonRpcError(JsonNode? id, int code, string message)
		{
			return new JsonObject {
				["jsonrpc"] = "2.0",
				["id"] = id,
				["error"] = new JsonObject {
					["code"] = code,
					["message"] = message
				}
			}.ToJsonString();
		}
	}
}
