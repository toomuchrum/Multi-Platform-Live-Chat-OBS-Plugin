# Build/stage this plugin without touching any OBS install or user settings.
# Source archives and hashes are from the OBS 33.0.3 release and presets,
# obs-deps 2026-10-23 release, and Qt's source archive metadata.
[CmdletBinding()]
param([switch]$PreflightOnly)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$work = Join-Path $repo 'build\obs33'
$generator = 'Visual Studio 18 2026'
$arch = 'x64,version=10.0.26100.0'
$toolset = 'v143,version=14.44'
$config = 'RelWithDebInfo'

function Invoke-Checked {
    param([string]$Exe, [string[]]$Arguments)
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe exited with code $LASTEXITCODE." }
}

$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake) {
    throw 'CMake 4.2+ is required (Visual Studio 18 2026 generator). No files or OBS settings changed.'
}
$cmake = $cmake.Source
if ((& $cmake --help | Out-String) -notmatch [regex]::Escape($generator)) {
    throw 'This CMake does not support the Visual Studio 18 2026 generator.'
}
$vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio 2026 with C++ Build Tools, MSVC 14.44 and SDK 26100 is required.'
}
$vsPath = & $vswhere -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    throw 'Visual Studio 2026 C++ tools not found. Use the matching GitHub Actions runner or install the build prerequisites separately.'
}
Write-Host "Found CMake and VS 2026 at $vsPath"
if ($PreflightOnly) { return }

function Get-VerifiedArchive {
    param([string]$Uri, [string]$Path, [string]$Sha256)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        $temporary = "$Path.download-$([guid]::NewGuid().ToString('N'))"
        Invoke-WebRequest -UseBasicParsing -Uri $Uri -OutFile $temporary
        if ((Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash -ne $Sha256) {
            throw "Download failed SHA-256 validation: $Uri"
        }
        Move-Item -LiteralPath $temporary -Destination $Path
    }
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Sha256) {
        throw "Cached archive SHA-256 mismatch: $Path. Do not reuse it."
    }
}
function Expand-VerifiedArchive {
    param([string]$Archive, [string]$Destination, [switch]$TarGz)
    $marker = Join-Path $Destination '.extracted'
    if (Test-Path -LiteralPath $Destination) {
        if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) {
            throw "Incomplete extraction in $Destination. Use a fresh build directory."
        }
        return
    }
    New-Item -ItemType Directory -Path $Destination | Out-Null
    if ($TarGz) {
        Invoke-Checked -Exe 'tar.exe' -Arguments @('-xzf', $Archive, '-C', $Destination)
    } else {
        Expand-Archive -LiteralPath $Archive -DestinationPath $Destination
    }
    New-Item -ItemType File -Path $marker | Out-Null
}
function Find-SourceRoot {
    param([string]$Destination, [string]$Required)
    if (Test-Path -LiteralPath (Join-Path $Destination $Required)) { return $Destination }
    $matches = @(Get-ChildItem -LiteralPath $Destination -Directory | Where-Object {
        Test-Path -LiteralPath (Join-Path $_.FullName $Required)
    })
    if ($matches.Count -ne 1) { throw "Could not uniquely locate $Required inside $Destination." }
    return $matches[0].FullName
}
function Assert-QtVersion {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Expected Qt module missing: $Path" }
    $v = (Get-Item -LiteralPath $Path).VersionInfo
    if (($v.FileMajorPart -ne 6) -or ($v.FileMinorPart -ne 11) -or ($v.FileBuildPart -ne 1)) {
        throw "Expected Qt 6.11.1 at $Path; found $($v.FileVersion)."
    }
}

New-Item -ItemType Directory -Path $work -Force | Out-Null
$sourceArchive = Join-Path $work 'OBS-Studio-33.0.3-Sources.tar.gz'
Get-VerifiedArchive 'https://github.com/obsproject/obs-studio/releases/download/33.0.3/OBS-Studio-33.0.3-Sources.tar.gz' $sourceArchive '784879e4ce0c5cc69a34bb6ae0ed7f0a7c5fad59950ba04c3b43614f1df41a0c'
$sourceDestination = Join-Path $work 'obs-source'
Expand-VerifiedArchive $sourceArchive $sourceDestination -TarGz
$obsSource = Find-SourceRoot $sourceDestination 'CMakePresets.json'

# Seed verified archives for OBS's own dependency configurator.
$deps = Join-Path $obsSource '.deps'
New-Item -ItemType Directory -Path $deps -Force | Out-Null
$baseArchive = Join-Path $deps 'windows-deps-2026-10-23-x64.zip'
$qtArchive = Join-Path $deps 'windows-deps-qt6-2026-10-23-x64.zip'
Get-VerifiedArchive 'https://github.com/obsproject/obs-deps/releases/download/2026-10-23/windows-deps-2026-10-23-x64.zip' $baseArchive '7508972a867a0ef68c26cd8bdba61fd999edd0a92fa9eb9585774de9bf51bfbe'
Get-VerifiedArchive 'https://github.com/obsproject/obs-deps/releases/download/2026-10-23/windows-deps-qt6-2026-10-23-x64.zip' $qtArchive '78cd7a138464bb6edcdd3b85fcd63a5a7c69e369629963f3bc395bab74fb3f47'

# Build only libobs and frontend API import libraries / development headers.
# No OBS app, browser, plugins, streaming, or user configuration is needed.
$obsBuild = Join-Path $work 'obs-sdk-build'
$sdk = Join-Path $work 'obs-sdk'
Invoke-Checked $cmake @(
    '-S', $obsSource, '-B', $obsBuild, '-G', $generator, '-A', $arch, '-T', $toolset,
    '-DOBS_VERSION_OVERRIDE:STRING=33.0.3', '-DENABLE_PLUGINS:BOOL=OFF',
    '-DENABLE_FRONTEND:BOOL=OFF', '-DENABLE_BROWSER:BOOL=OFF', '-DENABLE_SCRIPTING:BOOL=OFF',
    '-DCMAKE_FIND_USE_PACKAGE_REGISTRY:BOOL=OFF', '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY:BOOL=OFF'
)
Invoke-Checked $cmake @('--build', $obsBuild, '--config', $config, '--target', 'obs-frontend-api', '--parallel')
Invoke-Checked $cmake @('--install', $obsBuild, '--config', $config, '--component', 'Development', '--prefix', $sdk)

$qtRoot = Join-Path $deps 'obs-deps-qt6-2026-10-23-x64'
$prebuilt = Join-Path $deps 'obs-deps-2026-10-23-x64'
Assert-QtVersion (Join-Path $qtRoot 'bin\Qt6Core.dll')
if (-not (Test-Path -LiteralPath (Join-Path $qtRoot 'lib\cmake\Qt6BuildInternals\Qt6BuildInternalsConfig.cmake'))) {
    throw 'Official OBS Qt bundle lacks Qt BuildInternals; cannot safely build a matching QtWebSockets module.'
}

# Qt WebSockets is not in OBS's Qt bundle. Build that one add-on module
# from unmodified official Qt 6.11.1 sources with the same Qt/toolchain.
$socketArchive = Join-Path $work 'qtwebsockets-everywhere-src-6.11.1.zip'
Get-VerifiedArchive 'https://download.qt.io/official_releases/qt/6.11/6.11.1/submodules/qtwebsockets-everywhere-src-6.11.1.zip' $socketArchive '6b23015f4dd355241e2bfc1f4564a37529d7b6a85ea1fb2e7f445f360efbfac3'
$socketDestination = Join-Path $work 'qtwebsockets-source'
Expand-VerifiedArchive $socketArchive $socketDestination
$socketSource = Find-SourceRoot $socketDestination 'CMakeLists.txt'
$socketBuild = Join-Path $work 'qtwebsockets-build'
Invoke-Checked $cmake @(
    '-S', $socketSource, '-B', $socketBuild, '-G', $generator, '-A', $arch, '-T', $toolset,
    "-DCMAKE_PREFIX_PATH=$qtRoot", "-DCMAKE_INSTALL_PREFIX=$qtRoot",
    '-DQT_BUILD_TESTS:BOOL=OFF', '-DQT_BUILD_EXAMPLES:BOOL=OFF', '-DFEATURE_websockets_qml:BOOL=OFF',
    '-DCMAKE_FIND_USE_PACKAGE_REGISTRY:BOOL=OFF', '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY:BOOL=OFF'
)
Invoke-Checked $cmake @('--build', $socketBuild, '--config', $config, '--parallel')
Invoke-Checked $cmake @('--install', $socketBuild, '--config', $config)
Assert-QtVersion (Join-Path $qtRoot 'bin\Qt6WebSockets.dll')
Assert-QtVersion (Join-Path $qtRoot 'bin\Qt6Core.dll')

# Compile our plugin from the pinned SDK and Qt prefix.
$pluginBuild = Join-Path $work 'plugin-build'
$prefix = "$sdk;$prebuilt;$qtRoot"
Invoke-Checked $cmake @(
    '-S', $repo, '-B', $pluginBuild, '-G', $generator, '-A', $arch, '-T', $toolset,
    "-DCMAKE_PREFIX_PATH=$prefix", "-DQt6_DIR=$(Join-Path $qtRoot 'lib\cmake\Qt6')",
    '-DCHAT_BUILD_PLUGIN:BOOL=ON', '-DCHAT_BUILD_TESTS:BOOL=OFF',
    '-DCMAKE_FIND_USE_PACKAGE_REGISTRY:BOOL=OFF', '-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY:BOOL=OFF'
)
Invoke-Checked $cmake @('--build', $pluginBuild, '--config', $config, '--parallel')

# Package in a fresh directory: no legacy binaries or stale artifacts.
$stage = Join-Path $work "stage-$([guid]::NewGuid().ToString('N'))"
Invoke-Checked $cmake @('--install', $pluginBuild, '--config', $config, '--prefix', $stage, '--component', 'Runtime')
$module = Join-Path $stage 'multi-platform-chat'
if (-not (Test-Path -LiteralPath (Join-Path $module 'multi-platform-chat.dll') -PathType Leaf)) {
    throw 'Plugin DLL is absent from its OBS 33 package layout.'
}
Assert-QtVersion (Join-Path $module 'Qt6WebSockets.dll')
$unexpected = @(Get-ChildItem -LiteralPath $stage -Recurse -File -Filter 'Qt6*.dll' | Where-Object Name -ne 'Qt6WebSockets.dll')
if ($unexpected.Count -gt 0) { throw 'Refusing to publish a package containing OBS-owned Qt libraries.' }

# Include the matching Qt WebSockets source archive and license materials.
$thirdParty = Join-Path $stage 'third-party\QtWebSockets'
New-Item -ItemType Directory -Path $thirdParty | Out-Null
Copy-Item -LiteralPath $socketArchive -Destination $thirdParty
$socketLicenses = Join-Path $socketSource 'LICENSES'
if (Test-Path -LiteralPath $socketLicenses -PathType Container) {
    Copy-Item -LiteralPath $socketLicenses -Destination $thirdParty -Recurse
}
@'
Qt WebSockets 6.11.1: The Qt Company Ltd and contributors.
Source archive and accompanying upstream license files are included here.
Qt WebSockets is dynamically linked and separately licensed from this plugin.
Official source: https://download.qt.io/official_releases/qt/6.11/6.11.1/submodules/
Build recipe: scripts/Build-Windows.ps1 in the plugin's source repository.
This package deliberately excludes Qt's Core, Network, Widgets, Gui and platform
libraries; these are supplied by OBS 33.0.3 itself.
'@ | Set-Content -LiteralPath (Join-Path $thirdParty 'NOTICE.txt') -Encoding utf8
Copy-Item -LiteralPath (Join-Path $repo 'docs\BUILDING.md') -Destination (Join-Path $stage 'BUILDING.md')

$out = Join-Path $work "multi-platform-chat-obs33-x64-$([guid]::NewGuid().ToString('N')).zip"
Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $out -CompressionLevel Optimal
$hash = (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $([IO.Path]::GetFileName($out))" | Set-Content -LiteralPath "$out.sha256" -Encoding ascii
Write-Host "Staged plugin package: $out"
Write-Host "SHA256: $hash"
Write-Host 'No files were copied into OBS, no application was launched, and no settings were changed.'
if ($env:GITHUB_OUTPUT) {
    "archive=$out" >> $env:GITHUB_OUTPUT
    "checksum=$out.sha256" >> $env:GITHUB_OUTPUT
}

