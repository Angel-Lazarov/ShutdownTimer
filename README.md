# Shutdown Timer

**A lightweight Windows desktop application for scheduling automatic PC shutdowns.**

Shutdown Timer lets you schedule a one-time Windows shutdown for a specific date and time. It provides a simple graphical interface with a live countdown and an option to cancel the scheduled shutdown.

No background service, account, or additional configuration is required.

---

## Features

- **Schedule shutdown** — Choose the exact date and time when your PC should shut down.
- **Live countdown** — See the remaining time until the scheduled shutdown.
- **Cancel shutdown** — Cancel a previously scheduled shutdown directly from the application.
- **Windows integration** — Uses the built-in Windows shutdown functionality.
- **One-time scheduling** — Schedule a single shutdown without configuring recurring tasks.
- **Lightweight** — Native Windows application written in C++.
- **Standalone executables** — No separate Visual C++ Redistributable installation required.

## Screenshot

![Shutdown Timer application](screenshots/screenshot.png)

## Download

The latest release is **Shutdown Timer v1.0.1**.

[**Download Shutdown Timer v1.0.1**](https://github.com/Angel-Lazarov/ShutdownTimer/releases/tag/v1.0.1)

Available versions:

| File | Architecture |
|---|---|
| `ShutdownTimer-v1.0.1-x64.exe` | 64-bit Windows |
| `ShutdownTimer-v1.0.1-x86.exe` | 32-bit Windows |

Download the version that matches your Windows architecture and run the executable.

## How to Use

1. Launch `ShutdownTimer.exe`.
2. Select the desired shutdown date.
3. Select the desired shutdown time.
4. Review the displayed scheduled shutdown time.
5. Click **Start** to schedule the shutdown.
6. Use **Cancel** if you want to abort the scheduled shutdown.

Once scheduled, Windows handles the shutdown independently. You can close the application without cancelling the scheduled operation.

## System Requirements

- Windows 7 SP1 or later.
- 32-bit (x86) or 64-bit (x64) Windows.
- No additional runtime installation required.

## Technology

- **Language:** C++
- **Application type:** Native Win32 desktop application
- **IDE:** Microsoft Visual Studio
- **Platform toolset:** MSVC v143
- **Runtime:** Statically linked Visual C++ runtime (`/MT`)
- **Windows API:** Win32 API and Windows Shutdown functionality

## Building from Source

1. Clone this repository:

   ```bash
   git clone https://github.com/Angel-Lazarov/ShutdownTimer.git
   ```

2. Open `ShutdownTimer.sln` in Visual Studio.
3. Select the desired configuration:
   - `Release | Win32` for 32-bit builds.
   - `Release | x64` for 64-bit builds.
4. Build the solution.

## License

This project is licensed under the [MIT License](LICENSE).

Copyright © 2026 Angel Lazarov.