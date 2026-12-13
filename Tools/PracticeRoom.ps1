# Run from the extracted preview directory. This tool makes no network configuration changes.
[CmdletBinding(DefaultParameterSetName='Solo')]
param(
    [Parameter(Mandatory,ParameterSetName='Host')][switch]$HostRoom,
    [Parameter(Mandatory,ParameterSetName='Join')][ValidatePattern('^[A-Za-z0-9][A-Za-z0-9.-]{0,252}$')][string]$Join,
    [ValidateRange(1,65535)][int]$Port=7777,
    [Parameter(ParameterSetName='Host')][switch]$LocalOnly,
    [switch]$PreviewCommand
)
$ErrorActionPreference='Stop'
$player=Join-Path $PSScriptRoot 'Windows\RiverlightUnreal.exe'
$launchArgs=@('-nohmd')
if ($HostRoom) {
    $launchArgs += @('-RiverlightHost',"-port=$Port")
    if ($LocalOnly) { $launchArgs += '-MULTIHOME=127.0.0.1' }
} elseif ($Join) {
    if ($Join.Contains('..') -or $Join.EndsWith('.')) { throw 'Use a hostname or IPv4 address.' }
    $launchArgs += "-RiverlightJoin=$($Join):$Port"
}
if ($PreviewCommand) { $launchArgs; return }
if (!(Test-Path -LiteralPath $player -PathType Leaf)) { throw 'Place this script alongside the extracted Windows folder.' }
Write-Host 'Read PLAYER-TERMS.txt before playing. Use only trusted groups.'
Start-Process -FilePath $player -ArgumentList $launchArgs -WorkingDirectory (Split-Path $player) -WindowStyle Normal
