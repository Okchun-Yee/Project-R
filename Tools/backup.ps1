$P4Root = 'E:\P4Server'
$P4D    = 'C:\Program Files\Perforce\Server\p4d.exe'
$Dest   = 'C:\P4Backup'
$Log    = Join-Path $Dest 'backup.log'

New-Item -ItemType Directory -Force -Path $Dest | Out-Null
function Log($m) { Add-Content $Log "[$(Get-Date -Format s)] $m" }
Log 'start'

Push-Location $P4Root
& $P4D -r $P4Root -jc -Z | Out-Null
$rc = $LASTEXITCODE
Pop-Location
if ($rc -ne 0) { Log "checkpoint FAILED ($rc)"; exit 1 }

Get-ChildItem $P4Root -Filter 'checkpoint.*.gz' | Sort-Object LastWriteTime -Descending | Select-Object -Skip 7 | Remove-Item

robocopy $P4Root (Join-Path $Dest 'P4Server') /E /XF db.* /XD server.locks /R:1 /W:5 /NP /NJH /NJS | Out-Null
if ($LASTEXITCODE -ge 8) { Log "robocopy FAILED ($LASTEXITCODE)"; exit 1 }

$latest = Get-ChildItem $P4Root -Filter 'checkpoint.*.gz' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
Log "done ($($latest.Name))"
