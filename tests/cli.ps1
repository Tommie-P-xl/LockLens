$ErrorActionPreference = 'Stop'
$exe = Join-Path (Resolve-Path -LiteralPath "$PSScriptRoot\..\build").Path 'LockLens.exe'
$temp = Join-Path ([IO.Path]::GetTempPath()) ('LockLens-cli-' + [guid]::NewGuid())
$fixture = Join-Path $temp 'demo file.txt'
[void][IO.Directory]::CreateDirectory($temp)
[IO.File]::WriteAllText($fixture, 'fixture')
function Invoke-Inspector([string[]]$Arguments, [int]$Code) {
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.StandardOutputEncoding = [Text.Encoding]::UTF8
    foreach ($argument in $Arguments) { $start.ArgumentList.Add($argument) }
    $child = [Diagnostics.Process]::Start($start)
    try {
        $read = $child.StandardOutput.ReadToEndAsync()
        if (!$child.WaitForExit(20000)) { $child.Kill(); throw 'CLI timed out' }
        if ($child.ExitCode -ne $Code) { throw "Unexpected CLI exit code $($child.ExitCode), expected $Code" }
        return $read.GetAwaiter().GetResult() | ConvertFrom-Json
    } finally { $child.Dispose() }
}
try {
    $out = Invoke-Inspector @('--list', '--json', $fixture) 0
    if ($out.schema -ne 1 -or $out.targets[0].checked -ne 1 -or $out.targets[0].error) { throw 'Unexpected clean result' }
    $handle = [IO.File]::Open($fixture, 'Open', 'Read', 'Read')
    try {
        $out = Invoke-Inspector @('--list', '--json', '--conflicts-only', $fixture, $fixture) 1
        if ($out.targets.Count -ne 2 -or !$out.targets[0].files[0].conflict -or $PID -notin @($out.targets[0].files[0].owners.pid)) {
            throw 'Missing exact file or owner'
        }
        $diag = Invoke-Inspector @('--list', '--json', '--diagnostics', $temp) 1
        if ($diag.targets[0].native_queries -lt 2 -or 'target' -in $diag.targets[0].PSObject.Properties.Name -or
            'files' -in $diag.targets[0].PSObject.Properties.Name) { throw 'Diagnostics are incomplete or contain paths' }
    } finally { $handle.Dispose() }
    $shared = [IO.File]::Open($fixture, 'Open', 'Read', [IO.FileShare]'Read,Write,Delete')
    try {
        $out = Invoke-Inspector @('--list', '--json', $fixture) 0
        if ($out.targets[0].files[0].conflict -or $PID -notin @($out.targets[0].files[0].owners.pid)) { throw 'Compatible open was lost' }
    } finally { $shared.Dispose() }
    $out = Invoke-Inspector @('--list', '--json', (Join-Path $temp 'missing')) 2
    if (!$out.targets[0].error) { throw 'Missing error for missing target' }
    Write-Output 'PASS: CLI multi-path, sharing conflicts, compatible opens, exit status, redacted diagnostics.'
} finally {
    [IO.File]::Delete($fixture)
    [IO.Directory]::Delete($temp)
}
