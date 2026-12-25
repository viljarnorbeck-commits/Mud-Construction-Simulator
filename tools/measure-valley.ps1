param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Output,
    [ValidateSet('Default','Quality','Balanced','Performance','Saved')][string]$Preset='Default',
    [ValidateRange(640,7680)][int]$Width=1920,
    [ValidateRange(6,90)][int]$Seconds=14,
    [ValidateRange(1,16)][int]$Passes=1,
    [switch]$Atlas,[string]$SaveCopy,[string]$Profile,[switch]$Visible,[switch]$Approach,[switch]$CrossingOnly
)
$ErrorActionPreference='Stop'
if($CrossingOnly -and !$Atlas){throw 'Use -Atlas with -CrossingOnly'}
$root=Split-Path -Parent $PSScriptRoot
$game=(Resolve-Path -LiteralPath (Join-Path $Package 'MudConstructionSimulator/Binaries/Win64/MudConstructionSimulator-Win64-Shipping.exe')).Path
if(Test-Path -LiteralPath $Output){throw "Use a fresh output directory to avoid stale measurements: $Output"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
$user=Join-Path $out 'User'
$dir=Join-Path $user 'Saved/Survey'
[void](New-Item -ItemType Directory -Force -Path $dir)
if($Preset -eq 'Saved'){
    if(!$Profile){throw 'Use -Profile with a saved GameUserSettings.ini file.'}
    $windows=Join-Path $user 'Saved/Config/Windows'
    [void](New-Item -ItemType Directory -Force -Path $windows)
    Copy-Item -LiteralPath $Profile -Destination "$windows/GameUserSettings.ini"
}
$height=[int]($Width*9/16)
$worldDir=if($Atlas){"$out/World"}else{"$dir/Work"}
$arguments=@('/Game/Generated/Valley','-ForceRes','-windowed','-unattended','-nosound','-NoSplash',
    "-ResX=$Width","-ResY=$height","-MudSeconds=$Seconds","-MudPasses=$Passes",('-UserDir="{0}"' -f $user),('-MudProfileDir="{0}"' -f $worldDir))
if($Approach){$arguments+='-MudApproach'}
if(!$Visible){$arguments+='-RenderOffscreen'}
if($Preset -notin 'Saved','Default'){$arguments+="-MudPreset=$Preset"}
if($Atlas){
    $arguments+='-MudAtlas'
    if($SaveCopy){
        [void](New-Item -ItemType Directory -Path "$out/World")
        Copy-Item -LiteralPath $SaveCopy -Destination "$out/World/Valley.json"
        $arguments+='-MudReadCopy'
    }
    $world=Get-Content (Join-Path $root 'Content/World/world.json') -Raw | ConvertFrom-Json
    $views=@('cut,156,1638,14','waterwork,958,1562,19','tracks,156,1643,14','cabin,127,1631,13','gate,565,1630,23','forest,1536,1408,30','ford,968,1560,43','north,1160,820,45')
    foreach($group in 'buildSites','piles','challenges','mudPits'){
        foreach($p in $world.$group){
            $views+=[string]::Format([Globalization.CultureInfo]::InvariantCulture,'{0},{1},{2},{3}',$group,$p.x,$p.y,45)
        }
    }
    # Overlapping near-vertical views cover the full 2048 m valley.
    foreach($x in 256,768,1280,1792){foreach($y in 256,768,1280,1792){$views+="sector,$x,$y,840"}}
    $views+=@('rack,1425,1400,12','depot,137.5,1555,9')
    $crossing=@('crossing,968,1559,63','approach,945,1559,21','exit,992,1559,24','load,942,1559,11')
    if($CrossingOnly){$views=$crossing}else{$views+=$crossing}
    $views|Set-Content "$dir/views.csv" -Encoding Ascii
}else{$arguments+=@('-MudMeasure','-MudSurveySave')}
$started=[DateTime]::UtcNow
$gpu=Get-Command nvidia-smi -ErrorAction SilentlyContinue
if($gpu){ & $gpu --query-gpu=name,driver_version,memory.total --format=csv | Set-Content "$out/adapter.csv" }
$style=if($Visible){'Normal'}else{'Hidden'}
$proc=Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game) -ArgumentList $arguments -WindowStyle $style -PassThru
while(!$proc.WaitForExit(950)){
    if($gpu){ & $gpu --query-gpu=timestamp,memory.used,utilization.gpu,power.draw,clocks.gr,temperature.gpu --format=csv,noheader,nounits|Add-Content "$out/gpu.csv" }
    if(([DateTime]::UtcNow-$started).TotalSeconds -gt (360+$Seconds*$Passes*5)){throw "Timeout. Check game PID $($proc.Id)"}
}
if($proc.ExitCode -ne 0){throw "Game exited with code $($proc.ExitCode)"}
foreach($file in 'frames.csv','profile.txt'){
    if((Get-Item "$dir/$file").LastWriteTimeUtc -lt $started.AddSeconds(-1)){throw "Stale file $file"}
    Copy-Item -LiteralPath "$dir/$file" -Destination $out
}
$actual=Get-Content -LiteralPath "$out/profile.txt" -Raw | ConvertFrom-StringData
# Preserve the measured data even when a window manager clamps the viewport.
$display=$actual.output
if(!$actual.internal -or $actual.internal -eq '0x0'){throw 'Missing internal render size'}
if($display -ne "${Width}x${height}"){Write-Warning "Requested ${Width}x${height}, measured $display"}
if($Atlas){
    if($SaveCopy -and !(Select-String -Quiet -LiteralPath "$out/profile.txt" -Pattern 'restored=1')){throw "Failed to load copy"}
    $images=@(Get-ChildItem "$dir/view-*.png"|Where-Object LastWriteTimeUtc -ge $started.AddSeconds(-1))
    if($images.Count -ne $views.Count){throw 'Incomplete photo survey'}
    Write-Output "$($images.Count) views in $dir"
    return
}
& "$PSScriptRoot/summarize-valley.ps1" -Output $out -Passes $Passes
