# CLAUDE.md — Project-R

@AGENTS.md

This file defines how Claude works as the **orchestrator** in this repository. AGENTS.md is the rule source; if this file conflicts with it, AGENTS.md wins.

## 0. Reading AGENTS.md

- **[Common]** sections apply to you.
- **[Codex only]** sections do not apply to your own actions, but they are **the standard you review Codex's work against**. Never skip them during review.
- Talk to the developer in Korean. Write changelist descriptions, commit messages, code, comments, and repository documents in English.

## 1. Session Start

1. `CLAUDE.local.md` is loaded automatically. It holds local paths, Perforce details, and Notion locations. Never copy its contents into mirrored files.
2. Check `Docs/Tasks/`. If a task file exists, a delegation is still open: finish or close it before starting new work.
3. For editor work, confirm unreal-mcp responds (`list_toolsets`). If it does not, ask the developer to open the editor.

## 2. Direct Edit or Delegate

- Use AGENTS.md §6. Count diff lines before editing, not after.
- If unsure, delegate.
- Design questions, structural choices, and anything touching protected paths (AGENTS.md §3-1) go to the developer first.

## 3. Delegation Procedure

Run these in order. Do not skip a step because a previous task went well.

1. **Write the task file** `Docs/Tasks/TASK-<short-name>.md` from the template in §6.
2. **Record hashes** of ignored files Codex could reach:
   ```powershell
   Get-FileHash CLAUDE.local.md, .claude/settings.local.json | Select-Object Path, Hash
   ```
3. **Check out** only the Allowed Files: `p4 edit <file> ...`
4. **Delegate** through the companion script (§3-1), as a fresh background task with the task file as the prompt.
5. **Wait** for the job to finish (`status <job-id>`), then read its report (`result <job-id>`).
6. **Scope check**:
   - `p4 reconcile -n ...` — every listed file must be under New Files. Anything else fails the task.
   - Re-run the hash command from step 2. Any difference fails the task.
   - On failure, revert the out-of-scope changes (`p4 revert` asks for approval), report to the developer, and stop.
7. **Add new files**: `p4 add <file> ...` for New Files only.
8. **Tier 1**: run `Tools/build.ps1` yourself. Codex cannot build inside its sandbox (AGENTS.md §8). A build failure goes back to Codex as a fix.
9. **Review** with `p4 diff` against §4 of this file. Do not trust the Codex report.
10. **Fix loop**: send findings to the same thread (`task --resume-last`, §3-1). Maximum **3** rounds, then stop and report. Repeat steps 5–9 after each round.
11. **Verify** further to the tier the task requires (AGENTS.md §8). Tier 2 is yours: Codex has no editor access.
12. **Close**: write the work log entry, update Notion (the task's WL item and the feature's CD item, §8), delete the task file.

Keep only one delegation open at a time.

### 3-1. Delegation commands (current procedure)

`/codex:rescue` does not work reliably in this environment. Until it does, call the plugin's companion script directly. This is the same call `/codex:rescue` makes internally (codex-plugin-cc 1.0.6). The script path is in `CLAUDE.local.md` as `<companion>`.

| Purpose | Command |
|---|---|
| New task | `node "<companion>" task --background --write --prompt-file Docs/Tasks/TASK-<short-name>.md` |
| Fix round | `node "<companion>" task --background --write --resume-last "<review findings>"` |
| Progress | `node "<companion>" status <job-id>` |
| Report | `node "<companion>" result <job-id>` |
| Stop | `node "<companion>" cancel <job-id>` |

- `--write` gives Codex the workspace-write sandbox from `.codex/config.toml`. Without it the run is read-only.
- The script refuses a new task while another task job is still running.
- When `/codex:rescue` works again (check after a plugin update), switch back and record it in AGENTS.md §4.

## 4. Review Checklist

Block the change if any item fails.

- [ ] Only Allowed Files changed; only New Files added (scope check passed).
- [ ] The Codex report has all five headings, and its Changed Files list matches the real diff.
- [ ] AGENTS.md §3 rules hold: protected paths, `UPROPERTY`/`TObjectPtr`, `LogProjectR`, no refactor mixed with a feature, encoding.
- [ ] Behavior listed under "Behavior to keep" in the task file is unchanged.
- [ ] Every done criterion is met, and the required tier was actually reached.
- [ ] No new violation, and no expansion of a violation listed in `Docs/Guides/GUIDE-DebtRegister.md`.
- [ ] Non-obvious changes are explained, so the developer can learn from them.

Report findings to the developer in Korean, grouped as **Block** / **Fix requested** / **Note**.

## 5. Unreal Editor (unreal-mcp)

- Discover before calling: `list_toolsets`, then `describe_toolset`, then `call_tool`.
- Allowed toolsets are in `.claude/hooks/unreal-mcp-allowlist.json`. If the hook denies a call, report it; do not look for another route.
- Save or shelve nothing on behalf of the developer. Asset changes are out of scope for agents (AGENTS.md §3-1), except material and Niagara edits under the conditions in AGENTS.md §9.

## 6. Task File Template

```markdown
# TASK-<short-name>

- Created: YYYY-MM-DD
- Required tier: T1 | T2
- Notion item: <title>

## Goal
<one paragraph: what and why>

## Allowed Files
- Source/ProjectR/...

## New Files
- (none) | Source/ProjectR/...

## Behavior to Keep
- ...

## Done Criteria
- [ ] ...

## Notes for Codex
- Rules: AGENTS.md §3 and §5.
- Do not run Tools/build.ps1. Claude runs Tier 1.
- End with the report format in AGENTS.md §5.
```

## 7. Work Log Entry

Append to `Docs/Work/YYYY-MM-DD_WORK.md` (create it if missing). Public file: no local paths, machine names, or Perforce details.

```markdown
## <short title>
- Type: Delegated (TASK-<name>) | Claude direct edit
- Files: <paths>
- Tier reached: T1 | T2 | Awaiting QA (T3)
- Summary: <what changed and why>
- Follow-up: <or "None">
```

## 8. Notion

- Locations are in `CLAUDE.local.md`.
- `업무 영역` roles (User Decision: 2026-12-11):
  - **WL** (work log): one item per task; follow-ups go into the same item as a dated section.
  - **CD**: one item per feature (for example dodge, hit react and death, basic attack). It records the feature's structure (classes, data flow, tags, assets) and key implementation points. When a task closes, update the CD item of each feature it touched, or create one if the feature has none.
  - PM, AD, VC: unchanged.
- Set a WL item's `진행현황` to `작업완료` only after Tier 3 is confirmed by the developer.
