param([string]$Output='Saved/MaterialReview', [string]$EngineRoot='C:/Program Files/Epic Games/UE_5.7',
    [ValidateRange(640,7680)][int]$Width=1920, [ValidateRange(360,4320)][int]$Height=1080, [switch]$Offscreen,
    [switch]$Dozer,[switch]$Visual,[switch]$Ground,[switch]$PilesOnly,[switch]$Environment,[switch]$Fleet,[switch]$Film,[switch]$Finish,[switch]$Work,[switch]$Lighting,[string]$Project='MudConstructionSimulator.uproject')
$ErrorActionPreference='Stop'
if ($PilesOnly) { $Ground=$true }
if ($Film) { $Fleet=$true }
if ((@($Dozer,$Visual,$Ground,$Environment,$Fleet,$Finish,$Work,$Lighting) | Where-Object {$_}).Count -gt 1) { throw 'Choose one review mode.' }
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not [IO.Path]::IsPathRooted($Output)) { $Output=Join-Path $root $Output }
[void](New-Item -ItemType Directory -Force -Path $Output)
$editor=Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe'
if(-not [IO.Path]::IsPathRooted($Project)){$Project=Join-Path $root $Project}
$arguments=@(('"{0}"' -f $Project),
    '/Game/Generated/Valley','-game','-NoLiveCoding','-NoTraceServer','-NoSplash','-unattended','-windowed',
    ('-ResX='+$Width),('-ResY='+$Height),('-abslog="{0}"' -f (Join-Path $Output 'Render.log')),
    ('-UserDir="{0}/User"' -f $Output),'-MudPreset=Quality')
if ($Lighting) {
    $arguments+=@(('-MudLightingReview="{0}"' -f $Output),('-MudProfileDir="{0}/Isolated"' -f $Output),'-UseFixedTimeStep','-fps=12','-nosound')
} else { $arguments+=('-MudMaterialReview="{0}"' -f $Output) }
if ($Offscreen) { $arguments+=@('-RenderOffscreen','-ForceRes') }
if ($Dozer) { $arguments+='-MudDozerReview' }
if ($Visual) { $arguments+='-MudVisualReview' }
if ($Ground) { $arguments+='-MudGroundReview' }
if ($PilesOnly) { $arguments+='-MudPilesOnly' }
if ($Environment) { $arguments+=@('-MudEnvironmentReview','-UseFixedTimeStep','-fps=12') }
if ($Fleet) { $arguments+=@('-MudFleetReview','-UseFixedTimeStep','-fps=12','-nosound') }
if ($Finish) { $arguments+=@('-MudFinishReview','-UseFixedTimeStep','-fps=12','-nosound') }
if ($Work) { $arguments+=@('-MudWorkReview','-UseFixedTimeStep','-fps=12','-nosound') }
if ($Film) { $arguments+='-MudFleetFilm' }
$style=if($Offscreen){'Hidden'}else{'Normal'}
$started=[DateTime]::UtcNow
$process=Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle $style -PassThru
$timeout=if($Lighting -or $Work -or $Fleet -or $Finish -or $Visual -or $Ground -or $Environment){600000}else{240000}
if (-not $process.WaitForExit($timeout)) { $process.Kill(); throw "Rendering timed out. $Output" }
if ($process.ExitCode -ne 0) { throw "Rendering failed (exit $($process.ExitCode)). $Output" }
$files=if($Visual){'work.png','ground.png','shore.png','dozer.png','loading.png'}else{'near.png','overview.png','work.png','timings.csv'}
if($Ground){
    $files='dry','work','wet','pit','valley','minerals','tipped','cut','released','graded','travel-a','travel','travel-b' | ForEach-Object {"$_.png"}
    if($PilesOnly){$files=@('minerals.png')}
    if(Select-String -Quiet -LiteralPath (Join-Path $Output 'Render.log') -Pattern 'Ground review failed|Failed to compile Material|Default Material will be used'){throw "Check ground work and shader errors in $Output/Render.log"}
}
if($Environment){
    $files='yard','depot','forest','cab-a','cab','branches','rock','grass','cut','fallen','creek','approach','shore','dug','filled','river','source','cover','grove-a','grove' | ForEach-Object {"$_.png"}
    $files+=@('caustics-off.png','caustics.png','caustics-motion.png')
    if(-not (Select-String -Quiet -LiteralPath (Join-Path $Output 'Render.log') -Pattern 'Environment review complete: 1')){throw "Environment review incomplete in $Output/Render.log"}
    if(Select-String -Quiet -LiteralPath (Join-Path $Output 'Render.log') -Pattern 'Failed to compile Material|Default Material will be used|Environment check failed'){throw "Check environment review in $Output/Render.log"}
}
if($Fleet){
    $log=Join-Path $Output 'Render.log'
    if(!(Select-String -Quiet -LiteralPath $log -Pattern 'Fleet review complete') -or
       (Select-String -Quiet -LiteralPath $log -Pattern 'Fleet (rig failed|stroke|transfer failed)|Failed to compile Material|Default Material will be used')){
        throw "Fleet review failed or incomplete. Check $log"
    }
    $files=foreach($machine in 'D6','L120H','EC300E','A30G','FMX','Load-A30G','Load-FMX'){
        if($Film){ 0..59 | ForEach-Object { '{0}-{1:D3}.png' -f $machine,$_ } }
        elseif($machine.StartsWith('Load-')){ 'ready','tip','done' | ForEach-Object { "$machine-$_.png" } }
        else{ 'front','side','rear','work','cab' | ForEach-Object { "$machine-$_.png" } }
    }
}
if($Finish){
    $log=Join-Path $Output 'Render.log'
    if(!(Select-String -Quiet -LiteralPath $log -Pattern 'Finish review complete') -or
       (Select-String -Quiet -LiteralPath $log -Pattern 'Finish check failed|Failed to compile Material|Default Material will be used')){
        throw "Finish review failed or incomplete. Check $log"
    }
    $files=foreach($machine in 'D6','L120H','EC300E','A30G','FMX'){
        'work','dry','drive','contact','lift','raised','dirty','close','shade','shadework' | ForEach-Object { "$machine-$_.png" }
    }
    $files+='contact.csv'
}
if($Work){
    $log=Join-Path $Output 'Render.log'
    if(!(Select-String -Quiet -LiteralPath $log -Pattern 'Work review PASS') -or
       !(Select-String -Quiet -LiteralPath $log -Pattern 'Ford water contact depth .* spray [1-9]') -or
       (Select-String -Quiet -LiteralPath $log -Pattern 'Work review FAIL|Failed to compile Material|Default Material will be used')){
        throw "Work review failed or incomplete. Check $log"
    }
    $files=foreach($phase in 'Cut','Scoop','Load','Haul','Tip','Grade','Ford'){
        0..59 | ForEach-Object { '{0}-{1:D3}.png' -f $phase,$_ }
    }
    $files+='WorkedTerrain.json'
}
if($Lighting){
    $log=Join-Path $Output 'Render.log'
    if(!(Select-String -Quiet -LiteralPath $log -Pattern 'Mud lighting review complete') -or
       (Select-String -Quiet -LiteralPath $log -Pattern 'Failed to compile Material|Default Material will be used|Virtual Shadow Map Page Pool overflow')){
        throw "Lighting review failed. Check $log"
    }
    $rows=Import-Csv -LiteralPath (Join-Path $Output 'lighting.csv')
    if($rows.Count -ne 70 -or @($rows.exposure | Sort-Object -Unique).Count -ne 1){
        throw "Missing samples or changing exposure in $Output/lighting.csv"
    }
    $files=foreach($machine in 'D6','L120H','EC300E','A30G','FMX'){
        $pass=@($rows | Where-Object name -eq $machine)
        if($pass.Count -ne 14 -or $pass.cab -notcontains '1' -or $pass.cab -notcontains '0' -or
           $pass[0].x -eq $pass[-1].x -or !($pass | Where-Object { [double]$_.load_m3 -gt 0.01 }) -or
           ($machine -in 'A30G','FMX' -and [double]$pass[-1].load_m3 -gt 0.01)){
            throw "Check drive, camera and earthwork for $machine in $Output/lighting.csv"
        }
        11,19,21,29,40,43,53,59,64,72,78,85,90,102 | ForEach-Object { '{0}-{1:D3}.png' -f $machine,$_ }
        'day-off','day-on','dim-off','dim-on','cab-off','cab-on','drive-on' | ForEach-Object { "Lamp-$machine-$_.png" }
    }
    $files+=@('lighting.csv','renderer.txt')
}
foreach($file in $files) {
    if (-not (Test-Path -LiteralPath (Join-Path $Output $file))) {throw "Missing render output: $Output/$file"}
    if ((Get-Item -LiteralPath (Join-Path $Output $file)).LastWriteTimeUtc -lt $started.AddSeconds(-1)) {throw "Stale render output: $Output/$file"}
}
Write-Output "Material views rendered: $Output"
