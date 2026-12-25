# Third-Party Licenses, Attributions & Trademark Notice

This open-source project redistributes **zero proprietary software, headers, libraries, or configuration files** from The Foundry Visionmongers Ltd. All NDK plugins dynamically link against the user's own locally installed Nuke NDK (`DDImage`) at build and runtime.

## 1. OpenColorIO & Compiled Dependencies (`dist/`)
The prebuilt `OpenColorIO_2_6.dll` and CLI utilities in `dist/bin/` are built from open-source **OpenColorIO v2.6.0** (Academy Software Foundation) and its open-source dependencies:

| Component | License | Project / Source |
|---|---|---|
| **OpenColorIO (v2.6.0)** | BSD-3-Clause | https://github.com/AcademySoftwareFoundation/OpenColorIO |
| **OpenColorIO ACES Built-in Configs** | BSD-3-Clause | https://github.com/AcademySoftwareFoundation/OpenColorIO-Config-ACES |
| **OpenEXR & Imath** | BSD-3-Clause | https://github.com/AcademySoftwareFoundation/openexr |
| **yaml-cpp** | MIT | https://github.com/jbeder/yaml-cpp |
| **pystring** | BSD-3-Clause | https://github.com/imageworks/pystring |
| **Expat** | MIT | https://github.com/libexpat/libexpat |
| **Little CMS (lcms2)** | MIT | https://github.com/mm2/Little-CMS |
| **zlib & minizip-ng** | Zlib | https://github.com/madler/zlib |

## 2. Tutorial Video Example Footage Attribution
The 30-second tutorial video (`video/nuke13_ociov2_8bit_workflow_tutorial_30s.mp4`) includes brief screen-captured frames of the open movie *Tears of Steel*:
- **Attribution**: `(CC) Blender Foundation | mango.blender.org`
- **License**: Creative Commons Attribution 3.0 Unported (CC BY 3.0) — https://creativecommons.org/licenses/by/3.0/

## 3. Trademark Disclaimer
Nuke and NukeX are registered trademarks of **The Foundry Visionmongers Ltd.**  
This project is an independent, community-maintained open-source plugin suite and is not affiliated with, endorsed by, or sponsored by Foundry. Users must hold their own valid Nuke license to run Nuke and compile NDK plugins.
