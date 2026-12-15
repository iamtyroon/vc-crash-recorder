# CrashRecorder.asi

Crash recorder for **GTA Vice City 1.0** (32-bit `.asi` plugin). When the game dies it
writes a report saying *where* and *what was going on*, instead of vanishing.

Each fatal exception writes to `CrashLogs\` in the game folder:

- `crash_<time>.txt`
  - exception code, faulting module and offset, access-violation address
  - registers and a stack-scan backtrace (heuristic, may include stale entries)
  - free address space and RAM
  - last ~2 minutes of one-per-second samples: player position, free address space, module count
  - all loaded modules and the tail of `cleo.log`
- `crash_<time>.dmp`: minidump for WinDbg / Visual Studio
- `recorder.log`: one line the first time the player position is readable

It only installs a vectored exception handler and one sampling thread. It does not patch or hook the game.

## Examples

- [`examples/sample_crash_report.txt`](examples/sample_crash_report.txt): **sample** of what a crash report looks like. Illustrative; values adapted from a real crash in ModLoader's log, not a report this plugin captured.
- [`examples/real_recorder_log.png`](examples/real_recorder_log.png): a real `recorder.log` from the tested setup.

![sample report](examples/sample_report.png)

## Install

Copy `CrashRecorder.asi` into the game's `scripts\` folder (needs an ASI loader).

## Test it

While the game runs, create an empty `CrashLogs\force_report.txt`. A `TEST REPORT` appears within a second; nothing crashes.

## Build

`build.cmd` (needs [Zig](https://ziglang.org)). Any 32-bit Windows C compiler works.

## Will it work on my build?

**Built and tested on one setup only.** Vice City **v1.0** (Xbox / Game Pass install, exe `Vice City.exe`), not stock:

- exe patched large-address-aware (up to 4 GB address space)
- ASI loader via `ddraw.dll` + `DINPUT8.DLL`, plugins in `scripts\`
- Mod Loader, CLEO 2.2.0 with several custom scripts
- III.VC.SA Limit Adjuster set to unlimited, larger draw distance
- Modern VC Trainer (~16 game hooks), Miles audio (`Mss32.dll` / `Drivers.asi`)

On other builds:

- The crash report (exception, module + offset, registers, backtrace, minidump, modules, memory) is generic 32-bit Windows code and should work on any 32-bit Vice City that loads ASI plugins. Verified only on the setup above.
- **Player position** reads `CWorld::Players` at `0x94AD28`, **v1.0 only**. Checked against the trainer overlay on my build. Elsewhere it shows `pos n/a` (reads are validated, so this is harmless).
- Not for the Definitive Edition or mobile.

## Limits

- Reports are written at first chance, before the game decides whether to handle the exception. If the game keeps running after a report, it handled it. At most 5 reports per session.
- The crash site can be the victim of earlier memory corruption. The samples show what happened before it.

## License

MIT
