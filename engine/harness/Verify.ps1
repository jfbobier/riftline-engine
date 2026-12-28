# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [switch] $Game,
    [switch] $FourK,
    [string] $OutputDirectory=(Join-Path $PWD 'xr-capture')
)
$ErrorActionPreference='Stop'
$runner=Join-Path $PSScriptRoot 'Test-OpenXR.ps1'
$settings=@{OutputDirectory=$OutputDirectory}
& $runner @settings
& $runner @settings -DX12
if ($Game) {
    $settings.Executable=Join-Path $PSScriptRoot '..\..\Riftline.exe'
    & $runner @settings -Stop 1
    & $runner @settings -Stop 28 -ExerciseActions
    & $runner @settings -Stop 27 -ExpectStickMotion -StairTest
    & $runner @settings -Stop 28 -Deck underpass
    & $runner @settings -Stop 28 -Deck skybridge
    & $runner @settings -Stop 75 -DX12
}
if ($FourK) {
    & $runner @settings -Width 3840 -Height 2160 -Stop 28
    & $runner @settings -Width 3840 -Height 2160 -Stop 75 -DX12
}
