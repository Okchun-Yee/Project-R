# GUIDE-SubmitFlow

Version: 0.1 (2026-12-03). Procedure document. Only the developer runs these steps.

## Before submit
1. `Docs/Tasks/` is empty (no open delegation).
2. Required tier is reached and recorded in today's work log. Work that needs T3 is confirmed.
3. `p4 opened` shows only the files you mean to submit.

## Submit
```powershell
.\Tools\submit.ps1 -Message "<English description>"   # add -NoPush to skip the GitHub push
```
What the script does, in order:
1. Rejects non-ASCII messages (English only).
2. Refuses to run while `Docs/Tasks/` is not empty. *(to be added)*
3. Rejects UTF-16, NUL bytes, and UTF-8 BOM in text files, except `*.csv` and `*.ps1`. *(to be added)*
4. `p4 reconcile`, shows opened files, asks for confirmation.
5. `p4 submit`. Gets the changelist number.
6. On `//ProjectR/main` only: `git add -A`, `git commit -m "<message> [CL <n>]"`, `git push`.

## What reaches the mirror
Controlled by the whitelist in `.gitignore`. Local-only files (`CLAUDE.local.md`, `.claude/settings.local.json`, `Docs/Tasks/`) must stay excluded.

## Backup
`Tools/backup.ps1` creates a Perforce checkpoint and copies the server root. Run it manually or from a scheduled task.
