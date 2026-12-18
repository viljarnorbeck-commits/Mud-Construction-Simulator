param(
    [Parameter(Mandatory)][string]$Output,
    [ValidateRange(1,16)][int]$Passes=1
)
$ErrorActionPreference='Stop'
$out=(Resolve-Path -LiteralPath $Output).Path
$rows=Import-Csv -LiteralPath "$out/frames.csv"

function Measure-ValleyScene($data,$scene,$pass) {
    if(!$data.Count){throw "No samples for $scene in pass $pass"}
    $ms=@($data | ForEach-Object {[double]$_.ms} | Sort-Object)
    if($ms[0] -le 0){throw "Invalid frame time in $scene"}
    $row=[ordered]@{scene=$scene;pass=$pass;frames=$ms.Count;fps=[Math]::Round(1000/($ms|Measure-Object -Average).Average,2);
        p99_ms=$ms[[Math]::Ceiling($ms.Count*.99)-1];max_ms=$ms[-1]}
    foreach($key in 'game_ms','render_ms','rhi_ms','gpu_ms','tiles_ms','soil_ms','cells','draws','triangles','ram_mb'){
        $row[$key]=[Math]::Round(($data | ForEach-Object {[double]$_.$key} | Measure-Object -Average).Average,3)
    }
    $row.peak_ram_mb=($data | ForEach-Object {[double]$_.ram_mb} | Measure-Object -Maximum).Maximum
    $row.peak_cargo_m3=($data | ForEach-Object {[double]$_.cargo_m3} | Measure-Object -Maximum).Maximum
    [pscustomobject]$row
}

# Keep raw frames unchanged. Export reproducible numbers even under sv-SE.
function Export-ValleyStats($values,$file) {
    $values | ForEach-Object {
        $fields=[ordered]@{}
        foreach($p in $_.PSObject.Properties){
            $fields[$p.Name]=[Convert]::ToString($p.Value,[Globalization.CultureInfo]::InvariantCulture)
        }
        [pscustomobject]$fields
    } | Export-Csv -LiteralPath "$out/$file" -NoTypeInformation -WarningAction SilentlyContinue
}

$byPass=@()
$summary=foreach($scene in 'drive','forest','water','earthwork'){
    $data=@($rows | Where-Object scene -eq $scene)
    foreach($pass in 1..$Passes){
        $part=@($data | Where-Object pass -eq $pass)
        $byPass+=Measure-ValleyScene $part $scene $pass
    }
    if($data | Where-Object {[int]$_.pass -lt 1 -or [int]$_.pass -gt $Passes}){throw 'Wrong number of passes'}
    Measure-ValleyScene $data $scene 'all'
}
Export-ValleyStats $byPass 'passes.csv'
Export-ValleyStats $summary 'summary.csv'
$summary|Format-Table scene,frames,fps,p99_ms,max_ms,game_ms,render_ms,gpu_ms,tiles_ms,draws
