# SPDX-License-Identifier: MIT
# One capture per view, with optional regression checks against a previous report.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $Manifest,
    [ValidateSet('auto','cpu','export','falcor')][string] $Backend='auto',
    [ValidateSet('laptop','high','ultra')][string] $Tier='high',
    [ValidateRange(1,4096)][int] $Samples=32,
    [ValidateRange(64,8192)][int] $Width=320,
    [string] $Only,
    [string] $Baseline,
    [ValidateRange(0,1)][double] $MaxIncrease=.02
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$manifestObject=Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json
if ($manifestObject.schema -ne 1 -or !$manifestObject.views) {throw 'Invalid reference manifest'}
$views=@($manifestObject.views | Where-Object {!$Only -or $_.id -eq $Only})
if (!$views.Count) {throw 'No such camera'}
if ($Baseline) {
    $before=Get-Content -LiteralPath $Baseline -Raw | ConvertFrom-Json
    if ($before.tier -ne $Tier -or $Backend -eq 'export') {throw 'Baseline requires comparable render settings'}
}
$report=Join-Path $root ('agent-output\review-'+[guid]::NewGuid().ToString('N')+'.json')
$summary=[ordered]@{schema=1;ok=$true;tier=$Tier;backend=$Backend;report=$report;results=@()}
foreach($v in $views) {
    if ($v.id -notmatch '^[a-z0-9_-]+$' -or $v.stop -notmatch '^[1-9]\d*$') {throw 'Invalid view'}
    $argsList=@('reference',"--backend=$Backend","--samples=$Samples","--width=$Width","--stop=$($v.stop)",'--dx12')
    if ($v.contract) {
        if ($v.contract -notmatch '^[a-zA-Z0-9_/-]+\.rift$' -or $v.contract.StartsWith('/')) {throw 'Invalid contract path'}
        $argsList+="--contract=$($v.contract)"
    }
    if ($Tier -eq 'laptop') {$argsList+='--low'}
    if ($Tier -eq 'ultra') {$argsList+='--rtx-ultra'}
    Push-Location $root
    try {$response=& "$root/rift.cmd" @argsList | ConvertFrom-Json}
    finally {Pop-Location}
    $cmp=$response.comparison
    $record=[ordered]@{id=$v.id;ok=[bool]$response.ok;artifacts=$response.artifacts;comparison=$cmp}
    if (!$response.ok) {$record.problem=if ($response.message) {$response.message} else {$cmp.falcorError}}
    elseif ($Tier -eq 'ultra' -and !(Select-String -Path "$($response.artifacts)/Riftline.log" -Pattern 'effective RTX [1-9]' -Quiet)) {
        $record.ok=$false
        $record.problem='Inline ray queries did not run'
    }
    elseif ($Baseline) {
        $old=@($before.results|Where-Object {$_.id -eq $v.id})
        $prior=$old[0].comparison
        if ($old.Count -ne 1 -or !$old[0].ok -or !$cmp.matched -or !$prior.matched -or
            $prior.backend -ne $cmp.backend -or $prior.metric -ne $cmp.metric -or
            $prior.pbrtSha256 -ne $cmp.pbrtSha256 -or $prior.sceneSha256 -ne $cmp.sceneSha256) {
            $record.ok=$false
            $record.problem='Missing baseline or scene, camera, samples, metric or backend changed'
        } else {
            $record.change=$cmp.rgbMAE-$prior.rgbMAE
            if ($record.change -gt $MaxIncrease) {
                $record.ok=$false
                $record.problem='Filtered RGB error exceeded tolerance. Inspect the marked tiles.'
            }
        }
    }
    if (!$record.ok) {$summary.ok=$false}
    $summary.results+=$record
}
$json=$summary|ConvertTo-Json -Depth 12
[IO.File]::WriteAllText($report,$json)
$json
if (!$summary.ok) {exit 1}
