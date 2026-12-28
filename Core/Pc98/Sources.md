# PC-98 source and licenses

The PC-98 hardware is derived from [AZO234/NP2kai](https://github.com/AZO234/NP2kai/tree/5939e0c6d5985c4c08fc70f289a83290e5d3e6f7) at commit `5939e0c6d5985c4c08fc70f289a83290e5d3e6f7` on `wx_alpha`. The Core project compiles the machine, device drivers and CPU directly. The port ships without an external emulator, firmware or disk images.

## Module ownership and source history

| MesenGM module | Source and responsibility |
| --- | --- |
| [Pc98Console](Pc98Console.cpp) and [Pc98Machine](Pc98Machine.cpp) | Implement the Mesen console interface, select the active machine, manage boot and reset, and publish frames and samples. |
| [Pc98Board](System/Pc98Board.c) and [Pc98Hardware](System/Pc98Hardware.c) | Allocate the CPU, RAM, chipset, sound, video, communications and storage state together. Hardware drivers borrow these fields through the current device context. |
| [Pc98Scheduler](System/Pc98Scheduler.cpp) and [Pc98Execution](System/Pc98Execution.c) | Replace the event loop in nevent.c and pccore.c. Schedule relative deadlines, preserve equal-deadline order and stop at the end of each display frame. |
| [Pc98MemoryManager](Pc98MemoryManager.cpp), [Pc98AddressSpace](System/Pc98AddressSpace.cpp) and [Pc98IoBus](System/Pc98IoBus.cpp) | Adapt i386c/cpumem.c, ia32/paging.c and io/iocore.c. Register Mesen memory regions, switch BIOS and graphics banks and report physical bus and port accesses to the debugger. |
| [Pc98Pic](System/Pc98Pic.cpp), [Pc98Pit](System/Pc98Pit.cpp), [Pc98Dma](System/Pc98Dma.cpp) and [Pc98Rtc](System/Pc98Rtc.cpp) | Implement interrupt, timer, DMA and calendar behavior derived from io/pic.c, io/pit.c, io/dmac.c, mem/dmax86.c and io/upd4990.c. |
| [Pc98Video](System/Pc98Video.cpp) and [Pc98Devices](System/Pc98Devices.c) | Adapt the pccore.c display events, compose the text and graphics layers and expose the RGB565 surface and input signals to the drivers. [Hardware/vram](Hardware/vram/) retains the rasterizers. |
| [Pc98DiskController](Pc98DiskController.cpp) and [Pc98Drives](System/Pc98Drives.cpp) | Manage media changes, write protection and snapshot eligibility. Drive binding and seek delays come from fdd/diskdrv.c and fdd/fdd_mtr.c. [Hardware/diskimage](Hardware/diskimage/) retains the image readers. |
| [Pc98DiskOverlay](Pc98DiskOverlay.cpp) and [Pc98MediaHistory](Pc98MediaHistory.cpp) | Store changed blocks and remember which images the user selected for each drive. |
| [Pc98Audio](System/Pc98Audio.cpp) and [Pc98FmTimer](System/Pc98FmTimer.cpp) | Adapt sound/sound.c and sound/opntimer.c to the synchronous Mesen mixer. [Hardware/sound](Hardware/sound/) retains the chip generators. |
| [Pc98Cpu](System/Pc98Cpu.cpp) and [Hardware/Cpu](Hardware/Cpu/) | Adapt the pccore.c execution loop and i386c interpreter. The machine owns the instruction tables, registers and translation caches. Decoder reads are bounded to 15 instruction bytes. The x87 handlers select SoftFloat or the no-FPU path. |
| [Pc98ControlManager](Pc98ControlManager.cpp) and [Pc98Debugger](Pc98Debugger.cpp) | Route keyboard, pointer and controller input, breakpoints, trace, register reads and disassembly through the machine. |
| [Pc98State](Pc98State.cpp), [Pc98Snapshot](System/Pc98Snapshot.c), [Pc98Sections](System/Pc98Sections.inc) and [statsave](Hardware/statsave.c) | Use a bounded memory stream and a checkpoint for failed restores. Restore the drive selection, disk changes, event deadlines and device buffers. Rebuild DMA and PCI callbacks from device assignments. The section IDs and callback tables come from statsave.c and statsave.tbl. |
| [Pc98Host](Pc98Host.cpp) and [Hardware/Host](Hardware/Host/) | Provide UTF-8 file opening and monotonic time. The adapted sdl/dosio.c, commng.c and cmmidi.c use the machine firmware directory and MIDI settings. Host serial output is disabled. |
| [SoftFloat](../../Utilities/Math/SoftFloat/) | Utilities builds Berkeley SoftFloat 3 from the upstream i386c/ia32/instructions/fpu/softfloat3 directory with its original platform configuration and notices. |

Only one PC-98 machine may be active in a process. The private C entry points select the active hardware context. The SoftFloat environment and some generator tables are shared. Interop calls the console and machine interfaces.

The port uses the hardware configuration in [compiler.h](System/compiler.h) and [compiler_base.h](Hardware/compiler_base.h). It drops the standalone window, frontend clock, optional host seek sounds, HAXM, SDL and libretro loops, unused display adapters and inactive sound backends. CP932 source comments were converted to UTF-8. Seven source files in the pinned upstream archive already had replacement characters in comments. These remain in the port. Individual source headers and component license files remain with the derived code.

## Disks, reset and save states

Use **Game → PC-98** to inspect the hard disk, change either floppy or the CD, and toggle keyboard capture. With keyboard capture enabled, pause before using Mesen shortcuts.

Soft reset keeps the current disks and the Mesen clock. Power cycling starts a new board with the current drives, including empty slots. Reopen the game to switch disk storage modes.

The default storage mode opens the base image for reading. PC-98 writes changed 4 KiB blocks to `PC98-<id>.cow` in the configured Saves folder when you eject a disk, power cycle, switch games or close the game normally. The ID depends on the image path, size and modification time. Moving or editing the base image changes that ID. Keep the original image and its matching file together when backing up. Loading an older state also restores its disk contents, including an empty set of changes.

Floppy write protection defaults to on. Disable it before inserting a writable game or save disk. With separate storage off, writes go directly to writable images and previous overlay changes stay separate. Mesen disables snapshots and rewind while a writable image is mounted in direct mode.

Version 3 PC-98 snapshots allow 160 MiB of device data and 128 MiB of disk changes across all drives. They require matching hardware settings, storage mode and image metadata. Older read-only floppy snapshots require the original disks and no pending changes. The local `PC98-<id>.media` file records identifiers for selections made from the drive menu, scoped to the boot image, drive and write protection. If it is missing, insert each required disk manually before loading. CD identity includes the data file used by the image reader.

MIDI allows manual states. External output cannot be rewound, so MIDI disables rewind. Run-ahead is disabled for PC-98. The history viewer needs a second board and is unavailable.

### Manual regression checks

Use disposable image copies for direct-write checks.

| Scenario | Expected result |
| --- | --- |
| Read a sector on D88 A, replace it with D88 B, then read the same track and sector | The bytes come from B. A truncated replacement leaves the previous disk accessible. |
| Mount two floppies, save, swap one and eject the other, then load | Both original selections and write protection return. Repeat after closing and reopening the game. |
| Write to an HDD and a writable floppy, save, write different bytes and reload | Both disks show the saved bytes. After a normal exit and restart the base files remain unchanged in separate storage mode. |
| Save before the first write, write data, close the game, reopen and restore the earlier state | The changed sectors revert and stay reverted after another restart. |
| Reset while holding a key, then power cycle with a replacement boot disk | The keyboard responds after release. Both operations preserve the selected disk. |
| Save during a disk transfer, load while paused, then resume | The saved image is visible while paused and the transfer continues without restarting the machine. |
| Change the backing image or truncate a snapshot, then try to load | Mesen reports the failure and the current session remains usable. |
| Rewind with MIDI off and change disks afterwards | Playback resumes from the selected point. Rewind history restarts when a new disk is mounted. |

## Maintenance and redistribution

Run `python Core/Pc98/CheckSources.py` from the repository root to check project coverage, object names, snapshot identifiers, configuration layout and UI labels without compiling. The script uses the Python standard library.

Keep [Core.vcxproj](../Core.vcxproj) and [Core.vcxproj.filters](../Core.vcxproj.filters) aligned with this directory. Add independent math sources to [Utilities.vcxproj](../../Utilities/Utilities.vcxproj) and [its filters](../../Utilities/Utilities.vcxproj.filters). The [makefile](../../makefile) discovers sources recursively. Keep hardware feature switches in [compiler.h](System/compiler.h) and isolate hardware headers from the shared C++ precompiled header. Review the state identity when device layouts change.

Preserve [the upstream MIT license](Licenses/LICENSE), [NP2 and component notices](Licenses/), and notices within individual source files. The IA-32, FPU and SIMD notices apply to the corresponding files under Hardware/Cpu and the mapping code derived from i386c/cpumem.c in System/Pc98AddressSpace. The LIO notice covers the QuuBee-derived portions of gcircle.c. SoftFloat retains its [copyright and redistribution terms](../../Utilities/Math/SoftFloat/COPYING.txt) and [upstream notices](../../Utilities/Math/SoftFloat/Notices/).

[UI packaging](../../UI/UI.csproj) copies notices to Licenses/NP2kai and Licenses/SoftFloat in the dependency archive. Include both sets of notices when redistributing the native library separately.
