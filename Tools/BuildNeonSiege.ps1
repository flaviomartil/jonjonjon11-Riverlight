<#
.SYNOPSIS
    Build a standalone Current Exchange candidate in a new archive.
.EXAMPLE
    .\Tools\BuildNeonSiege.ps1 -Configuration Development -DryRun
.EXAMPLE
    .\Tools\BuildNeonSiege.ps1 -Configuration Shipping -ArchiveDirectory F:\Releases\Preview1
.DESCRIPTION
    Run against an isolated checkout with its Editor closed. Shipping requires
    SkyCourt and ?NeonBattle=1 as the release checkout's startup settings.
    The archive is ready for testing once Evidence\stage-receipt.json exists.
#>
[CmdletBinding()]
param(
    [ValidateSet('Development', 'Shipping')]
    [string]$Configuration = 'Development',
    [string]$ArchiveDirectory,
    [string]$EngineRoot = 'C:\Program Files\Epic Games\UE_5.8',
    [switch]$IncludePrivateRoster,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $ProjectRoot 'RiverlightUnreal.uproject'
$RunUAT = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
$UnrealPak = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealPak.exe'
$Engine = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine\Build\Build.version') -Raw | ConvertFrom-Json
if ($Engine.MajorVersion -ne 5 -or $Engine.MinorVersion -ne 8 -or
    $Engine.PatchVersion -ne 2 -or $Engine.Changelist -ne 56702186) {
    throw 'Use Unreal Engine 5.8.2 CL 56702186.'
}

$Content = Join-Path $ProjectRoot 'Content'
$RequiredExports = @(
    'Maps/SkyCourt.umap'
    'Riverlight/Art/NeonSiege/M_MeridianCampingSky.uasset'
    'Riverlight/Art/NeonSiege/T_MeridianMilkyWay.uasset'
    'Riverlight/Art/NeonSiege/M_CurrentExchangeRunnel.uasset'
    'Riverlight/Art/Cyberspace/M_SectorAlloy.uasset'
)
foreach ($File in @($Project, $RunUAT, $UnrealPak) + ($RequiredExports | ForEach-Object { Join-Path $Content $_ })) {
    if (!(Test-Path -LiteralPath $File -PathType Leaf)) { throw "Missing build input $File" }
}

# UGameInstance::StartGameInstance discards desktop map arguments in Shipping.
$LaunchURL = '/Game/Maps/SkyCourt?NeonBattle=1'
$EngineIni = Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config\DefaultEngine.ini') -Raw
$MapsSection = [regex]::Match($EngineIni, '(?ims)^\[/Script/EngineSettings\.GameMapsSettings\]\s*(.*?)(?=^\[|\z)').Groups[1].Value
if ($Configuration -eq 'Shipping' -and
    ($MapsSection -notmatch '(?im)^\s*GameDefaultMap\s*=\s*/Game/Maps/SkyCourt(?:\.SkyCourt)?\s*$' -or
     $MapsSection -notmatch '(?im)^\s*LocalMapOptions\s*=\s*\?NeonBattle=1\s*$')) {
    throw 'Set GameDefaultMap=/Game/Maps/SkyCourt and LocalMapOptions=?NeonBattle=1 in the isolated Shipping checkout under [/Script/EngineSettings.GameMapsSettings] in Config/DefaultEngine.ini.'
}

if (!$ArchiveDirectory) {
    $Stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss')
    $ArchiveDirectory = Join-Path $ProjectRoot "Builds\NeonSiege-$Configuration-$Stamp"
}
$Archive = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ArchiveDirectory)
if (Test-Path -LiteralPath $Archive) { throw "Choose a new archive directory. This path already exists: $Archive" }

# Native gameplay loads these assets by name. Private roster support requires
# an explicit development build and only uses the installed character folders.
$CookDirectories = @(
    'Riverlight/Art/Cyberspace'
    'Riverlight/Art/NeonSiege'
    'Riverlight/Art/RelayWaterfront'
    'Riverlight/Art/Sunbreak'
    'Riverlight/Audio/KineticCourtyard'
    'Riverlight/Kinetic/Animation'
    'Characters/Mannequins/Anims/Unarmed/Attack'
)
if ($IncludePrivateRoster) {
    if ($Configuration -ne 'Development') { throw 'The private roster is available for Development builds only.' }
    $Roster = Join-Path $Content 'Characters/VRoidRoster'
    $CookDirectories += 'Characters/VRoidRoster/Retarget'
    foreach ($Folder in Get-ChildItem -LiteralPath $Roster -Directory) {
        $Avatar = $Folder.Name
        $CookDirectories += "Characters/VRoidRoster/$Avatar/$Avatar/SkeletalMeshes", "Characters/VRoidRoster/$Avatar/GameplayMaterials"
    }
}
$CookDirectories = @($CookDirectories | Where-Object { Test-Path -LiteralPath (Join-Path $Content $_) -PathType Container })
$CookPaths = $CookDirectories | ForEach-Object { (Join-Path $Content $_).Replace('\', '/') }
if ($Content.Contains('+')) { throw 'Use a checkout path without + because BuildCookRun separates cook directories with +.' }

# Pass executor flags at the top level of UBT, outside the UAT target strings.
$Build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$CompilerOptions = @("-Project=$Project", '-WaitMutex', '-NoHotReloadFromIDE', '-MaxParallelActions=12', '-NoUBA')
$Arguments = @(
    'BuildCookRun', "-project=$Project", '-noP4', '-platform=Win64', "-clientconfig=$Configuration",
    '-skipbuild', '-skipbuildeditor', '-cook', '-stage', '-pak', '-iostore', '-archive', "-archivedirectory=$Archive",
    "-cookdir=$($CookPaths -join '+')", '-AdditionalCookerOptions=-nullrhi -nosplash -NoLiveCoding -nohmd',
    '-unattended', '-utf8output'
)
if ($Configuration -eq 'Shipping') { $Arguments += '-nodebuginfo' }
if ($DryRun) {
    [ordered]@{ build = $Build; options = $CompilerOptions; targets = @('RiverlightUnrealEditor Win64 Development', "RiverlightUnreal Win64 $Configuration"); uat = $RunUAT; arguments = $Arguments; route = $LaunchURL; required_exports = $RequiredExports } | ConvertTo-Json
    return
}

# Reserve this name before invoking UAT. A failed run leaves its own archive
# for diagnosis and cannot overwrite an earlier candidate or its launcher.
New-Item -ItemType Directory -Path $Archive | Out-Null
$Evidence = New-Item -ItemType Directory -Path (Join-Path $Archive 'Evidence')
$Started = [DateTime]::UtcNow
$Inputs = @('RiverlightUnreal.uproject', 'Config/DefaultEngine.ini', 'Config/DefaultGame.ini', 'Tools/BuildNeonSiege.ps1')
$InputHashes = [ordered]@{}
foreach ($Name in $Inputs) {
    $InputHashes[$Name] = (Get-FileHash -LiteralPath (Join-Path $ProjectRoot $Name) -Algorithm SHA256).Hash
}
& $Build RiverlightUnrealEditor Win64 Development @CompilerOptions
if ($LASTEXITCODE -ne 0) { throw "Editor target failed with exit code $LASTEXITCODE." }
& $Build RiverlightUnreal Win64 $Configuration @CompilerOptions
if ($LASTEXITCODE -ne 0) { throw "Game target failed with exit code $LASTEXITCODE." }
& $RunUAT @Arguments
if ($LASTEXITCODE -ne 0) { throw "BuildCookRun failed with exit code $LASTEXITCODE." }

$Windows = Join-Path $Archive 'Windows'
$Paks = Join-Path $Windows 'RiverlightUnreal\Content\Paks'
$Container = Join-Path $Paks 'RiverlightUnreal-Windows.utoc'
$Inventory = Join-Path $Evidence.FullName 'windows-iostore.csv'
& $UnrealPak "-ListContainer=$Container" "-Csv=$Inventory" -unattended
if ($LASTEXITCODE -ne 0) { throw "IoStore inspection failed with exit code $LASTEXITCODE." }
$ExportPaths = Get-Content -LiteralPath $Inventory | ForEach-Object {
    if ($_ -match ',\s*\.\./\.\./\.\./RiverlightUnreal/Content/([^,]+),.*,\s*ExportBundleData,') { $Matches[1] }
}
foreach ($Path in $RequiredExports) {
    if ($Path -notin $ExportPaths) { throw "Missing cooked export $Path" }
}
if ($Configuration -eq 'Shipping' -and ($ExportPaths -match '^(Characters/VRoidRoster|Riverlight/Art/PrivateUnity)/')) {
    throw 'The Shipping package contains private roster or Unity exports. Review the map dependencies.'
}

$Launcher = Join-Path $Archive 'PLAY-NEON-SIEGE.cmd'
@"
@echo off
setlocal DisableDelayedExpansion
set "PACKAGE=%~dp0Windows"
if not exist "%PACKAGE%\RiverlightUnreal.exe" exit /b 1
start "Riverlight Neon Siege" /D "%PACKAGE%" "%PACKAGE%\RiverlightUnreal.exe" "$LaunchURL" -nohmd
"@ | Set-Content -LiteralPath $Launcher -Encoding Ascii

$Player = 'RiverlightUnreal.exe'
if ($Configuration -eq 'Shipping') { $Player = 'RiverlightUnreal-Win64-Shipping.exe' }
$Files = @(
    $Launcher
    $Inventory
    (Join-Path $Windows 'RiverlightUnreal.exe')
    (Join-Path $Windows "RiverlightUnreal\Binaries\Win64\$Player")
    $Container
    (Join-Path $Paks 'RiverlightUnreal-Windows.ucas')
    (Join-Path $Paks 'RiverlightUnreal-Windows.pak')
)
$Hashes = [ordered]@{}
foreach ($File in $Files) {
    $Name = $File.Substring($Archive.Length).TrimStart('\').Replace('\', '/')
    $Hashes[$Name] = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash
}
$Receipt = [ordered]@{
    candidate = 'Neon Siege'
    engine = $Engine
    target = "RiverlightUnreal Win64 $Configuration"
    started_utc = $Started.ToString('o')
    finished_utc = [DateTime]::UtcNow.ToString('o')
    desktop_launch_url = $LaunchURL
    build_input_sha256 = $InputHashes
    cook_directories = $CookDirectories
    verified_exports = $RequiredExports
    sha256 = $Hashes
    verification = 'Win64 build, cook, stage and listed IoStore exports. Gameplay, physical input, XR, multiplayer and performance await qualification.'
}
$Receipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $Evidence.FullName 'stage-receipt.json') -Encoding UTF8
Write-Host "Candidate ready for testing in $Archive"
