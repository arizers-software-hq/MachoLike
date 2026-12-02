# MachoLike

**A macOS-style desktop for Windows 11: a menu bar, a notch with a dynamic island, a dock and a control center.**
Free and open source. Built on [FluidWin](https://github.com/clooudfn/FluidWin) (MIT).

<!-- Add screenshots to docs/screenshots and uncomment:
<p align="center"><img src="docs/screenshots/desktop.png" width="820" alt="MachoLike desktop: menu bar, notch and dock"></p>
-->

MachoLike runs on top of Windows. It does not replace or patch any Windows files. When you quit or uninstall it,
the Windows taskbar and your settings go back to how they were.

---

## ⬇️ Download

Get the latest installer from **[Releases](../../releases/latest)**: `MachoLike-v1.0.1-Setup.exe`.

- **Windows 11, 64-bit.** Windows 10 has not been tested.
- No administrator rights needed: it installs for your user only.
- Windows may show **"Windows protected your PC"** because the installer isn't code-signed yet. Click **More info → Run anyway**, but only for a file you downloaded from this repository's Releases page.

---

## ✨ Features

### Menu bar
- The active app's name and menus (File, Edit, View…), plus a logo menu (About This PC, Settings, Task Manager, Sleep, Restart, Shut Down, Lock Screen, Log Out).
- **App icons on the right.** Left-click does what clicking the icon in the Windows tray does. Right-click opens the **app's own menu**, the same one Windows shows. Hold **Shift** while right-clicking for MachoLike's menu (Hide from Menu Bar, Quit, Force Quit).
- Wi-Fi, sound, notifications, search and the control center.
- Windows always start just below the bar, with no gap. Windows Snap layouts keep working.

### Notch
- A clock with 12- or 24-hour time, following Windows.
- **Now playing:** cover art, play/pause, next and previous. Works with Spotify, YouTube and YouTube Music in the browser, and more. Dots let you switch between several players.
- **Dynamic island:** a new notification turns the notch into a capsule with the app icon and the title. Click it to expand, X to dismiss, click to open the app. Glass banners also stack under the notch (up to 3, with an adjustable time).
- **Hub on hover:** up to 3 notifications (media first), an "All notifications" button, and your minimized apps with live previews.
- A notch on every monitor. Notifications appear on the monitor your mouse is on.

### Dock (from FluidWin)
- Magnification, live window previews, genie minimize, Downloads stack and Recycle Bin.
- Bottom, left, right or top, with auto-hide and 5 ready-made styles.

### Control center
- Network, Bluetooth, Silent, Dark theme, Keep awake, Night light, Nearby sharing, Cast, Project, Live captions, Accessibility.
- Volume and brightness (brightness works on the display the panel is on, if the monitor supports DDC/CI).

### Make it yours
- Glass, solid or gradient fill, with your own colours and opacity. Frosted, liquid or mixed glass.
- A roundness slider for the dock, the notch and the panels. Bar height, icon size, spacing and dock position.
- Open styles (Grow, Pop, Jelly, Fade, Rise) and close styles (Shrink, Pop, Jelly, Fade, Drop).
- Your own logo in the menu bar (any PNG).
- Wallpapers included.

---

## 🔒 Safety and privacy
- **No code is injected into other programs.** To show an app's tray menu, MachoLike briefly listens to the icon registrations apps send to the Windows taskbar and passes every one of them on to Windows unchanged.
- **No telemetry, no accounts.** MachoLike only goes online for the weather widget (Open-Meteo) and the news widget (RSS feeds), when you use them.
- **Starts at sign-in** through a scheduled task for your user ("MachoLike (avvio)"). Turn it off in Settings. Uninstalling removes it, along with every setting MachoLike changed.
- A diagnostic log stays on your PC (`%LOCALAPPDATA%\MachoLike\diagnostica.log`). You can export it from Settings → Notch & notifications → Save diagnostics to Desktop, so you can attach it to a bug report.

---

## 🛠️ Build from source
MachoLike is plain C++20 with the Win32, Direct2D/DirectComposition and WinRT APIs. There are no frameworks.

**On Windows (MSYS2):**
1. Install [MSYS2](https://www.msys2.org), then in the MSYS2 terminal run: `pacman -S mingw-w64-ucrt-x86_64-gcc`
2. In PowerShell: `powershell -ExecutionPolicy Bypass -File src\compila.ps1`

**On Linux (how the official builds are made):** see `build/build-linux.sh`.

**Installer:** copy `MachoLike.exe` into `installer/`, then compile `installer/installer.nsi` with [NSIS](https://nsis.sourceforge.io).

Most code comments are in Italian, from FluidWin. MachoLike's additions are marked `MachoLike`.

---

## 🐞 Bugs and ideas
Open an **[Issue](../../issues)** and include:
- your Windows version and the number of monitors,
- what you did, what you expected and what happened,
- the diagnostics file (Settings → Notch & notifications → Save diagnostics to Desktop).

Pull requests are welcome.

---

## 📄 License and credits
MIT. See [LICENSE](LICENSE).

- **FluidWin** by Clooudy ([clooudfn/FluidWin](https://github.com/clooudfn/FluidWin), MIT): the dock, animations, widgets and much of the core.
- **MachoLike** by **Arizon Software**: the menu bar, notch, dynamic island, notifications, control center additions, theming and more.

MachoLike is not affiliated with Apple or Microsoft. macOS is a trademark of Apple Inc. Windows is a trademark of Microsoft Corporation.
