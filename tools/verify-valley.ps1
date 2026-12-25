param(
    [Parameter(Mandatory)][string]$Output,
    [ValidateSet('SmokeTest','TerrainAudit','LoaderValidation','SoilValidation','WorldValidation','CrossingValidation','DynamicsValidation','CampaignValidation')]
    [string[]]$Tests=@('SmokeTest','TerrainAudit','LoaderValidation','SoilValidation','WorldValidation','CrossingValidation','DynamicsValidation','CampaignValidation'),
    [string]$EngineRoot='C:/Program Files/Epic Games/UE_5.7'
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$project=Join-Path $root 'MudConstructionSimulator.uproject'
$editor=Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
if(Test-Path -LiteralPath $Output){throw 'Use a fresh output directory for this test run.'}
$dir=(New-Item -ItemType Directory -Path $Output).FullName
$failed=@()
foreach($test in $Tests){
    $user=(New-Item -ItemType Directory -Path "$dir/$test").FullName
    $argsUE=@(('"{0}"' -f $project),'/Game/Generated/Valley','-game','-NullRHI','-nosound',
        '-unattended','-NoTraceServer','-NoLiveCoding',"-Mud$test",('-UserDir="{0}"' -f $user),
        ('-MudProfileDir="{0}/Saved/CrossingTest"' -f $user),('-abslog="{0}/Run.log"' -f $user),
        ('-MudSmokeReport="{0}/result.txt"' -f $user))
    if($test -eq 'SoilValidation'){$argsUE+='-MudSoilLab'}
    $process=Start-Process -FilePath $editor -ArgumentList $argsUE -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(180000)){throw "Timeout in $test. Check PID $($process.Id)"}
    # Editor processes can exit with status zero even on failed assertions.
    $ok=if($test -eq 'CrossingValidation'){
        (Select-String -Quiet -LiteralPath "$user/Run.log" -SimpleMatch 'Loaded crossing validation: passed') -and
            (Test-Path -LiteralPath "$user/Saved/CrossingTest/Valley.json")
    }else{
        (Test-Path -LiteralPath "$user/result.txt") -and (Get-Content "$user/result.txt" -Raw).Trim() -eq 'passed'
    }
    if(!$ok -or $process.ExitCode -ne 0){$failed+=$test;Write-Warning "Failed $test. See $user/Run.log";continue}
    Write-Output "$test PASS"
}
if($failed.Count){throw "Failed tests: $($failed -join ', ')"}
