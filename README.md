# Fix93

Makes the Windows 11 desktop usable on old DirectX 9 graphics cards that Windows limits to Direct3D **feature level 9_1**, such as the NVIDIA GeForce 6200.

On these cards, Windows 11 can show broken taskbar icons, a File Explorer that doesn't draw properly, and broken newer apps such as Notepad and Paint. Fix93 makes Windows offer feature level **9_3** to those programs, and they draw again.

It is one small x64 program: installer, Windows service and helper in one. **It doesn't modify any Windows files.** The change is made in memory only.

> [!WARNING]
> This is an experimental, unofficial tool. It attaches to parts of the Windows desktop while they start and changes their code in memory. It has been tested on **one** real graphics card. Try it on a PC you can afford to reinstall, and save your work first.

## Is this for my PC?

You need:

- 64-bit (x64) Windows 11
- a graphics card with a working driver that reports feature level 9_1 but not 9_3
- an administrator account

To check, run `dxdiag`, open the **Display** tab and look at **Feature Levels**. If 9_3 or anything higher is listed, you don't need Fix93, and it will refuse to install.

## How to use

1. Download `Fix93.exe` from [Releases](https://github.com/TheBobPony/Fix93/releases).
2. Double-click it and accept the administrator prompt.
3. Press **1** to install.
4. Restart the PC.

The menu:

| Key | What it does |
|---|---|
| 1 | Install, or update an older version |
| 2 | Show status and log |
| 3 | Apply now, without signing out (File Explorer restarts) |
| 4 | Uninstall |
| 5 | Exit |

After you sign in, the desktop may flash and File Explorer restarts once. That is Fix93 at work.

### Commands

Run these from an administrator terminal. `/status`, `/verify` and `/recognise` also work without administrator rights.

| Command | What it does |
|---|---|
| `Fix93.exe /install` | Install or update |
| `Fix93.exe /uninstall` | Uninstall |
| `Fix93.exe /apply` | Apply now |
| `Fix93.exe /status` | Show status and log |
| `Fix93.exe /logon on` or `off` | Cover the logon screen, or leave it alone |
| `Fix93.exe /verify [file]` | Check whether the change fits this Windows version, or a given `d3d10level9.dll` |
| `Fix93.exe /recognise <file>` | Check whether a program would be recognised as a newer-design app |

### Choosing apps

Apps built with WinUI 3, Microsoft's newer design, are recognised automatically. To change that, edit `C:\Program Files\Fix93\apps.txt` as administrator, then sign out and back in:

```text
# add another program
SomeApp
# leave a program alone
-SomeApp
# turn automatic recognition off
-*
```

## If something goes wrong

- **Skip it once:** hold **Shift** while signing in.
- **It switches itself off** if the desktop compositor ends soon after the change, or if two sign-ins in a row don't finish properly. The logon screen part has its own switch. Install again to turn it back on.
- **If File Explorer or an app crashes** soon after the change, it is left alone until the next sign-in.
- **Remove it:** run `Fix93.exe`, press **4** and restart.
- **See what happened:** press **2**, or open `C:\Program Files\Fix93\fix93.log`.

## Transparency effects

With 9_3 turned on, transparency effects made the taskbar black on the GeForce 6200. Fix93 turns them off if they are on, and turns them back on when you uninstall if it was the one that turned them off.

## Antivirus warnings

`Fix93.exe` is not signed, so SmartScreen may warn about it. It also attaches to other programs and changes their memory, which is what some malware does. Microsoft Defender blocked an earlier test version for that behaviour.

Don't turn your antivirus off. If it blocks Fix93, decide whether you trust it: the source is a single file, [`src/fix93.c`](src/fix93.c), and you can build it yourself. Then allow only that one file.

## How it works

Windows runs Direct3D 11 programs on DirectX 9 cards through `d3d10level9.dll`. That file asks the driver what the card can do, and decides in two places whether to offer 9_2 and 9_3. On a card like the GeForce 6200 the answer is no, so only 9_1 is offered. Many shaders used by the Windows 11 desktop and by WinUI 3 apps can't be built at 9_1, so parts of them are missing or broken.

1. A Windows service starts a helper on the logon screen and after each administrator signs in.
2. The helper checks, in separate processes, that 9_1 works, 9_3 doesn't, and 9_3 works with the change. If not, it stops there.
3. It restarts `dwm.exe` and `explorer.exe`, and watches for newer-design apps being opened.
4. When one of them loads `d3d10level9.dll`, the helper replaces four `test al,al` instructions with `or al,1`, so the answer is always yes.
5. A few seconds later it lets go, and the program carries on normally.

The four places are found by pattern, not by fixed address. If a Windows update changes that code, Fix93 changes nothing and says so in the log.

This doesn't add anything to the hardware. A program that really needs something the card lacks can still draw incorrectly.

## What has been tested

| Windows 11 build | Result |
|---|---|
| 29728 (27H2 preview) | Used on a real GeForce 6200 with driver 309.08, in audit mode |
| 26300 (26H2), 26100 (24H2 code), 22631 (23H2) | Microsoft's own code run against a simulated card: 9_1 before, 9_3 after. **Not tried on a real card.** |

- Version 6.0 ran on the real card with the logon screen, desktop and File Explorer changed and no crashes. Notepad and Paint were confirmed with the earlier batch version.
- Version 6.1 shortens the wait after signing in. It has passed its tests on stand-in programs but has not been confirmed on the real card yet.
- Other 9_1 cards may work, but none have been tried. Reports are welcome: please open an issue and include the output of `Fix93.exe /status`. It can contain your PC and account names, so remove them first.

## Limits

- x64 only.
- Accounts that aren't administrators are skipped.
- Apps that were already open when Fix93 started need to be closed and opened again.
- `/logon off` leaves the logon screen as Windows draws it.

## Building

You need 64-bit MinGW-w64 GCC. With [MSYS2](https://www.msys2.org), install it from the UCRT64 terminal:

```text
pacman -S mingw-w64-ucrt-x86_64-gcc
```

Then, with `gcc` and `windres` on the PATH, run:

```text
src\build.cmd
```

This creates `src\Fix93.exe`, which needs no extra files.

## License

[MIT](LICENSE)

Fix93 is not affiliated with or endorsed by Microsoft or NVIDIA. Product names belong to their owners. It contains no Microsoft or NVIDIA code.
