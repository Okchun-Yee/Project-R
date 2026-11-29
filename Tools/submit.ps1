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

p4 reconcile ... 2>$null | Out-Null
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
