param(
    [Parameter(Mandatory)][string]$Output,
    [ValidateRange(960,3840)][int]$Width=1280,
    [ValidateSet('JournalValidation','CampaignTour')][string[]]$Tests=@('JournalValidation','CampaignTour'),
    [string]$EngineRoot='C:/Program Files/Epic Games/UE_5.7'
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$project=Join-Path $root 'MudConstructionSimulator.uproject'
$editor=Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe'
if(Test-Path -LiteralPath $Output){throw 'Use a fresh output directory for this review.'}
$out=(New-Item -ItemType Directory -Path $Output).FullName
foreach($test in $Tests){
    $dir=(New-Item -ItemType Directory -Path "$out/$test").FullName
    $argsUE=@(('"{0}"' -f $project),'/Game/Generated/Valley','-game',"-Mud$test",'-ForceRes',
        '-windowed',"-ResX=$Width",('-ResY='+[int]($Width*9/16)),'-nosound','-NoSplash','-NoLiveCoding',
        '-NoTraceServer','-unattended','-RenderOffscreen',('-MudProfileDir="{0}/World"' -f $dir),
        ('-UserDir="{0}/User"' -f $dir),('-abslog="{0}/Run.log"' -f $dir))
    $game=Start-Process -FilePath $editor -ArgumentList $argsUE -WindowStyle Hidden -PassThru
    if(!$game.WaitForExit(480000)){throw "Timeout in $test. Check PID $($game.Id)"}
    $passed=if($test -eq 'JournalValidation'){
        (Select-String -Quiet -LiteralPath "$dir/Run.log" -SimpleMatch 'Journal Slate validation: passed') -and
            (Test-Path -LiteralPath "$dir/User/Saved/JournalValidation.png")
    }else{
        (Select-String -Quiet -LiteralPath "$dir/Run.log" -SimpleMatch 'Campaign tour finished chapter 7') -and
            (Test-Path -LiteralPath "$dir/User/Saved/Campaign/Finish.png")
    }
    if(!$passed -or $game.ExitCode){throw "Failed $test. Check $dir/Run.log"}
    Write-Output "$test PASS | $dir/User/Saved"
}
