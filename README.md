<div align="center">
  <img src="data/io.github.marleys439.ktune.svg" width="96" height="96" alt="KTune icon" />
  <h1>KTune</h1>
  <p><strong>Free up space, tune performance and fix what slows KDE Plasma down</strong></p>
  <p>
    <a href="https://github.com/MarleyS439/ktune/actions/workflows/ci.yml"><img src="https://github.com/MarleyS439/ktune/actions/workflows/ci.yml/badge.svg" alt="CI" /></a>
    <a href="https://github.com/MarleyS439/ktune/releases/latest"><img src="https://img.shields.io/github/v/release/MarleyS439/ktune" alt="Latest release" /></a>
    <img src="https://img.shields.io/badge/Desktop-KDE%20Plasma%206-1D99F3.svg" alt="KDE Plasma 6" />
    <img src="https://img.shields.io/badge/Qt-6.6%2B-41CD52.svg" alt="Qt 6.6+" />
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-Proprietary%2C%20free%20to%20use-lightgrey.svg" alt="License: proprietary, free to use" /></a>
  </p>
  <p>
    <a href="https://marleys439.github.io/ktune/"><strong>Website</strong></a> ·
    <a href="https://github.com/MarleyS439/ktune/releases/latest"><strong>Download</strong></a> ·
    <a href="README.pt-BR.md">Português (Brasil)</a>
  </p>
</div>

---

**KTune** is a native desktop app for **KDE Plasma 6** (**C++20 / Qt 6 / Kirigami / Breeze**) that frees up storage, tunes performance and diagnoses problems, each with a one-click fix. Every system change is recorded and can be undone, and every cleanup can be simulated first.

The interface is available in **English** and **Brazilian Portuguese**.

## Screenshots

<p align="center">
  <img src="docs/screenshots/overview.png" width="49%" alt="Overview: health score, vital signs and what to fix" />
  <img src="docs/screenshots/cleanup.png" width="49%" alt="Cleanup with safety levels, Simulate and Trash" />
  <img src="docs/screenshots/disk-usage.png" width="49%" alt="Disk usage with protected items" />
  <img src="docs/screenshots/processes-dark.png" width="49%" alt="Live process list in Breeze Dark" />
</p>

## Install

Download the latest version from the [releases page](https://github.com/MarleyS439/ktune/releases/latest). On Arch Linux and up-to-date derivatives (CachyOS, EndeavourOS), use the `.pkg.tar.zst` package:

```bash
sha256sum -c SHA256SUMS --ignore-missing
sudo pacman -U ktune-*-x86_64.pkg.tar.zst
```

On other distributions, build from source (see [Build, install and test](#build-install-and-test)). KTune needs KDE Plasma 6 with KDE Frameworks 6.18 or newer.

## Features

1. **Overview:** what is wrong right now and how to fix it. A health score, four vital signs (disk, memory, CPU, startup) and the list of problems found, each with a **Fix** or **Details** button. Checks adapt to the hardware: without Wi-Fi, an SSD or sched_ext, the matching checks are hidden and do not affect the score.
2. **Storage**
   * *Cleanup:* caches and other targets sorted by safety (Safe / Development / Review first / Junk and leftovers), with an optional Snapper snapshot taken **before** anything is removed. **Simulate** lists exactly what would be deleted, moved to the Trash or run as administrator, without changing anything or asking for a password.
     * *Trash:* only what has been there for more than 30 days is selected; recently deleted items are listed separately, under "Review first".
     * *Junk:* unfinished downloads (`.part`, `.crdownload`), macOS/Windows files (`.DS_Store`, `Thumbs.db`, AppleDouble `._*` checked by signature), crash leftovers (ELF core dumps, `hs_err_pid*.log`) and editor backup/swap files. Each kind needs a minimum age and goes to the **Trash** instead of being deleted.
     * *Leftovers of removed programs:* folders in `~/.config`, `~/.local/share`, `~/.cache`, hidden home folders and `~/.var/app` that match no installed package, executable, `.desktop` entry or Flatpak, unchanged for 14 days. They start unselected and go to the Trash.
     * Every path is checked again right before removal (files open in a program are skipped), and the list of what was removed is kept in `~/.local/share/ktune/clean-logs/`.
   * *Disk usage:* partitions, the 30 largest items, old builds, downloads older than 60 days and duplicates (hard links are not counted as duplicates).
     * Every item gets a risk rating. Main folders, keys (`.ssh`, `.gnupg`), Git internals, encrypted vaults, backup repositories (bup/Kup, borg, restic), files in use and anything already in the Trash are **protected** and have no remove button. E-mail/browser profiles, Wine prefixes, Steam, cloud-synced folders and files inside Git projects are marked **careful**, with the reason. Folders have a *See what is inside* button.
     * *Old builds:* `build`, `dist`, `target` and similar folders only count when the parent is a project of the matching kind (`CMakeLists.txt`, `package.json`, `Cargo.toml`…) and Git tracks nothing inside them; their age is that of the newest file inside. Python environments (`.venv` with `pyvenv.cfg`) are labelled.
     * *Duplicates:* compares content byte by byte, skipping program folders, caches, builds, the Trash, backups and vaults. The copy that stays is suggested by location (personal folders over Downloads/temporary folders), name (`(1)`, `copy`, `backup`, `~`) and date, and can be changed. Selected copies are compared again with the one that stays before they go to the Trash, and the whole operation can be simulated.
3. **Performance**
   * *Tuning:* reversible profiles, power profile, sched_ext scheduler, swappiness, earlyoom, Baloo exclusions, VA-API in browsers and Wi-Fi power saving. Each setting lives in one place.
   * *Processes:* a **live** list (every 1, 2 or 5 s) read straight from `/proc`: CPU and disk per second, measured between two samples as a share of the whole processor, plus CPU, memory and process totals. Updates pause by themselves while the pointer is over the list, while a dialog is open, when the window is minimized or another page is shown; there is also a pause button. Processes can be ended safely.
4. **Startup:** boot time, slowest services, waiting for the network at boot, login apps and services.
5. **Diagnostics**
   * *System health:* CPU temperature and clock, sensors, disks, battery wear, failed services, boot errors, broken shortcuts and package integrity (`pacman -Qk`). The full hardware inventory is left to KInfoCenter.
   * *History and automation:* a log of changes that can be undone one by one or all at once, and a weekly automatic cleanup (`systemd --user` timer).

### Filters
Every list has a search field (`Ctrl+F`; `Esc` clears it) that ignores accents and case and accepts several words. Depending on the list, there are also categories with item counts, size or state filters, and sorting:

| List | Filter by | Sort by |
| --- | --- | --- |
| Cleanup | Safe, Development, Review first, Junk and leftovers, Needs password, Selected | size, name |
| Disk usage | Folders, Files, minimum size | size, age, name |
| Duplicates | minimum size (when searching and in the list), hidden folders | space to free, name |
| Processes | Using the CPU, Can be ended, Protected | memory, CPU, disk now, disk in total, name |
| Startup | Login apps, System services, User services, state | memory, boot time, name |
| Diagnostics | Failed services, Logged errors; Shortcuts, Links; packages (search only) | — |
| History | Active, Undone; Cleanups, Profiles | — |

## Architecture and privilege separation
1. **Interface (`src/app/qml/` + `TuneController`):** runs without privileges. Actions that change the system never run in parallel.
2. **Data collection and automation (`src/core/`):** reads `/proc`, `/sys`, `lsblk`, `systemctl`, `systemd-analyze` and so on in user space, with `LC_ALL=C` for commands whose output is parsed.
3. **Explicit elevation through `polkit` (`pkexec`):** only real administrative actions ask for authentication, with a preview of the command. The previous state is saved to `~/.local/share/ktune/os_history.json` before every change.
4. **Path guard (`src/core/pathguard.*`):** every removal offered by the interface is rated (protected / careful / free) with a written reason, and rated again right before anything is moved or deleted, including a check for files open in `/proc/<pid>/fd`. Junk and leftovers live in `src/core/junkscanner.*`.

**Simulation mode (`--mock`):** sample data only; no action changes the system and the real home folder is never scanned. To simulate a cleanup with real data, use the **Simulate** button on the page itself.

## Dependencies
* **Build:** CMake >= 3.22, Extra CMake Modules (ECM >= 6.18), a C++20 compiler, `gettext`.
* **Qt / KDE:** Qt >= 6.6 (`Core`, `Gui`, `Widgets`, `Qml`, `Quick`, `QuickControls2`, `Concurrent`, `Network`, `Test`), KDE Frameworks >= 6.18 (`CoreAddons`, `Config`, `I18n`, `Notifications`, `DBusAddons`, `ColorScheme`, `Crash`, `IconThemes`, `Kirigami`), `KF6KirigamiAddons >= 1.4`.
* **Optional at runtime (safe fallback when missing):** `polkit`, `systemd`, `NetworkManager`, `libva-utils` (`vainfo`), `mesa-utils` (`glxinfo`), `vulkan-tools` (`vulkaninfo`), `usbutils`, `pciutils`, `scx-scheds` (`scxctl`), `snapper`, `pacman-contrib` (`paccache`).

## Build, install and test
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build
```

The license allows building the official, unmodified source code for your own use.

To try the interface safely, without changing anything on the host:
```bash
ktune --mock
```

The screenshots in `docs/screenshots/` are generated from the sample data, in Breeze Light and Breeze Dark, with `tools/screenshots.sh`.

## Continuous integration
* **CI** (`.github/workflows/ci.yml`): on every push and pull request, builds in an Arch Linux container, runs the tests (`QT_QPA_PLATFORM=offscreen`), validates the metainfo, the `.desktop` entry and the translations, and checks the license declared in every file.
* **Release** (`.github/workflows/release.yml`): when a `vX.Y.Z` tag is pushed, checks that the version matches in `CMakeLists.txt`, `PKGBUILD` and the metainfo, builds the Arch package from the tag with `packaging/PKGBUILD`, and publishes the package and `SHA256SUMS` to the release. Release notes come from `.github/release-notes/vX.Y.Z.md` when that file exists.
* **Website** (`docs/`): published with GitHub Pages at <https://marleys439.github.io/ktune/>.

To ship a version: update the version in the three files, write the notes, commit, then run `git tag -a vX.Y.Z -m "KTune X.Y.Z" && git push origin main vX.Y.Z`.

## License
Copyright © 2026 MarleyS439. All rights reserved.

KTune is **proprietary software**. Anyone, including companies, may download the official releases and install and use them for free, on any number of computers. Redistributing it (including on the AUR, Flathub or app stores), selling it, modifying it, creating derivative versions or reusing the code in other projects is **not** allowed without written permission. The source code is public for reference and security review only. See [LICENSE](LICENSE) for the full terms; to ask for other permissions, open an issue.

Versions 1.1.0 and 1.2.0 were first published under the GNU GPL, version 3, until 5 December 2026, and copies of those versions obtained under it remain under the GPL. From the next version on, KTune is proprietary software.

Third-party libraries used by KTune (Qt, KDE Frameworks) remain under their own licenses. See [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
