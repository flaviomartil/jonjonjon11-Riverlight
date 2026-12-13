<#
.SYNOPSIS
    Restore Riverlight's exact template dependency set from an installed UE 5.8.2.
#>
[CmdletBinding()]
param(
    [string]$EngineRoot = 'C:\Program Files\Epic Games\UE_5.8',
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
$Project = Split-Path -Parent $PSScriptRoot
$Version = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine\Build\Build.version') -Raw | ConvertFrom-Json
if ($Version.MajorVersion -ne 5 -or $Version.MinorVersion -ne 8 -or
    $Version.PatchVersion -ne 2 -or $Version.Changelist -ne 56702186) {
    throw 'Install UE 5.8.2 CL 56702186 and its Templates and Feature Packs.'
}
$Template = Join-Path $EngineRoot 'Templates\TemplateResources\High\Characters\Content\Mannequins'
$Target = Join-Path $Project 'Content\Characters\Mannequins'
$Rows = @(Import-Csv -LiteralPath (Join-Path $PSScriptRoot 'TemplateAssets.csv'))
if ($Rows.Count -ne 54) { throw 'The template manifest should contain 54 files.' }
$Pending = @()
foreach ($Row in $Rows) {
    if ($Row.Path -notmatch '^[a-zA-Z0-9_/-]+\.uasset$' -or $Row.Path.StartsWith('/') -or
        $Row.SHA256 -notmatch '^[0-9a-fA-F]{64}$') {
        throw 'Check the template asset manifest format.'
    }
    $Source = Join-Path $Template $Row.Path
    $Destination = Join-Path $Target $Row.Path
    if (Test-Path -LiteralPath $Destination) {
        if ((Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash -ne $Row.SHA256) {
            throw "Local changes found in $Destination. Preserve the file before restoring."
        }
        continue
    }
    if ($CheckOnly) { throw "Run RestoreTemplateAssets.ps1 to restore $Destination" }
    if (!(Test-Path -LiteralPath $Source -PathType Leaf) -or
        (Get-FileHash -LiteralPath $Source -Algorithm SHA256).Hash -ne $Row.SHA256) {
        throw "Install Templates and Feature Packs for the pinned engine. Expected $Source"
    }
    $Pending += [pscustomobject]@{ Source=$Source; Destination=$Destination; Hash=$Row.SHA256 }
}
foreach ($Entry in $Pending) {
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Entry.Destination))
    [IO.File]::Copy($Entry.Source, $Entry.Destination, $false)
    if ((Get-FileHash -LiteralPath $Entry.Destination -Algorithm SHA256).Hash -ne $Entry.Hash) {
        throw "Copy verification failed at $($Entry.Destination)"
    }
}
Write-Host "Verified $($Rows.Count) Unreal template files. Restored $($Pending.Count)."
