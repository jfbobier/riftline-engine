# SPDX-License-Identifier: MIT
# Check a source checkout after build.cmd engine-check.
param([string]$ReferenceEngine)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$temp=Join-Path $root ('agent-output\verify-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp -Force|Out-Null
& "$root\rift-sdk.exe" generate $temp |Out-Null
if ($LASTEXITCODE) {throw 'SDK export failed'}
foreach($path in @('API.json','Schemas/settings.schema.json','settings.example.ini','CVars.md')) {
    $source=[IO.File]::ReadAllText("$root\engine\Agent\$path").Replace([string][char]13,'')
    if ($source -cne [IO.File]::ReadAllText("$temp\$path")) {throw "Regenerate $path with rift sdk generate"}
}
$api=[IO.File]::ReadAllText("$temp\API.json")|ConvertFrom-Json
$schema=[IO.File]::ReadAllText("$temp\Schemas\settings.schema.json")|ConvertFrom-Json
foreach($module in $api.modules) {
    if (!(Test-Path "$root\engine\include\rift\$($module.header)") -or !(Test-Path "$root\engine\$($module.example)")) {throw "Stale module $($module.name)"}
}
foreach ($setting in $api.settings) {
    if (!$schema.properties.PSObject.Properties[$setting.name]) {throw "No schema for $($setting.name)"}
}
if (Test-Path "$root\games\black-tide") {
    $lock=[IO.File]::ReadAllText("$root\engine.lock.json")|ConvertFrom-Json
    if ($lock.sdkRevision -ne $api.revision) {throw 'SDK signature mismatch'}
    if ($ReferenceEngine) {
        $id=git -C $ReferenceEngine rev-parse HEAD
        if ($LASTEXITCODE -or $id -ne $lock.baseCommit) {throw 'Unexpected source engine base'}
    }
    $tracked=@(git -C $root ls-files --cached --others --exclude-standard engine)
    if ($LASTEXITCODE -or $tracked.Count -ne @($lock.files.PSObject.Properties).Count) {throw 'Engine file set changed'}
    $trees=@($root)
    if ($ReferenceEngine) {$trees+=$ReferenceEngine}
    foreach ($tree in $trees) {
        $hashes=@($tracked|git -C $tree hash-object --stdin-paths)
        if ($LASTEXITCODE -or $hashes.Count -ne $tracked.Count) {throw "Cannot hash $tree"}
        for ($i=0;$i -lt $tracked.Count;$i++) {
            $key=$tracked[$i]
            if ($hashes[$i] -ne $lock.files.$key) {throw "Snapshot mismatch in $tree at $key"}
        }
    }
    if (Test-Path "$root\Riftline.exe") {
        $description=& "$root\rift.cmd" sdk describe --json |Out-String|ConvertFrom-Json
        if ($LASTEXITCODE -or $description.revision -ne $api.revision -or $description.actions.Count -ne 8) {throw 'Client SDK mismatch'}
        foreach ($mode in @('true','false')) {
            $report=& "$root\rift.cmd" test combat.single-press "--set=jobs.parallel=$mode"|Out-String|ConvertFrom-Json
            if ($LASTEXITCODE -or !$report.ok -or $report.actual.steps -ne 2 -or $report.actual.shots -ne 1) {throw 'Single press failed'}
        }
    }
}
Write-Output "Verified SDK $($api.sdk) revision $($api.revision)"
