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

## Install

Copy `CrashRecorder.asi` into the game's `scripts\` folder (needs an ASI loader).

## Test it

While the game runs, create an empty `CrashLogs\force_report.txt`. A `TEST REPORT` appears within a second; nothing crashes.

## Build

`build.cmd` (needs [Zig](https://ziglang.org)). Any 32-bit Windows C compiler works.

## Limits

- **v1.0 only.** The player position comes from `CWorld::Players` at `0x94AD28`, recalled from community reverse-engineering and **not yet verified in a running game**. If `recorder.log` never shows a position, that address is wrong for your build; everything else is build-independent.
- Reports are written at first chance, before the game decides whether to handle the exception. If the game keeps running after a report, it handled it. At most 5 reports per session.
- The crash site can be the victim of earlier memory corruption. The samples show what happened before it.

## License

MIT
