param(
    [Parameter(Mandatory)][string]$Message,
    [switch]$NoPush
)
if ($Message -match '[^\x00-\x7F]') { Write-Host 'ERROR: use an English (ASCII) message.'; exit 1 }
$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
Set-Location (Split-Path $PSScriptRoot -Parent)

$MainStream = '//ProjectR/main'
$stream = p4 -ztag -F '%Stream%' client -o

# Guard 1: no open delegation (AGENTS.md section 7)
$TasksDir = Join-Path (Get-Location) 'Docs\Tasks'
if ((Test-Path $TasksDir) -and (Get-ChildItem $TasksDir -File -Recurse)) {
    Write-Host 'ERROR: Docs/Tasks is not empty. Close the open delegation first.'; exit 1
}

p4 reconcile ... 2>$null | Out-Null

# Guard 2: encoding (AGENTS.md section 3-2). UTF-8 BOM allowed only for *.csv and *.ps1.
$TextExt = '.cpp','.h','.inl','.cs','.ini','.md','.json','.toml','.txt','.uproject','.uplugin','.ps1','.csv','.gitignore','.gitattributes','.p4ignore','.editorconfig'
$BomOk   = '.csv','.ps1'
$bad = @()
foreach ($p in (p4 -ztag -F '%clientFile%' fstat -Ro -T clientFile ... 2>$null)) {
    if (-not $p -or -not (Test-Path -LiteralPath $p -PathType Leaf)) { continue }
    $ext = [IO.Path]::GetExtension($p).ToLower()
    if (-not $ext) { $ext = [IO.Path]::GetFileName($p).ToLower() }
    if ($TextExt -notcontains $ext) { continue }
    $b = [IO.File]::ReadAllBytes($p)
    if ($b.Length -ge 2 -and (($b[0] -eq 0xFF -and $b[1] -eq 0xFE) -or ($b[0] -eq 0xFE -and $b[1] -eq 0xFF))) { $bad += "$p : UTF-16"; continue }
    if ($b -contains 0) { $bad += "$p : NUL byte"; continue }
    if ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF -and ($BomOk -notcontains $ext)) { $bad += "$p : UTF-8 BOM" }
}
if ($bad) { Write-Host 'ERROR: encoding guard failed:'; $bad | ForEach-Object { Write-Host "  $_" }; exit 1 }
$opened = p4 opened -c default 2>$null
if (-not $opened) { Write-Host 'P4: nothing to submit.'; exit 0 }
$opened
if ((Read-Host "Submit to $stream ? (y/N)") -ne 'y') { exit 1 }

p4 submit -d $Message
if ($LASTEXITCODE -ne 0) { Write-Host 'P4 submit FAILED'; exit 1 }
$cl = p4 -ztag -F '%change%' changes -m1 -s submitted ...
Write-Host "P4: CL $cl submitted"

if ($stream -ne $MainStream) { Write-Host "Git: skipped (stream is $stream, not main)"; exit 0 }
git add -A
git diff --cached --quiet
if ($LASTEXITCODE -eq 0) { Write-Host 'Git: no public changes. skipped.'; exit 0 }
git commit -m "$Message [CL $cl]"
if (-not $NoPush) { git push }
