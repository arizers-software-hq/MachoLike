MachoLike v1.0.1 (Stable)  -  Arizon Software
======================================

A macOS-style desktop for Windows 11: menu bar, notch, dock, control center and smooth
animations. Includes everything from FluidWin (MIT license).

New in v1.0.1
- Starts together with Windows: "Start with Windows" is now a scheduled task that runs the
  moment you sign in (Windows delays normal startup apps). The Windows taskbar is hidden as
  soon as it appears, and MachoLike waits for Explorer to be ready before it sets up, so every
  feature works right after sign-in (before, half of it only worked after reopening MachoLike).
  Turn it off in Settings or in Task Scheduler ("MachoLike (avvio)"). Uninstalling removes it.

v1.0 (Stable)
- Menu bar icons (right side): right-click opens the app's OWN menu, the same one Windows
  shows (for example Mem Reduct: Clean memory, Settings, Exit), right where your mouse is.
  Left click does what clicking the icon in Windows does. If an app does not answer, the
  Windows hidden-icons panel opens instead (its real menu is there): MachoLike never puts its
  own items in place of the app's. Hold Shift while right-clicking for MachoLike's menu (Hide
  from Menu Bar, Quit, Force Quit).
  How: for 2.5 seconds after start (and when an unknown icon is clicked) MachoLike listens to
  the icon registrations apps send to the Windows taskbar and passes every one straight on to
  Windows. No code is injected into any other program.
- Notifications now appear in the notch of the display your mouse is on (before: always on
  the display with the dock, which could be the other screen).
- The menu bars of two displays no longer re-register with Windows dozens of times a second.

BETA 1.1
- Clicks work everywhere again: an invisible glass layer under the notch was catching clicks
  meant for File Explorer and other apps.
- Menu bar: default height 32 px. If maximized windows would still start a few pixels lower
  than the bar, the bar now stretches down to meet them (no gap).
- Dynamic island: a new notification turns the notch into a capsule with the app icon and the
  title. Click the capsule to open it big, with X to dismiss and a click to open the app. The
  glass cards under the notch still appear too.
- Settings > Notch & notifications: "Send a test notification" (shows whether the notch and
  banners work) and "Save diagnostics to Desktop" (MachoLike-diagnostica.txt for bug reports).
- Brightness: the slider controls the display the control center opened on.
- Music in the notch: next/previous now also works on YouTube / YouTube Music mixes and
  playlists in the browser (falls back to the media keys).
- Animations: Open style (Grow, Pop, Jelly, Fade, Rise) and Close style (Shrink, Pop, Jelly,
  Fade, Drop) in Settings > Animations.
- Right-click menu: "Open Git GUI here" / "Open Git Bash here" removed.
- Desktop shortcut is created by default, with the new logo.

BETA 1.0
Menu bar
- No more gap: maximized windows start right under the bar. The bar now reserves only the
  space nobody else has reserved already.
- Height 20-48 px. Glass, solid or gradient fill; blur, tint and gloss sliders.
- Clock 12-hour or 24-hour (Settings > General > Clock), or the same as Windows. Synced with
  the Windows clock.
- Apple menu: "Task Manager".

Notch (on every display)
- Real blurred glass, like the dock. At rest a faint glass shape with the time at full
  brightness; hover shows the glass. Glass, solid or gradient; color, blur and roundness
  sliders (Settings > Notch & notifications).
- New notifications drop under the notch as glass cards: up to 3 stacked, each with an X to
  dismiss and a click to open it. They stay for 2-15 seconds (slider), pause while the mouse is
  on them, then slide away. Meanwhile the notch widens and shows the app's icon; a second
  notification shows as a small bubble next to it.
- "Screenshot copied" notifications open the screenshot itself.
- Hold the mouse on the notch: music on top (several apps playing: dots and arrows to switch),
  the last 3 notifications, an "All notifications" button, and your minimized apps.
  One minimized app: a wide card with its name and title; two: two cards; more: round bubbles,
  6 per page with arrows. Hover an app: X to close it, and a preview of what was in the window.
- Clicking the notch opens the notification panel under the notch (not from the dock).

Look for everything (Settings > General)
- Glass type: Frosted, Liquid, or Frosted + liquid.
- Fill for menu bar, notch and dock at once: Glass, Solid or Gradient, theme color(s) and color
  strength (0 = no color, just glass over the wallpaper). Each part can still be tweaked on its
  own afterwards.
- Glossy shine and roundness sliders. Dock roundness, notch roundness.

Dock
- Icon size 24-96 px, spacing 0-40 px, distance from the screen edge 0-60 px, roundness, and how
  close to the edge the mouse must get to reveal a hidden dock.
- Previews of minimized windows now show what was in the window.

Control Center
- New quick tiles: Night light, Cast, Project, Live captions, Nearby sharing, Accessibility.
- Notifications under the quick tiles.

Update 2 (same BETA 1.0)
- The last 1-2 px gap under the menu bar is gone (it was the strip Windows leaves for its
  hidden taskbar).
- Windows Snap and its layouts (drag a window to the top, Win+Z) work again. MachoLike's own
  snapping is still in Settings > Animations if you prefer it.
- Notch: the notifications, the "All notifications" button and the minimized apps are all the
  same width and float on real blurred glass. Minimized apps share that width: one app is a
  wide card, two are halves, up to 6 per page. Each notification has an X to dismiss it.
  No more overlapping text.
- Dock styles (Settings > Dock): macOS, Minimal, Pill, Dark, Large in one click.
- Your own logo: Settings > General > Logo > Choose an image (PNG).
- New MachoLike "M" logo.

Other
- Settings window: drag its edges or corners to resize; it remembers the size.
- New MachoLike logo everywhere (app icon, menu bar, dock control center).
- Uninstalling puts Windows back exactly as it was (taskbar, Snap, cursors, reserved screen
  space, notification banners, autostart, MachoLike settings). Quitting MachoLike also gives
  notifications back to Windows.

Notes
- Notification banners of Windows are replaced by MachoLike's (Settings > Notch &
  notifications). Windows applies this per app at the next sign-in: sign out and back in once.
- Not in this beta yet: widget presets and new cursor designs.
- Diagnostics: Settings > Notch & notifications > Save diagnostics to Desktop.

Based on FluidWin by Clooudy (MIT license): https://github.com/clooudfn/FluidWin
