# GUIDE-DocumentationStructure

Version: 0.1 (2026-12-03). Procedure document. Rules are in `AGENTS.md` §12.

## Ownership
| Kind | Owner |
|---|---|
| Rules, architecture, evidence of decisions | Repository `Docs/` and root harness files |
| Schedule, status, priority | Notion task database |
| Design history of the AI harness | claude.ai Project (local reference only) |

## Folders
| Folder | Contents | Perforce | Mirror |
|---|---|---|---|
| `Docs/` (root) | `DocsIndex.md` only | Yes | Yes |
| `Docs/Guides/` | Procedures (`GUIDE-<Name>.md`) | Yes | Yes |
| `Docs/Work/` | Daily work logs (`YYYY-MM-DD_WORK.md`) | Yes | Yes |
| `Docs/Tasks/` | Delegation task files (`TASK-<name>.md`), deleted when done | No | No |

Folders for system and API documents are added when the first core system is built (AGENTS.md §3-3).

## Naming and versions
- No version numbers in file names. Put `Version: x.y (YYYY-MM-DD)` in the header.
- Keep only the latest version of a document. History lives in Perforce.
- Delete documents that are no longer used, and remove them from `DocsIndex.md`.

## Public by default
Everything under `Docs/` except `Docs/Tasks/` is public. Do not write local paths, machine names, Perforce server details, or secrets.

## Evidence
Captures, dumps, and large logs do not go in the repository. Record the numbers in the work log.
