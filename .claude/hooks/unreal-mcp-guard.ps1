# PreToolUse guard for mcp__unreal-mcp__call_tool (AGENTS.md section 9).
# Allowlist model: anything not explicitly allowed is denied, including input this script cannot parse.
# Exit 0 = allow, exit 2 = deny (reason on stderr is shown to Claude).

$ErrorActionPreference = 'Stop'
[Console]::InputEncoding  = [System.Text.Encoding]::UTF8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

function Deny([string]$Reason) {
    [Console]::Error.WriteLine("unreal-mcp-guard: DENIED - $Reason")
    exit 2
}

try {
    $raw   = [Console]::In.ReadToEnd()
    $hookInput = $raw | ConvertFrom-Json
} catch {
    Deny 'hook input is not valid JSON.'
}

$allowPath = Join-Path $PSScriptRoot 'unreal-mcp-allowlist.json'
try {
    $policy = Get-Content -Raw -Encoding UTF8 $allowPath | ConvertFrom-Json
} catch {
    Deny "cannot read $allowPath."
}

$in = $hookInput.tool_input
if ($null -eq $in) { Deny 'tool_input is missing.' }

# Field names of call_tool are not fixed by this script; try the known spellings.
function First-Field($obj, [string[]]$names) {
    foreach ($n in $names) {
        $p = $obj.PSObject.Properties[$n]
        if ($p -and $p.Value -is [string] -and $p.Value.Trim()) { return $p.Value.Trim() }
    }
    return $null
}

$toolset = First-Field $in @('toolset', 'toolset_name', 'toolsetName')
$tool    = First-Field $in @('tool', 'tool_name', 'toolName', 'name')

if (-not $toolset -and $tool -and $tool.Contains('.')) {
    $idx     = $tool.LastIndexOf('.')
    $toolset = $tool.Substring(0, $idx)
    $tool    = $tool.Substring($idx + 1)
}

if (-not $toolset -or -not $tool) {
    $keys = ($in.PSObject.Properties | ForEach-Object { $_.Name }) -join ', '
    Deny "cannot identify toolset/tool from call_tool input (keys: $keys). Update the field names in this hook."
}

$full = "$toolset.$tool"

# All entries in the allowlist file are case-insensitive wildcard patterns (-ilike).
foreach ($d in @($policy.deniedTools)) {
    if ($full -ilike $d) { Deny "$full is always denied (AGENTS.md section 9)." }
}

foreach ($t in @($policy.allowedToolsets)) {
    if ($toolset -ilike $t) { exit 0 }
}

foreach ($ro in @($policy.readOnlyToolsets.PSObject.Properties)) {
    if ($toolset -ilike $ro.Name) {
        foreach ($pattern in @($ro.Value)) {
            if ($tool -ilike $pattern) { exit 0 }
        }
        Deny "$full is not a read-only operation of $toolset."
    }
}

Deny "toolset '$toolset' is not in .claude/hooks/unreal-mcp-allowlist.json."
