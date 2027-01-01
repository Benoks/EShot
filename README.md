# EShot

Native screenshot, annotation, OCR, visual-search, upload, GIF, and video capture for Windows and Linux.

[![Latest release](https://img.shields.io/github/v/tag/Benoks/EShot?label=release&sort=semver)](https://github.com/Benoks/EShot/releases/latest)
[![Build](https://github.com/Benoks/EShot/actions/workflows/build.yml/badge.svg)](https://github.com/Benoks/EShot/actions/workflows/build.yml)
[![Platforms](https://img.shields.io/badge/platform-Windows%2010%2F11%20%7C%20Linux-4b8bbe)](#platform-support)
[![Qt](https://img.shields.io/badge/Qt-6.x-41cd52)](https://www.qt.io/)
[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)

> [!IMPORTANT]
> EShot supports KDE Plasma 6 Wayland and GNOME Wayland. KDE Plasma is the primary tested Linux target, while GNOME support is stable for normal use but has received less broad real-world testing. Other desktop environments and compositors remain unsupported and are unlikely to work correctly.

> [!WARNING]
> **Linux AppImage: the AppImage is the installer. Just make it executable and run it.**
> Do **not** add it to Gear Lever, AppImageLauncher, AppImageUpdate or any other AppImage manager or updater. On first launch EShot's own setup installs the optional system packages, adds EShot to the application menu (`~/.local/opt/EShot`) and keeps that copy updated. A manager makes a second copy that does not get EShot's updates and can end up with duplicate menu entries, shortcuts and autostart. If a manager already took it, remove EShot from the manager and run the downloaded AppImage again. On Arch/CachyOS, prefer the [AUR package](#arch-linux-and-cachyos).

EShot keeps the complete screenshot workflow in one compact tray application: select a region, annotate it, copy or save it, extract text, search the image, upload it, pin it above other windows, or record it as GIF/MP4.

## Screenshots

<img src="docs/images/eshot.png" alt="EShot capture overlay with the annotation toolbar and Quick Settings">

## Platform support

| Platform | Status | Distribution |
| --- | --- | --- |
| Windows 10/11 x64 | Stable | Installer and portable ZIP |
| Windows 11 ARM64 | Stable | Native ARM64 installer and portable ZIP |
| Linux x86_64 (KDE Plasma 6 Wayland) | Stable | AppImage, AUR, and portable archive |
| Linux x86_64 (GNOME Wayland) | Stable, less broadly tested | AppImage, AUR, and portable archive |
| Other Linux desktops | Unsupported | Unlikely to work correctly |

## Features

- Region and monitor capture with multi-monitor and high-DPI handling, plus window selection capture on Windows and KDE Plasma
- Compact selection overlay with configurable actions and shortcuts
- Pen, arrow, line, rectangle, ellipse, text, highlighter, smooth blur, pixelate, counter, eraser, and eyedropper tools
- Resize and rotate selected text and shapes directly on the canvas, with handles on shapes, lines and arrows
- `Shift` snaps lines and arrows to 45°, `Alt` draws from the centre, `Ctrl+D` duplicates, and rectangles and ellipses can be filled
- Hold `Shift` while drawing with the highlighter to lock it to the nearest axis
- Undo/redo, selection locking, color controls, and configurable toolbar visibility
- Right-click steps back one level, and the previously active window gets the focus back after a capture
- Tesseract OCR with selectable language packs, copy, retry, and one-click Google Translate handoff
- Google Lens or Yandex Images visual search for the selected region
- One-step screenshot uploads to Catbox, Uguu (3 hours), TmpFiles.org (1 hour), temp.sh (3 days), Allwebs, Google Drive, and Yandex Disk, with the link copied and an upload history
- Always-on-top pinned captures
- Selected-region GIF recording
- MP4 recording with configurable FPS, quality, duration, desktop audio, and microphone audio
- Real microphone-device selection on Linux and Windows
- Global capture and direct screenshot/GIF/video hotkeys
- Configurable pause, stop, and cancel recording shortcuts
- Searchable settings (`Ctrl+F` in Settings; English words work in every language)
- Settings import/export and automatic release checks
- Self-update support for installed AppImages

## Capture workflow

Start a capture from the tray icon, `Print Screen`, a custom global shortcut, a direct-action shortcut, or the command line. Select a region and use the overlay toolbar to annotate, OCR, search, upload, pin, copy, save, or begin recording.

Double-clicking a screen during selection captures that complete monitor. The overlay adapts to tight spaces and scaled multi-monitor layouts.

Right-click the color button to reuse one of your five most recent colors. With an annotation selected, **Quick Settings** shows its own line width, fill or blur strength. Changes to those properties apply to that object alone. Settings export includes text style, pen width, shape fill, blur strength and counter preferences. Recent colors and annotation content stay local.

GIF and MP4 each remember the last **Custom** quality settings when you switch presets. Hover over the microphone icon in the recording panel to check the selected device and its volume or muted status.

**Capture Last Region** (tray menu or its own hotkey) opens the overlay with the region you last copied or saved already selected: press `Enter` to copy it again, or draw and adjust first. Useful for documenting a process step by step.

A left click on the tray icon opens the menu by default; **Settings → Capture → Tray icon click** can make it start a capture instead. A right click always opens the menu.

**Capture Window** (tray menu or its own hotkey) highlights the window under the mouse; click to select it, then annotate and save as usual. It is available on Windows and on KDE Plasma (Wayland and X11). On KDE, EShot asks KWin for the window list with a short KWin script while the screenshot is taken; dragging still selects a free region, and if KWin does not answer within a second the capture continues with free selection only. Other Linux desktops do not offer window capture.

## Install

Download the latest build from [GitHub Releases](https://github.com/Benoks/EShot/releases/latest).

### Windows

1. Download `EShot_Setup_v<version>_x64.exe` or the ARM64 installer.
2. Run the installer and choose the optional FFmpeg/OCR components you need.
3. Launch EShot from the Start menu or system tray.

The installer defaults to the current user and does not require administrator permission. Auto-start is on by default so `Print Screen` keeps working after a restart; the first-run wizard shows the same choice and can turn it off. An all-users install is optional and may require an administrator account; each account turns auto-start on in the first-run wizard or EShot Settings. Existing all-users installations stay in that mode when updated; uninstall the old installation first if you want to switch to a per-user install. For all-users installs, uninstall can remove per-user auto-start entries only from profiles loaded at that time. Windows may restrict capture or keyboard focus over applications running as administrator and the UAC secure desktop. To capture them, turn on **Start as administrator** in Settings: after one administrator prompt, EShot starts elevated without further prompts.

Portable x64 and ARM64 ZIP archives are also attached to each release.

### Linux: KDE Plasma 6 and GNOME Wayland

KDE Plasma 6 Wayland and GNOME Wayland are supported Linux targets. KDE Plasma is the primary tested environment. GNOME is stable for normal use, although its wider real-world testing coverage is still smaller. As with any Wayland desktop, portal versions can affect capture, shortcuts, tray integration, and recording behavior.

Do not open the AppImage with Gear Lever, AppImageLauncher or another AppImage manager; EShot integrates and updates itself (see the warning at the top).

1. Download `EShot-v<version>-x86_64.AppImage`.
2. Mark it executable:

   ```bash
   chmod +x EShot-v*-x86_64.AppImage
   ```

3. Start it from a terminal:

   ```bash
   ./EShot-v*-x86_64.AppImage
   ```

   KDE Plasma commonly offers a graphical launch flow after the file is executable. Stock GNOME Files does not register AppImages as applications, so double-clicking can show an "open with" prompt instead of starting EShot. Running the two commands above is the reliable first-launch method on GNOME. Avoid AppImage managers such as AppImageLauncher or Gear Lever for EShot; they move the file and skip EShot's own setup and updates.

4. Complete the graphical first-run wizard. It can install FFmpeg/GStreamer, PipeWire portal components, Tesseract, selected OCR languages, and optional application-menu integration through the system package manager. It also starts EShot at login (on by default) and lets you pick Lightshot-style or locked selection.
5. Use **Use Print Screen for EShot** to assign `Print Screen`. KDE keeps Spectacle's other shortcuts. GNOME uses the Global Shortcuts portal when available and an EShot-only custom shortcut on older GNOME releases.

#### AppImage first launch and integration

The AppImage is portable. Opening it does not install EShot system-wide. The Welcome screen appears only on the first launch; completing or skipping the optional setup marks it complete, so it does not return on later launches.

When **Add EShot to the application menu and install shortcuts** is selected, the setup copies the AppImage to `~/.local/opt/EShot/EShot.AppImage`, creates an application-menu entry, and restarts from that managed copy after successful setup. Launch EShot from the application menu after that point. The original file in Downloads remains a separate portable copy and can be removed once the menu entry works. If the option is not selected, nothing is copied and you continue launching the same AppImage manually.

The AppImage bundles EShot and Qt. Optional media, OCR, and desktop-integration packages remain system packages. Skipped dependencies can be installed later from **Settings → Open Linux dependency setup**. A native package such as the AUR package is the smoother option for users who want an ordinary application-menu entry and package-manager updates.

Each release also includes `EShot-v<version>-linux-x64.tar.gz` for users who prefer an unpacked build. Unlike the AppImage, this archive relies on compatible Qt and runtime libraries installed by the Linux distribution.

Integrated AppImages are stored for the current user under `~/.local/opt/EShot`. EShot checks for updates and always keeps manual updating available. If a per-user Windows installation or integrated AppImage is at least two stable releases behind, EShot downloads the matching release asset, verifies its GitHub SHA-256 digest, updates silently, and restarts. All-users Windows installations require an administrator for updates. The AUR package (`eshot-bin`) and the `.tar.gz` archive are updated through the package manager or a new download; EShot only reports new releases there and does not replace them itself.

### Disable automatic update checks for managed portable installs

Starting with 4.7.0, place an empty file named `.portable` beside the EShot
executable to disable automatic update checks and silent updates. For an
AppImage, place the file beside the original `.AppImage` file. This lets a
package manager handle updates without EShot checking in the background.
Manual update checks remain available. Removing the marker restores the normal
update behavior. The marker does not change where EShot stores settings.

### Arch Linux and CachyOS

Install the EShot-maintained AUR binary package with an AUR helper:

```bash
yay -S eshot-bin
```

The package installs the release AppImage and its desktop entry through pacman. Update it with your normal AUR helper rather than EShot's AppImage updater.

### Uninstall on Linux

Use **Settings → General → Remove EShot from this system**, or run `--uninstall` from a terminal in your desktop session. Either way EShot asks a running instance to quit, then:

- gives Print Screen back to the desktop: GNOME gets its screenshot UI shortcut back and EShot's custom keybinding is removed; on KDE, EShot's global shortcuts are removed and Spectacle gets plain Print back if EShot had taken it;
- removes the autostart entry and the KWin screenshot permission entry;
- for AppImage installs, also removes the integrated copy (`~/.local/opt/EShot`), the application menu entry and EShot's icons.

```bash
# AppImage
~/.local/opt/EShot/EShot.AppImage --uninstall

# AUR: clean up first, then remove the package
eshot --uninstall
sudo pacman -R eshot-bin
```

For the AUR package and the `.tar.gz` archive, files owned by the package manager or the extracted folder are left alone. Settings in `~/.config/EShot` and your saved screenshots and recordings are kept; delete them yourself if you no longer need them.

### Linux runtime notes

- Wayland screenshots and recordings use XDG Desktop Portal and PipeWire.
- KDE global shortcuts use KGlobalAccel. The window-capture shortcut has no default key on KDE because Spectacle already uses `Shift+Print` and `Meta+Print`; set one in **Settings → Hotkey**. GNOME uses the Global Shortcuts portal where available and can install an EShot-only GNOME custom shortcut as a compatibility fallback.
- Stock GNOME does not expose legacy tray icons. When no tray integration is available, launching EShot from the application list opens a compact control window with Capture, Record GIF, Record Video, Open Screenshots Folder, Settings, About, and Quit. Autostart remains silent. `Print Screen` and custom shortcuts continue to work independently of the tray.
- GNOME screenshots are delivered through its secure Screenshot portal. EShot warms that service at startup, but the portal still adds a short delay before the selection panel appears. This varies by GNOME and portal version and is expected on Wayland.
- GNOME and KDE Wayland use an XWayland selection overlay so text entry, focus, one-canvas multi-monitor selection and the placement of pinned images and recording controls behave consistently. On KDE, `ESHOT_CAPTURE_BACKEND=wayland` opts into experimental per-output native surfaces, which give sharper previews on mixed-DPI setups but cannot place pinned images or the recording frame.
- GIF recording uses GStreamer for portal capture and FFmpeg for final GIF encoding.
- MP4 recording requires a GStreamer AAC encoder when audio is enabled.
- Screen recording permission is handled by the desktop portal. EShot stores a separate restore token per monitor when the portal supports persistent sessions.
- A recorded region must fit inside one monitor. If the portal opens a monitor chooser, select the monitor containing the region.
- The optional dependency setup uses the PackageKit session installer when the desktop provides it, then falls back to the native pacman, apt or dnf workflow. On Fedora, packages the enabled repositories do not provide (such as RPM Fusion packages) are skipped instead of failing the whole install.
- Fedora: the setup installs `ffmpeg-free` and the GStreamer plugins from Fedora's own repositories. MP4 recording needs `x264enc` from RPM Fusion's `gstreamer1-plugins-ugly`; enable [RPM Fusion](https://rpmfusion.org/Configuration) (free and nonfree) before running the setup, or install that package afterwards.

## Privacy

Capture, recording and OCR run locally. Upload and visual search can make the selected image public. The [privacy policy](PRIVACY.md) explains which services receive data, what EShot stores locally and how to remove it.

## Visual search

Choose **Google Lens** or **Yandex Images** in Settings. EShot uploads only the selected region to a temporary public host, Uguu or, if that fails, TmpFiles.org. EShot sends the public URL to the search provider without using your upload account.

Do not use visual search for private or sensitive screenshots.

## OCR

OCR is powered by Tesseract. The first-run wizard can install English, the system language, and additional language data. Missing languages remain visible but disabled so the missing dependency is clear. The OCR result dialog can copy recognized text or open it in Google Translate. Translation opens the browser and does not send OCR text through an EShot translation service.

## Upload services

Anonymous providers work without credentials. Google Drive and Yandex Disk require OAuth access tokens; Allwebs requires a service API key. OAuth tokens are stored in the operating system credential store, never in EShot's plain-text settings file.

`Ctrl+U` starts an upload to the last successful destination and copies the link to the clipboard when it finishes. Browsing other services leaves that destination unchanged. If the credential store cannot be read, automatic upload pauses. If the service needs a token or API key, enter it and press **Upload**.

**History** in the upload dialog lists the last 50 uploads with their links and delete links, so you can copy or open them later, remove single entries, or clear the list. The history is kept in `upload-history.json` in EShot's app data folder, not in the screenshots folder. Uguu, TmpFiles.org, and temp.sh delete files after their time limit, so older links from those services may no longer work.

### Google Drive token setup

1. Open [Google OAuth 2.0 Playground](https://developers.google.com/oauthplayground).
2. Select the Drive API v3 scope:

   ```text
   https://www.googleapis.com/auth/drive.file
   ```

3. Authorize the scope and exchange the authorization code for tokens.
4. Copy the `access_token`, or copy the complete JSON response.
5. Paste it into EShot's Google Drive token field.

OAuth Playground access tokens expire. Generate a new token if an upload later returns HTTP 401.

## Default shortcuts

Most shortcuts can be changed in Settings. Press `?` (or `F1`) during a capture to see the keys that are currently configured.

### Global

| Shortcut | Action |
| --- | --- |
| `Print Screen` | Start region capture |
| `Shift+Print Screen` | Capture a window (Windows; on KDE Plasma, set a key in Settings) |

Instant capture, capture screen now, capture last region, GIF and video recording, and the recording controls (pause, stop, cancel) have their own global shortcuts in **Settings → Hotkey**.

### Selection

| Shortcut | Action |
| --- | --- |
| Drag | Select an area |
| Hold `Ctrl` when starting a region | Copy and close on mouse release for this capture only. Applies to a new free selection, excluding recording and `--save`. |
| Hold `Space` while dragging | Move the region without resizing it. Release `Space` to keep sizing. A custom shortcut on `Space` takes priority. |
| Click a window | Select that window (window capture) |
| Double-click a screen | Capture the complete monitor |
| `Enter` / `Ctrl+C` | Copy selection |
| `Ctrl+S` | Save selection |
| `Ctrl+Shift+S` | Save As (choose a name, folder and PNG, JPEG or BMP) |
| `Ctrl+P` | Pin selection to the screen |
| `K` | Lock or unlock the selection (a click outside no longer starts a new one; resizing still works) |
| Double-click outside | Start over while the selection is locked |
| Arrow keys | Move the selection (`Shift`: 10 px) |
| `Ctrl` + arrow keys | Resize the selection (`Shift`: 10 px) |
| `Esc` | Cancel or close |
| Right-click | Close an open panel, put the drawing tool away, deselect the object, then clear the selection |
| `?` / `F1` | Show or hide the shortcut sheet |

### Pinned images

| Action | Result |
| --- | --- |
| Drag | Move (open hand on hover, closed hand while dragging) |
| Drag a corner / `Shift` + wheel | Resize |
| Wheel | Change opacity |
| Double-click / `Esc` | Close |
| Right-click | Copy, save or close |

### Actions

| Shortcut | Action |
| --- | --- |
| `Ctrl+O` | Recognize text (OCR) |
| `Ctrl+U` | Upload |
| `Ctrl+L` | Visual search (Google Lens or Yandex Images) |
| `Ctrl+G` | Record the selection as a GIF |
| `Ctrl+Shift+V` | Record the selection as a video |

### Tools

| Shortcut | Action |
| --- | --- |
| `P` | Pen |
| `A` | Arrow |
| `L` | Line |
| `R` | Rectangle |
| `C` | Circle |
| `D` | Semi-transparent rectangle |
| `H` | Highlighter |
| `T` | Text |
| `B` | Blur |
| `M` | Pixelate |
| `N` | Counter |
| `X` | Eraser |
| `I` | Eyedropper. Click to pick a color or press `Ctrl+C` to copy its HEX value |
| Mouse wheel inside the selection | Adjust the active drawing tool or selected stroke width (1-20) |

### Editing

| Shortcut | Action |
| --- | --- |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |
| `Del` | Delete the selected object |
| `Ctrl` + click | Move an object |
| Arrow keys | Nudge the selected object |
| `Shift` + drag | Straight pen line, 45° steps for lines and arrows, square or circle |
| `Alt` + drag | Draw a rectangle or ellipse from its centre |
| Drag a handle | Resize the selected shape or move a line end (`Shift`: keep proportions) |
| `Ctrl+D` | Duplicate the selected object |
| Double-click / `F2` | Edit a text object |
| `Enter` / `Shift+Enter` | Finish text / new line |
| `Ctrl+B` | Bold text |
| `Ctrl` `+` / `Ctrl` `-` | Larger / smaller text |

The text tool shows an **Aa** sample until you start typing. Changes to font, size, colour, bold and background (box, plain or outline) appear immediately. EShot remembers the style of the last new label you confirmed, even after a restart. Cancelling an edit or changing an existing label leaves that default intact.

The width and blur sliders in Quick Settings apply to new objects; to change one you already placed, click it first (Ctrl+click while a tool is active). **Fill shapes** fills rectangles and ellipses with their colour.

## Command line

| Option | Effect |
| --- | --- |
| `--capture` | Start a region capture (in the running instance if there is one) |
| `--save <path>` | Use `<path>` for this capture only. PNG, JPG/JPEG and BMP extensions select the format |
| `--settings` | Open Settings |
| `--control` | Open the compact control window (used by the application-menu entry on desktops without a tray) |
| `--silent` | Start in the background without the first-run wizard (used by autostart) |
| `--quit` | Quit the running instance |
| `--uninstall` | Linux: restore Print Screen and remove EShot's desktop integration for this user |

```powershell
# Windows
EShot.exe --capture
EShot.exe --save "C:\path\to\capture.png"
EShot.exe --settings
EShot.exe --silent
EShot.exe --quit
```

```bash
# Linux
EShot --capture
EShot --save "$HOME/Pictures/capture.png"
EShot --settings
EShot --control
EShot --silent
EShot --quit
EShot --uninstall  # restore Print Screen and remove desktop integration

# Native packages also install the lowercase launcher:
eshot --capture
```

## Questions, ideas and bug reports

- **Questions and help:** ask in [Discussions → Q&A](https://github.com/Benoks/EShot/discussions/categories/q-a).
- **Ideas and feature requests:** post them in [Discussions → Ideas](https://github.com/Benoks/EShot/discussions/categories/ideas), where others can vote on them.
- **Bugs:** open an [issue](https://github.com/Benoks/EShot/issues/new). Include your EShot version, OS and, on Linux, your desktop (KDE/GNOME) and session (Wayland/X11).


## Build from source

Core requirements:

- CMake 3.16+
- C++17 compiler
- Qt 6 Core, GUI, Widgets, Network, and DBus on Linux

### Linux

Ubuntu/Debian and CachyOS/Arch dependency helpers are included:

```bash
./scripts/linux/install-ubuntu-deps.sh
# or
./scripts/linux/install-cachyos-deps.sh

./scripts/linux/check-linux-runtime.sh
./scripts/linux/build-linux.sh
./dist-linux/bin/EShot
```

Build the AppImage:

```bash
./scripts/linux/build-appimage.sh
```

### Windows

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

Build the installer with Inno Setup 6:

```powershell
iscc packaging/windows/EShot_Setup.iss
```

## Third-party components

EShot uses Qt, Tesseract OCR, FFmpeg, GStreamer, PipeWire, XDG Desktop Portal, and Inno Setup. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licensing details.

## License

EShot is released under the [MIT License](LICENSE).
