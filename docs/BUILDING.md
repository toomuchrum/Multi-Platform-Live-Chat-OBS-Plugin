# Building and testing Multi-Platform Live Chat

The supported Windows plugin target is **OBS Studio 33.0.3, x64**, built
with the same OBS source SDK, Qt 6.11.1 and the MSVC 14.44 toolset. This is
not the old OBS 30 build and not a MinGW build.

## Standalone tests

On a Linux or Windows development machine with CMake 3.28+, a complete Qt
6.5+ installation including Core, Network, WebSockets and Test, and a C++20
compiler:

    cmake -S . -B build/core-tests -DCHAT_BUILD_PLUGIN=OFF -DCHAT_BUILD_TESTS=ON
    cmake --build build/core-tests --parallel
    ctest --test-dir build/core-tests --output-on-failure

For multi-configuration generators, add --config Release to the build and
-C Release to CTest. These are local/offline tests: no OBS process, accounts,
real chat relays, live streams, or authentication credentials should be used.

## Exact Windows plugin build

Prerequisites (not installed by the script):

- Visual Studio 2026 C++ desktop development workload or Build Tools.
- MSVC v143 14.44 and Windows SDK 10.0.26100.0, as selected by the official OBS 33.0.3 presets.
- CMake 4.2+ (supports the Visual Studio 18 2026 generator).
- PowerShell, Windows tar, Internet access, and enough disk space for the SDK.

Run from this project's development checkout:

    ./scripts/Build-Windows.ps1 -PreflightOnly
    ./scripts/Build-Windows.ps1

The script checksum-verifies the official OBS 33.0.3 source release,
OBS's pinned October 23, 2026 dependencies, and the upstream Qt WebSockets
6.11.1 source archive. It builds **only the development libobs/frontend API
targets** from the OBS source, then builds the missing Qt WebSockets module
against the exact OBS-provided Qt bundle and links the plugin using the
SDK's exported CMake targets. An installed OBS is not used as an SDK.

OBS 33.0.3 includes Qt Core/Gui/Widgets/Network but does **not** ship Qt
WebSockets. The package therefore includes the supplemental matching
Qt6WebSockets.dll beside the plugin and its upstream corresponding source.
It never bundles or replaces the host's Qt6Core.dll, Qt6Gui.dll,
Qt6Widgets.dll, Qt6Network.dll, qwindows.dll or OBS DLLs.
The OBS Qt distribution also disables QtTest, so the core test job uses a
separate full Qt development distribution.

All source downloads, development builds, and a staged ZIP with its SHA-256
are confined to build/obs33 inside the checkout. The script does not launch
OBS, modify settings, install anything into OBS, or publish a release. An
incomplete extraction or bad cached checksum stops the script rather than
silently overwriting it. Use a new build directory if recovery is necessary.

The GitHub workflow uses the same Windows runner family as OBS
(windows-2025-vs2026) and separately runs core tests. A passing artifact
is not proof of live chat service compatibility or successful OBS loading.

## Staged package layout for OBS 33

The ZIP contains these items:

    multi-platform-chat/
      multi-platform-chat.dll
      Qt6WebSockets.dll
      data/
        locale/
        ui/
    third-party/
      QtWebSockets/
    browser-collector/    (if present in source)
    BUILDING.md

With OBS closed and after a separate isolated smoke test, the
multi-platform-chat folder belongs in the following OBS 33 location:

- Normal installed OBS: C:\ProgramData\obs-studio\plugins\
- Portable OBS: <OBS root>\plugins\ (e.g. E:\obs-studio\plugins\)

Do not place third-party plugins in OBS 33's core directory, copy DLLs to
the OBS executable folder, or overwrite the legacy plugin. After a successful
isolated test, any old copy must be backed up separately before an approved
deployment. The browser collector, if included, is a separate opt-in
component; do not install it or enable any chat capture without the owner's
choice.

An actual Windows build, DLL-export/dependency inspection and isolated
OBS 33 launch should precede any production installation. Native platform
receipts, browser selector integrations and real audience chat are different
tests from compiling the plugin. Check using authorized accounts or controlled
offline fixtures; don't use private keys or fake chat events to claim live
platform support.

## Primary references

- OBS Studio 33.0.3 release and source checksums:
  https://github.com/obsproject/obs-studio/releases/tag/33.0.3
- Exact platform toolchain and dependency versions:
  https://github.com/obsproject/obs-studio/blob/33.0.3/CMakePresets.json
- Official OBS dependencies and checksums:
  https://github.com/obsproject/obs-deps/releases/tag/2026-10-23
- Official OBS plugin template linking and SDK patterns:
  https://github.com/obsproject/obs-plugintemplate
- OBS 33 modern plugin locations:
  https://obsproject.com/kb/legacy-plugin-developer-info
- Qt WebSockets 6.11.1 source checksum:
  https://download.qt.io/official_releases/qt/6.11/6.11.1/submodules/qtwebsockets-everywhere-src-6.11.1.zip.mirrorlist

