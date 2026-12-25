# Nuke 13 — OpenColorIO v2.6+ (Nuke 17-Aligned) Upgrade Suite

Cross-platform (**Windows, macOS, Linux**) native C++ NDK plugin suite and Python pipeline layer that upgrades legacy **Nuke 13.0** (OCIO 1.1.1) to run **OpenColorIO v2.6.0** (**ACES 2.1**, **ACES 2.0**, **ACES 1.3**, and official Foundry Nuke 17 OCIO configs) with **bit-exact (`0.00000000` delta) color math parity** and **Nuke 17-aligned UI & script exchange** — without modifying your Nuke installation.

---

## Quick Install (All Platforms)

Running the installer on **Windows, macOS, or Linux** gives you interactive prompts to pick:
1. **Which installed Nuke version** to target (auto-discovers all installed versions, or enter a custom path — creates a version-specific shortcut like `Nuke13.0v2 (OCIOv2)` so multiple Nuke versions never overwrite each other).
2. **Startup mode**: Dedicated shortcut only *(default — normal Nuke stays untouched)* or Auto-load in `~/.nuke/init.py`.
3. **OpenColorIO version** (when building from source): `v2.6.0` (ACES 2.1/2.0/1.3), `v2.5.2`, `latest` from GitHub, or any custom Git tag.

### Windows (PC)
- **Easy (Double-Click)**: Double-click **`install.bat`** (interactive picker).
- **PowerShell CLI / Automation**:
  ```powershell
  .\install.ps1                                              # Interactive picker
  .\install.ps1 -NukeDir "C:\Program Files\Nuke13.0v2" -NonInteractive
  .\install.ps1 -AutoLoad                                    # Also auto-load in ~/.nuke/init.py
  .\install.ps1 -Rebuild -OcioTag latest                     # Rebuild with latest OCIO from GitHub
  .\install.ps1 -Uninstall                                   # Cleanly remove shortcuts & hook
  ```

### macOS
Requires Xcode Command Line Tools (`xcode-select --install`), `cmake`, and `git` (`brew install cmake git`).
```bash
chmod +x install.sh scripts/upgrade_ocio.sh
./install.sh                                                 # Interactive picker
```
- Creates **`<NukeVersion> (OCIOv2).command`** on your Desktop (double-click in Finder to launch!).
- CLI flags: `--nuke-dir PATH`, `--ocio-tag v2.6.0|latest`, `--autoload`, `--rebuild`, `--yes`, `--uninstall`.

### Linux
Requires `g++`, `cmake`, and `git`. Automatically sets `_GLIBCXX_USE_CXX11_ABI=0` for Nuke 13.0 Linux NDK ABI compatibility.
```bash
chmod +x install.sh scripts/upgrade_ocio.sh
./install.sh                                                 # Interactive picker
```
- Creates **`launch_<NukeVersion>_ociov2.sh`** and registers **`<NukeVersion> (OCIOv2)`** in your Linux Applications menu (`~/.local/share/applications/`).
- CLI flags: `--nuke-dir PATH`, `--ocio-tag v2.6.0|latest`, `--autoload`, `--rebuild`, `--yes`, `--uninstall`.

---

## Included Nuke 17-Aligned Nodes (`Color → OCIOv2`)
| Node | Features |
|---|---|
| `OCIOv2ColorSpace` | `input`, `output`, `swap input/output`, `Context` tab, Roles, Named Transforms |
| `OCIOv2Display` | `input`, `display device`, `view transform`, `invert direction`, `saturation`, `gain`, `gamma`, `channel view`, `Context` tab — also drives Nuke's **Viewer Process** dropdown |
| `OCIOv2FileTransform` | `.clf` v3, `.ctf`, `.cube`, `.3dl`, `.cc`/`.ccc`/`.cdl`, `.spi1d`/`.spi3d`, `working space`, `invert direction` |
| `OCIOv2LookTransform` | `input`, `look`, `reload`, `invert direction`, `output`, `ignore errors`, `Context` tab |
| `OCIOv2CDLTransform` | `slope`, `offset`, `power`, `saturation`, `invert direction`, `working space`, `.cc`/`.ccc`/`.cdl` file loading |
| `OCIOv2NamedTransform` | OCIO v2.2+ Named Transforms, `invert direction`, `Context` tab |

## Included Pipeline & Client Handoff Tools (`OCIOv2` Menu)
- **Project Settings (`S` → `OCIOv2 Color`)**: Live config selector (auto-detects Nuke 17 Foundry configs if installed, plus built-in OCIO 2.6 ACES 2.1/2.0 configs and `custom`), Working Space, Monitor Display/Out, and Default LUT Settings.
- **`Read (OCIOv2)` (`Shift+R`) & `Write (OCIOv2)` (`Shift+W`)**: Single-node wrappers matching Nuke 17's Read/Write UI with automatic OCIO v2 File Rules / extension detection.
- **Nuke 13 ↔ Nuke 17 Client Script Exchange**:
  - `Export Script for Nuke 17 Client (.nk)...` — exports a clean native Nuke 17 `.nk` script (zero missing plugins, bit-exact color match).
  - `Convert Incoming Nuke 17 OCIO Nodes -> OCIOv2` — converts incoming Nuke 17 `OCIO*` nodes to live `OCIOv2*` nodes in Nuke 13.
- **Live Legacy Toggle**: Switch Viewer between `OCIOv2` and `Legacy Nuke 13 (sRGB / OCIO 1.1.1)` without restarting.

---

## Upgrading to Future OpenColorIO Versions (2.7, 2.8, etc.)
- **Windows**: Double-click **`Upgrade_OCIOv2.bat`** or run:
  ```powershell
  .\scripts\upgrade_ocio.ps1 -Tag latest
  ```
- **macOS / Linux**:
  ```bash
  ./scripts/upgrade_ocio.sh --tag latest
  ```

---

## License & Legal Notice
- This project is open-source under the **MIT License** (see `LICENSE`).
- OpenColorIO v2.6.0, its open-source dependencies, and the *Tears of Steel* tutorial footage (`(CC) Blender Foundation | mango.blender.org`, CC BY 3.0) are attributed in `THIRD_PARTY_LICENSES.md`.
- **Zero proprietary Foundry binaries, NDK headers, or OCIO config files are included or redistributed.** Nuke and NukeX are registered trademarks of The Foundry Visionmongers Ltd.; this is an independent open-source project.
