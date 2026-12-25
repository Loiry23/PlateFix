# PlateFix — Beta 2

An experimental fix for the BOB RU license plate fallback. PlateFix learns valid plates directly from the game's vehicle serialization path and restores the exact eight-byte plate when the game's normal lookup fails. No vehicle-specific hardcoded plates, seed files, save editor, network connection, or changes to the original game executable are required.

## Warning

**If a vehicle already has a BOB RU plate, it will remain BOB RU.** PlateFix is designed to prevent valid existing plates (random, custom, or preset) from turning into BOB RU, not to recover plates that have already been lost. Not every preset plate has been tested yet.

If your vehicle already has BOB RU, you can change its plate using a trainer or save editor. Once PlateFix has learned the new plate, it can protect it from the fallback.

## Installation

1. Close the game and back up your saves.
2. Extract PlateFix.dll.
3. If your runner uses an ASI loader, rename the file to PlateFix.asi and place it in the runner's plugin/mods folder. If it uses a DLL loader, load PlateFix.dll directly.
4. Disable any other plate fallback or placeholder mods. Do not install both DLL and ASI copies.
5. Launch the game. Check PlateFix.log for SAVE WATCH READY and READY.

Xbox build 1.0.2.1 x64. Tested on LMB 0.8.1; other runners require testing. No seed file or save editor required.

## Important

- The mod learns plates as the game retrieves them. Already-lost plates cannot be recovered automatically, and unseen plates are not guaranteed to be protected.
- SAVE_READ indicates that the old cache was invalidated when a supported save blob was opened. If loading a different save does not produce this entry, restart the game instead. Starting a new game without a save read is not yet validated.
- LEARNED = plate cached; RESTORED = plate restored on fallback; NO_CACHE = original behavior retained.
- This is a beta. Not all vehicles, preset plates or runners are validated.
- To uninstall, close the game and remove the plugin.

If you encounter an issue, share the relevant PlateFix.log lines and your runner/build. Do not share your personal save files or keys.

## Contributing

Bug reports, compatibility reports and pull requests are welcome. Please include the runner/build and relevant log lines, not private saves or keys. Reproduce changes with the included tests, and test against backed-up saves. Other runners, preset plates, and record reuse remain areas for further validation.

## Source and tests

The DLL source is in platefix.c and platefix.asm. test.c, test.asm and test_path.c are independent harnesses. Build with MSVC x64 (e.g. the Developer Command Prompt):

```bat
ml64 /c /Foplatefix_asm.obj platefix.asm
cl /std:c11 /O2 /MT /LD /Foplatefix_c.obj platefix.c platefix_asm.obj /link /OUT:PlateFix.dll kernel32.lib user32.lib
ml64 /c /Fotest_asm.obj test.asm
cl /std:c11 /O2 /MT /Fotest_c.obj test.c test_asm.obj platefix_asm.obj /FePlateFixTest.exe
PlateFixTest.exe
cl /std:c11 /O2 /MT test_path.c platefix_asm.obj /FePathTest.exe kernel32.lib user32.lib
PathTest.exe
```
