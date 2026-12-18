# SuperFast Go ⚡

**Fast internet on your computer — from your phone.**
A free app by **FlyHigh Education Foundation** for students and families in remote areas who have no Wi-Fi router or fibre, only a phone with 4G.

**👉 Website & download: https://kannampuzha.github.io/superfast-go/**

![SuperFast Go](docs/screens/welcome.jpg)

## What it does

1. **Connect your phone.** A picture-by-picture guide (Android *and* iPhone) shows how to share the phone's 4G with the computer, using a **Wi-Fi hotspot OR the USB charging cable**. It covers which cable end goes where, where to plug it in, and which switches to tap.
2. **Check the connection.** It detects Wi-Fi or a USB-tethered phone automatically. If it didn't work, the student gets simple fixes and can still continue.
3. **Save data with one click.** Windows is made to use data as carefully as a phone:
   - Hotspot, USB and Wi-Fi are marked as **metered**, so Windows holds back big downloads
   - Windows Update **peer-to-peer uploading** is turned off
   - Microsoft Store **auto-updates** are off
   - Telemetry, Widgets/News, Spotlight, Copilot, Bing in Start and error-report uploads are off
   - **Background apps** are blocked
   - **OneDrive** and other sync/updater apps no longer auto-start (Dropbox, Google Drive, Steam, Teams, Spotify, torrents…)
   - **Every browser** goes into low-data mode through browser policies: Chrome, Edge, Brave, Firefox (Opera/Vivaldi via shortcut flags). No preloading, no autoplay, no search-suggestion traffic
   - Optional: **system-wide ad and tracker blocking** (hosts file, a one-time 3 MB download)
   - Optional: pause browser and Office updaters (off by default, because those are security updates)
4. **Brave browser.** A savings calculator, one-click install (via `winget`) and a permanent low-data lock for Brave.
5. **Dashboard.** A live data meter, a health check of every protection, *Re-apply* and *Undo everything*.

### Keeping it permanent
Windows switches some settings back over time, so SuperFast Go installs a hidden **auto-repair task** that re-applies everything at every start-up, after Windows updates and whenever a **new network** is connected (new networks would otherwise not be metered). As a second line of defence, the app runs a silent **check-up at sign-in**. It only opens if something was switched back, and then shows a *Re-apply* button.

### Safety
- Every original value is **backed up** before it is changed; *Undo everything* restores the exact previous state.
- Windows Defender keeps working and updating; critical Windows security updates still install on metered connections.
- Nothing is permanently deleted. Startup apps are disabled the same way Task Manager does it.
- The auto-repair script lives in `C:\ProgramData\SuperFastGo`, locked so only administrators can change it.

## Download & run

Download **SuperFastGo.exe** from the [latest release](../../releases/latest) and double-click it. Nothing to install.
If Windows shows *"Windows protected your PC"*, click **More info → Run anyway** (normal for new free apps without a paid code-signing certificate).

Prefer scripts? The [`scripts/`](scripts) folder has the same logic as plain PowerShell. Double-click `Enable SuperFast Go.bat`, `Undo SuperFast Go.bat` or `Lock Brave.bat`.

## Build it yourself

Requirements: Windows 10/11 and MinGW-w64 GCC.

```bat
winget install BrechtSanders.WinLibs.POSIX.UCRT
build.bat
```

The result is `build\SuperFastGo.exe`, a single statically linked file built with pure Win32 + GDI+ (no other DLLs). The PowerShell scripts are embedded as resources.

| Path | What |
|---|---|
| `src/main.cpp` | The whole app: UI, illustrations, network meter, connection detection, script runner |
| `scripts/` | `Enable-LowDataMode.ps1`, `Undo-LowDataMode.ps1`, `Lock-Brave.ps1` (+ `.bat` launchers) |
| `docs/` | The website (GitHub Pages) |
| `tools/` | Icon generator and screenshot helper |

Preview any screen without clicking through: `SuperFastGo.exe --page 2 --method 1 --os 0 --step 1` (page 0–6, method 0 = hotspot / 1 = USB, os 0 = Android / 1 = iPhone).

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org) *(application in progress)*.

Releases are built from this repository by [GitHub Actions](.github/workflows/release.yml) and each signing request is approved manually by a maintainer. Committers, reviewers and approvers: [Kannampuzha](https://github.com/Kannampuzha). Full policy, privacy policy and uninstall steps: **[code signing policy](https://kannampuzha.github.io/superfast-go/code-signing-policy.html)**.

**Privacy:** this program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

**Uninstall:** Dashboard → *Undo everything* restores every setting and removes the scheduled task, sign-in entry and `C:\ProgramData\SuperFastGo`. Then delete `SuperFastGo.exe`.

## License

**Public domain ([The Unlicense](LICENSE)).** Copy it, change it, translate it, share it, sell it. Do whatever you like, no permission needed.

---
*SuperFast Go is a FlyHigh Education Foundation project.*
