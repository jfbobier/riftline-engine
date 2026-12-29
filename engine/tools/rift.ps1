# SPDX-License-Identifier: MIT
# Use positional arguments so --set=key=value can appear more than once.
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$game=Join-Path $root 'Riftline.exe'
$tool=Join-Path $root 'rift-sdk.exe'
$hasGame=Test-Path -LiteralPath $game
$WarningPreference='SilentlyContinue'
$verb=$args[0]
$subject=$args[1]
$cli=@($args)
$directory=$null
function Write-Result($value) { $value | ConvertTo-Json -Depth 12 -Compress }
function Invoke-Client([string[]]$options) {
    if (!$hasGame) {throw 'Build Black Tide with build.cmd first'}
    $quoted=foreach($option in $options) {
        if ($option.Contains('"')) {throw 'Unexpected quotation mark in argument'}
        '"'+$option+'"'
    }
    $info=New-Object System.Diagnostics.ProcessStartInfo
    $info.FileName=$game
    $info.Arguments=$quoted -join ' '
    $info.WorkingDirectory=$directory
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.WindowStyle='Hidden'
    $process=[Diagnostics.Process]::Start($info)
    if (!$process.WaitForExit(900000)) {throw 'Client did not exit in 15 minutes'}
    return $process.ExitCode
}
function Get-Metrics($file,$column) {
    $rows=@(Import-Csv -LiteralPath $file)
    $skip=[Math]::Min(44,[int]($rows.Count/3))
    $values=@($rows | Select-Object -Skip $skip | ForEach-Object {[double]::Parse($_.$column,[cultureinfo]::InvariantCulture)} | Sort-Object)
    if (!$values.Count) {throw "No samples in $file"}
    [ordered]@{count=$values.Count;warmup=$skip;median=$values[[Math]::Ceiling($values.Count*.5)-1];p95=$values[[Math]::Ceiling($values.Count*.95)-1]}
}
function Invoke-Stereo($parameters,$label) {
    $parameters.OutputDirectory=Join-Path $directory $label
    & "$root\engine\harness\Test-OpenXR.ps1" @parameters | Out-Null
    $run=(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Directory | Select-Object -First 1).FullName
    $details=Get-Content -Raw -LiteralPath "$run\result.json"|ConvertFrom-Json
    $item=[ordered]@{ok=$true;artifacts=$run;stereo=$details}
    if ($hasGame) {
        $caps=Get-Content -Raw -LiteralPath "$run\Capabilities.json"|ConvertFrom-Json
        $item.runtime=$caps.runtime
        $item.fallback=@($caps.settings|Where-Object {$_.requested -ne $_.effective}|Select-Object name,requested,effective,reason)
        if ($parameters.Profile) {
            $item.gpuMs=Get-Metrics "$run\GpuTimes.csv" 'gpu_ms'
            $item.cpuSimulationMs=Get-Metrics "$run\CpuTimes.csv" 'simulation_ms'
            $item.cpuWallMs=Get-Metrics "$run\CpuTimes.csv" 'wall_ms'
        }
    }
    return $item
}
try {
    if (!$verb -or $verb -eq '--help') {
        Write-Result @{sdk=@('describe','list-cvars','schedule','capabilities','schema','generate');game=$hasGame;verbs=@('level validate','reference','test','profile','capture','tune')}
        exit 0
    }
    if ($verb -eq 'sdk' -and (!$hasGame -or $subject -eq 'generate')) {
        if (!(Test-Path -LiteralPath $tool)) {throw 'Run build.cmd rift-sdk first'}
        if ($subject -eq 'generate') {& $tool generate "$root\engine\Agent"} else {& $tool @cli}
        exit $LASTEXITCODE
    }
    $directory=Join-Path $root ('agent-output\'+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $directory -Force | Out-Null
    $forward=@()
    foreach ($a in $cli) {
        if ($a -match '^--(config|live|arsenal|contract)=(.+)$') {
            $forward+="--$($Matches[1])=$((Resolve-Path -LiteralPath $Matches[2]).Path)"
        } elseif ($a -like '--output=*') {throw 'The runner owns the output path'}
        else {$forward+=$a}
    }
    if ($verb -eq 'sdk' -or ($verb -eq 'test' -and $subject -in @('input.single-press','combat.single-press'))) {
        $file=Join-Path $directory 'report.json'
        $status=Invoke-Client ($forward+@("--output=$file"))
        if (!(Test-Path -LiteralPath $file)) {throw "No report from client, status $status"}
        [IO.File]::ReadAllText($file)
        exit $status
    }
    $options=@($forward|Where-Object {$_ -like '--*' -and $_ -ne '--json'})
    if ($verb -eq 'reference') {
        $backend='auto'
        $samples=32
        $width=384
        $launch=@('--capture','--reference')
        foreach ($opt in $options) {
            switch -Regex ($opt) {
                '^--backend=(auto|export|falcor|cpu)$' {$backend=$Matches[1]}
                '^--samples=(\d+)$' {$samples=[int]$Matches[1]}
                '^--width=(\d+)$' {$width=[int]$Matches[1]}
                '^--(low|dx12|rtx-ultra|no-volumes|no-ssr|no-dynamic-gi|contract=.+|stop=\d+|set=.+)$' {$launch+=$opt}
                default {throw "Unknown reference option $opt"}
            }
        }
        $status=Invoke-Client $launch
        if ($status -or !(Test-Path "$directory\raster.bmp")) {throw "Reference capture failed in $directory"}
        if ($env:RIFT_REFERENCE_PYTHON) {
            & $env:RIFT_REFERENCE_PYTHON "$PSScriptRoot\reference.py" $directory --backend $backend --samples $samples --width $width
        } else {
            Push-Location $root
            try {
                $folder='agent-output/'+(Split-Path $directory -Leaf)
                & wsl.exe -d Arch --exec bash -c 'exec "$HOME/.cache/rift-reference/bin/python" engine/tools/reference.py "$@"' rift $folder --backend $backend --samples $samples --width $width
            } finally {Pop-Location}
        }
        $status=$LASTEXITCODE
        if (!(Test-Path "$directory\comparison.json")) {throw "Reference backend failed in $directory"}
        Write-Result @{ok=($status -eq 0);artifacts=$directory;comparison=(Get-Content "$directory\comparison.json" -Raw|ConvertFrom-Json)}
        exit $status
    }
    if ($verb -eq 'level' -or ($verb -eq 'test' -and $subject -in @('campaign','lighting'))) {
        if ($verb -eq 'level') {
            if ($subject -ne 'validate') {throw 'Use level validate [path.rift]'}
            $options+='--inspect'
            if ($cli[2] -and !$cli[2].StartsWith('--')) {$options+="--contract=$((Resolve-Path -LiteralPath $cli[2]).Path)"}
        } elseif ($subject -eq 'campaign') {$options+='--self-test'}
        else {$options+=@('--capture','--lighting')}
        $status=Invoke-Client $options
        $result=[ordered]@{ok=($status -eq 0);task=$subject;artifacts=$directory;exitCode=$status}
        if (Test-Path "$directory\levels.json") {
            $text=[IO.File]::ReadAllText("$directory\levels.json")
            if ($text -match '"rejected":(\d+),"replay":(true|false|null)') {
                $result.rejected=[int]$Matches[1]
                $result.replay=ConvertFrom-Json -InputObject $Matches[2]
            }
        }
        if (Test-Path "$directory\Riftline.log") {$result.log=@([IO.File]::ReadAllLines("$directory\Riftline.log") | Select-Object -Last 8)}
        Write-Result $result
        exit $status
    }
    if ($verb -notin @('profile','capture','tune') -and !($verb -eq 'test' -and $subject -eq 'openxr')) {throw 'Unknown rift command or test'}
    $params=@{Width=800;Height=880;Frames=32;Stop=1;Settings=@()}
    if ($hasGame) {$params.Executable=$game}
    if ($verb -in @('profile','tune')) {$params.Profile=$true;$params.Frames=136}
    foreach ($a in $options) {
        switch -Regex ($a) {
            '^--(mission|stop)=(\d+)$' {$params.Stop=[int]$Matches[2]}
            '^--(frames|width|height)=(\d+)$' {$params[$Matches[1]]=[int]$Matches[2]}
            '^--contract=(.+)$' {$params.Contract=$Matches[1]}
            '^--set=(.+)$' {$params.Settings+=$Matches[1]}
            '^--(dx12|low|serial|adaptive|bridge)$' {$params[$Matches[1]]=$true}
            '^--dual-pass$' {$params.DualPass=$true}
            '^--no-late$' {$params.Settings+='xr.latePose=false'}
            '^--no-vrs$' {$params.NoVRS=$true}
            '^--rtx-ultra$' {$params.Ultra=$true}
            '^--dlss-quality$' {$params.DLSSQuality=$true}
            '^--actions$' {$params.ExerciseActions=$true}
            '^--stereo$' {}
            default {throw "Unknown stereo option $a"}
        }
    }
    if ($verb -eq 'tune') {
        if (!$hasGame -or $params.DLSSQuality -or $params.Adaptive -or $params.Bridge -or $params.NoVRS -or $params.Settings.Count) {
            throw 'Tuning compares fixed native D3D12 at a single preset. Use --low, --stop and --frames.'
        }
        $params.DX12=$true
        $params.NoVRS=$true
        $baseline=Invoke-Stereo $params 'baseline'
        $params.NoVRS=$false
        $candidate=Invoke-Stereo $params 'peripheral'
        $available=$candidate.stereo.variableRate
        $use=$available -and ($candidate.gpuMs.median -lt $baseline.gpuMs.median*.97) -and ($candidate.gpuMs.p95 -le $baseline.gpuMs.p95*1.03)
        $path=Join-Path $directory 'recommendation.ini'
        [IO.File]::WriteAllText($path,"r.vrs="+$use.ToString().ToLowerInvariant())
        Write-Result @{ok=$true;available=$available;enableVRS=$use;recommendation=$path;baseline=$baseline;candidate=$candidate}
        exit 0
    }
    $result=Invoke-Stereo $params 'stereo'
    Write-Result $result
    exit 0
} catch {
    Write-Result @{ok=$false;message=$_.Exception.Message;artifacts=$directory}
    exit 2
}
