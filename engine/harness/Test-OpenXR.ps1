# SPDX-License-Identifier: MIT
# All runtime, layer and input overrides belong to this child process.
[CmdletBinding()]
param(
    [string] $Manifest = (Join-Path $PSScriptRoot 'bin\sim.json'),
    [string] $Executable = (Join-Path $PSScriptRoot 'bin\xr-probe.exe'),
    [string] $OutputDirectory = (Join-Path $PWD 'xr-capture'),
    [ValidateRange(320,4096)] [int] $Width = 1280,
    [ValidateRange(240,4096)] [int] $Height = 1400,
    [ValidateRange(1,75)] [int] $Stop = 1,
    [string] $Contract,
    [switch] $ExpectStickMotion,
    [switch] $StairTest,
    [switch] $ExerciseActions,
    [switch] $DX12,
    [switch] $Ultra,
    [switch] $DLSSQuality,
    [switch] $TemporalInputs,
    [switch] $DualPass,
    [switch] $Profile,
    [switch] $Audio,
    [switch] $Adaptive,
    [switch] $NoCulling,
    [switch] $NoVRS,
    [switch] $Bridge,
    [switch] $Serial,
    [string[]] $Settings = @(),
    [ValidateRange(32,600)] [int] $Frames = 32,
    [switch] $Low,
    [ValidateSet('underpass','skybridge')] [string] $Deck,
    [string] $ValidationLayerDirectory = (Join-Path $PSScriptRoot "validation")
)
$ErrorActionPreference = 'Stop'
if ($Ultra) {
    if ($Low -or $Bridge) {throw 'Ultra requires native DX12 without -Low'}
    $DX12=$true
}
if ($DLSSQuality -or $TemporalInputs) {
    if ($Bridge -or ($DLSSQuality -and $TemporalInputs)) {throw "Choose one native D3D12 upscaling scenario"}
    $DX12=$true
}
if ($Bridge -and !$DX12) {throw "Specify -DX12 with -Bridge"}
$exe = (Resolve-Path -LiteralPath $Executable).Path
$probe = [IO.Path]::GetFileName($exe) -eq "xr-probe.exe"
if ($probe -and ($ExerciseActions -or $ExpectStickMotion -or $Deck -or $StairTest)) {throw "Use a game client for gameplay scenarios"}
if ($ExerciseActions -and $ExpectStickMotion) {throw "Choose one controller scenario"}
$manifestPath = (Resolve-Path -LiteralPath $Manifest).Path
$run = Join-Path $OutputDirectory ('run-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$data = Join-Path $run 'simulator'
New-Item -ItemType Directory -Path $data -Force | Out-Null
$run = (Resolve-Path -LiteralPath $run).Path
$data = (Resolve-Path -LiteralPath $data).Path
$log = Join-Path $run 'Riftline.log'
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = $exe
$start.UseShellExecute = $false
$start.WorkingDirectory = $run
$start.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden
$start.Arguments = "--xr-test --native --stop=$Stop"
if ($Contract) {
    if ($probe -or $Stop -gt 5) {throw 'Contracts require a game client and a stop between 1 and 5'}
    $contractFile=(Resolve-Path -LiteralPath $Contract).Path
    if ($contractFile.Contains('"')) {throw 'Invalid contract path'}
    $start.Arguments += ' "--contract='+$contractFile+'"'
}
if ($probe -and $Audio) {throw "The audio test requires a game client"}
if ($probe -and ($Frames -ne 32 -or $Profile -or $Adaptive -or $TemporalInputs -or $DLSSQuality)) {throw "Profiling requires a game client"}
if ($Audio) {$start.Arguments += " --test-audio"}
if ($Profile) {$start.Arguments += " --profile"}
if ($Adaptive) {$start.Arguments += " --adaptive"}
if ($NoCulling) {$start.Arguments += " --no-culling"}
if ($NoVRS) {$start.Arguments += " --no-vrs"}
if ($Bridge) {$start.Arguments += " --bridge"}
if ($Serial) {$start.Arguments += " --serial"}
if ($Frames -ne 32) {$start.Arguments += " --frames=$Frames"}
if ($DLSSQuality) {$start.Arguments += " --dlss-quality"}
if ($TemporalInputs) {$start.Arguments += " --test-temporal-inputs"}
if ($Ultra) {$start.Arguments += " --rtx-ultra"}
if ($DX12) {$start.Arguments += " --dx12"}
if ($DualPass) {$start.Arguments += " --dual-pass"}
if ($Low) {$start.Arguments += " --low"}
foreach ($setting in $Settings) {
    if ($setting -notmatch '^[a-zA-Z][a-zA-Z0-9.]*=[a-zA-Z0-9.+-]+$') {throw "Invalid setting $setting"}
    $start.Arguments += " --set=$setting"
}
if ($Deck) {
    if ($Stop -ne 28) {throw 'Use -Stop 28 for the Kite Market bridge test.'}
    $start.Arguments += " --$Deck"
}
if ($StairTest) {
    if (!$ExpectStickMotion -or $Stop -ne 27) {throw 'Stair test uses -Stop 27 -ExpectStickMotion and the stick simulator'}
    $start.Arguments += " --stairs"
}
$start.EnvironmentVariables['XR_RUNTIME_JSON'] = $manifestPath
$start.EnvironmentVariables['SIMXR_DATA_DIR'] = $data
$start.EnvironmentVariables['SIMXR_AUTOMATION_ONLY'] = '1'
$scenario = if ($ExerciseActions) {'abilities'} elseif ($ExpectStickMotion) {'stairs'} else {'tracking'}
$start.EnvironmentVariables['RIFT_SIM_SCENARIO'] = $scenario
if ($ValidationLayerDirectory) {
    $start.EnvironmentVariables['XR_API_LAYER_PATH'] = (Resolve-Path -LiteralPath $ValidationLayerDirectory).Path
    $start.EnvironmentVariables['XR_ENABLE_API_LAYERS'] = 'XR_APILAYER_LUNARG_core_validation'
    $start.EnvironmentVariables['XR_CORE_VALIDATION_EXPORT_TYPE'] = 'text'
    $start.EnvironmentVariables['XR_CORE_VALIDATION_FILE_NAME'] = 'validation.txt'
}
@{headset_profile='quest3';render_width=$Width;render_height=$Height;asymmetric_fov=$true;ipd_mm=64} |
    ConvertTo-Json | Set-Content -Encoding ascii -LiteralPath (Join-Path $data 'settings.json')
'{"hand":1,"posX":0.23,"posY":-0.2,"posZ":-0.4,"yaw":0,"pitch":0.10,"trigger":1}' |
    Set-Content -Encoding ascii -LiteralPath (Join-Path $data 'controller_pose_command.json')
$process = [System.Diagnostics.Process]::Start($start)
$limit = (Get-Date).AddSeconds(45)
while (!$process.HasExited -and (Get-Date) -lt $limit) {
    if ((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -SimpleMatch 'Frame 5 IPD' -Quiet)) {
        # Publish only complete JSON. The runtime polls the directory while
        # rendering and can consume an empty file during Set-Content.
        $pending = Join-Path $data 'head_pose_command.pending'
        $command = Join-Path $data 'head_pose_command.json'
        $ack = Join-Path $data 'command_ack.json'
        $pose = '{"x":0.1,"y":1.70,"z":0,"yaw":0.29,"pitch":0.12,"roll":0}'
        for ($attempt = 0; $attempt -lt 4 -and !$process.HasExited; $attempt++) {
            if (![IO.File]::Exists($command)) {
                [IO.File]::WriteAllText($pending, $pose, [Text.Encoding]::ASCII)
                [IO.File]::Move($pending, $command)
            }
            Start-Sleep -Milliseconds 45
            # The simulator can briefly lock the file as it writes.
            try {
                if ([IO.File]::Exists($ack) -and [IO.File]::ReadAllText($ack).Contains('head_pose')) {break}
            } catch [System.IO.IOException] {
                continue
            }
        }
        break
    }
    Start-Sleep -Milliseconds 10
}
if (!$process.WaitForExit((45000 + $Frames * 250))) { throw "Timeout. Check $log" }
if ($process.ExitCode -ne 0) { throw "Process exit $($process.ExitCode). Check $log" }
$lines = Get-Content -LiteralPath $log
$lines | Select-String 'Runtime|Render resolution|Frame 3 |Frame 23 |GPU render|Submitted|Exit'
if (!($lines -match "Submitted $Frames stereo frames, tracked 1, fired 1")) {throw "Input test failed. See $log"}
if ($Deck) {
    $target = if ($Deck -eq 'underpass') { 0 } else { 3.82 }
    $samples = $lines | Where-Object { $_ -match '^Frame [0-9]+ ' }
    if ($samples.Count -ne $Frames) {throw "Missing frame logs. See $log"}
    foreach ($frame in $samples) {
        if (!($frame -match 'offset [-0-9.]+,(-[0-9.]+) elevation ([-0-9.]+)') -or
            [math]::Abs([double]$Matches[1]+34.6) -gt .01 -or
            [math]::Abs([double]$Matches[2]-$target) -gt .01) {throw "Wrong deck on $frame"}
    }
}
if ($ExerciseActions) {
    foreach ($field in 'offhand','jet','focus','pull','recall','bash','dash'){
        if (!($lines -match (" "+$field+" 1 "))) {throw "Missing input $field in $log"}
    }
    if (!($lines -match ' slow [1-9]') -or !($lines -match ' lift [1-9]')) {throw "Power not engaged in $log"}
    $lines | Select-String '^Frame (4|11|26|30) '
}
if ($ExpectStickMotion) {
    # The bundled simulator drives the sticks for this run. One rightward
    # snap at startup, then the opposite 0.29 radian simulated head turn.
    if (!($lines -match 'head dir 0\.5[0-9]*,') -or !($lines -match 'head dir 0\.22[0-9]*,0\.11')) {
        throw "Expected a single snap turn followed by a head turn. See $log"
    }
    $frame = $lines | Where-Object { $_ -match '^Frame 31 ' } | Select-Object -First 1
    if (!($frame -match 'walk 0,1 offset ([0-9.]+),(-[0-9.]+)') -or
        [double]$Matches[1] -le 0.05 -or [double]$Matches[2] -ge -0.25) {
        throw "Forward stick movement was not observed. See $log"
    }
    if ($StairTest) {
        if (!($frame -match 'elevation ([0-9.]+)') -or [double]$Matches[1] -le .45) {throw "No stair climb observed. See $log"}
    }
} elseif (!($lines -match 'head dir -0.28[0-9]*,0.11')) {throw "Head pose update was not observed. See $log"}
foreach ($file in 'left03.bmp','right03.bmp','left23.bmp','right23.bmp') {
    if (!(Test-Path -LiteralPath (Join-Path $run $file))) { throw "Missing $file" }
}
if ($ValidationLayerDirectory) {
    $validation = Get-Content -LiteralPath (Join-Path $run 'validation.txt')
    if (!($validation -match 'initialized') -or ($validation -match 'VALID_ERROR|VALID_WARNING')) {
        throw "Check validation.txt in $run"
    }
}
if ($DX12 -and !($lines -match 'D3D12 direct queue')) {throw "D3D12 path unavailable. See $log"}
$native12 = [bool]($lines -match 'D3D12 direct queue, native graphics')
if ($DX12 -and !$Bridge -and !$probe -and (Test-Path (Join-Path (Split-Path $exe) 'Riftline12.dll')) -and !$native12) {
    throw "Native D3D12 module failed to start. See $log"
}
if ($Bridge -and $native12) {throw "Bridge override ignored. See $log"}
$expectedViews=$Frames*2
if ($TemporalInputs -and !($lines -match "^Temporal input views $expectedViews$")) {throw "Missing temporal eye inputs. See $log"}
if ($TemporalInputs -and @($lines -match '^Checked temporal eye [01] .* invalid 0$').Count -ne 4) {throw "Incomplete temporal readback checks. See $log"}
$evaluated=[bool]($lines -match "^DLSS completed $expectedViews evaluations across $Frames frames$")
if ($DLSSQuality -and ($lines -match '^DLSS Quality ') -and !$evaluated) {throw "DLSS stopped after startup. See $log"}
if ($DLSSQuality -and !$evaluated) {Write-Warning "DLSS did not run. Testing fallback only. See $log"}
if ($NoVRS -and ($lines -match '^VRS image ')) {throw "VRS override ignored. See $log"}
if ($Profile -and !(Test-Path -LiteralPath (Join-Path $run 'GpuTimes.csv'))) {throw "No GPU timings in $run"}
if ($DualPass -and ($lines -match 'stereo instanced')) {throw "Dual-pass override ignored. See $log"}
if ($probe -or ($lines -match 'Radiance flags')) {
    function Get-CaptureDigest([string]$file) {
        $algorithm=[Security.Cryptography.SHA256]::Create()
        try {[BitConverter]::ToString($algorithm.ComputeHash([IO.File]::ReadAllBytes($file)))}
        finally {$algorithm.Dispose()}
    }
    foreach ($pair in @('left03,right03','left23,right23','left03,left23')) {
        $a,$b=$pair.Split(',')
        if ((Get-CaptureDigest (Join-Path $run "$a.bmp")) -eq (Get-CaptureDigest (Join-Path $run "$b.bmp"))) {
            throw "Identical probe frames $a and $b in $run"
        }
    }
}
[ordered]@{
    passed=$true
    client=[IO.Path]::GetFileName($exe)
    scenario=$scenario
    stop=if (!$probe) {$Stop} else {$null}
    contract=if ($Contract) {[IO.Path]::GetFileName($Contract)} else {$null}
    deck=$Deck
    graphics=if ($DX12) {'D3D12'} else {'D3D11'}
    backend=if ($native12) {'D3D12'} elseif ($DX12) {'D3D11On12'} else {'D3D11'}
    dlssQuality=$evaluated
    temporalInputs=[bool]$TemporalInputs
    variableRate=[bool]($lines -match '^VRS image ')
    instanced=[bool]($lines -match 'stereo instanced')
    low=[bool]$Low
    validation=[bool]$ValidationLayerDirectory
    width=$Width
    height=$Height
    stereoFrames=$Frames
    adaptive=[bool]$Adaptive
    profile=[bool]$Profile
    audio=[bool]$Audio
    captures=@('left03.bmp','right03.bmp','left23.bmp','right23.bmp')
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $run 'result.json') -Encoding ascii
Write-Output "Passed. See $run"
