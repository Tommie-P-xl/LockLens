param(
    [string]$Executable = "$PSScriptRoot\..\build\LockLens.exe",
    [int[]]$Counts = @(1,100,500,1000,10000),
    [ValidateRange(1,50)][int]$Repeats = 5,
    [ValidateSet('Fast','Full','Both')][string]$Mode = 'Both',
    [ValidateRange(5,3600)][int]$TimeoutSeconds = 120
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $Executable).Path
$rows = [Collections.Generic.List[object]]::new()
foreach ($count in $Counts) {
    if ($count -lt 1 -or $count -gt 100000) { throw 'File count must be between 1 and 100000.' }
    $folder = Join-Path ([IO.Path]::GetTempPath()) ('LockLens-bench-' + [guid]::NewGuid())
    [void][IO.Directory]::CreateDirectory($folder)
    $holders = [Collections.Generic.List[IDisposable]]::new()
    try {
        $locks = switch ($count) {
            1 {1} 100 {5} 500 {5} 1000 {20} 10000 {50} 100000 {100}
            default {[Math]::Min($count, 5)}
        }
        $stride = [Math]::Max(1, [Math]::Floor($count / $locks))
        for ($i=0; $i -lt $count; $i++) {
            $file = Join-Path $folder ("demo-{0:D6}.txt" -f $i)
            [IO.File]::WriteAllText($file, 'LockLens synthetic benchmark fixture')
            if ($holders.Count -lt $locks -and $i % $stride -eq 0) {
                $holders.Add([IO.File]::Open($file, 'Open', 'Read', 'Read'))
            }
        }
        $target = if ($count -eq 1) { Join-Path $folder 'demo-000000.txt' } else { $folder }
        $modes = if ($Mode -eq 'Both') { @('Fast','Full') } else { @($Mode) }
        for ($iteration=1; $iteration -le $Repeats; $iteration++) {
            foreach ($kind in $modes) {
                $info = [Diagnostics.ProcessStartInfo]::new($exe)
                $info.UseShellExecute = $false
                $info.RedirectStandardOutput = $true
                foreach ($argument in @('--list','--json','--diagnostics')) { $info.ArgumentList.Add($argument) }
                if ($kind -eq 'Fast') { $info.ArgumentList.Add('--conflicts-only') }
                $info.ArgumentList.Add($target)
                $clock = [Diagnostics.Stopwatch]::StartNew()
                $proc = [Diagnostics.Process]::Start($info)
                $reading = $proc.StandardOutput.ReadToEndAsync()
                $peakBytes = 0L
                $privateBytes = 0L
                try {
                    while (!$proc.WaitForExit(20) -and $clock.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
                        $proc.Refresh()
                        $peakBytes = [Math]::Max($peakBytes, $proc.WorkingSet64)
                        $privateBytes = [Math]::Max($privateBytes, $proc.PrivateMemorySize64)
                    }
                    $timedOut = !$proc.HasExited
                    if ($timedOut) { $proc.Kill(); $proc.WaitForExit() }
                    $clock.Stop()
                    $report = if (!$timedOut) { ($reading.GetAwaiter().GetResult() | ConvertFrom-Json).targets[0] }
                    $cpuMs = try {$proc.TotalProcessorTime.TotalMilliseconds} catch {$null}
                    $rows.Add([pscustomobject]@{
                        Architecture = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
                        WindowsBuild = [Environment]::OSVersion.Version.ToString()
                        Version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
                        Mode = $kind
                        Files = $count
                        ExpectedConflicts = $locks
                        Trial = $iteration
                        Status = if ($timedOut) {'timeout'} elseif ($report.conflicts -eq $locks) {'ok'} else {'check'}
                        WallMs = [Math]::Round($clock.Elapsed.TotalMilliseconds)
                        CoreMs = $report.elapsed_ms
                        FirstResultMs = $report.first_result_ms
                        CpuMs = $cpuMs
                        Conflicts = $report.conflicts
                        Checked = $report.checked
                        NativeQueries = $report.native_queries
                        RestartManagerQueries = $report.restart_manager_queries
                        SampledWorkingSetMiB = [Math]::Round($peakBytes / 1MB,2)
                        SampledPrivateMiB = [Math]::Round($privateBytes / 1MB,2)
                    })
                } finally {
                    if (!$proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
                    $proc.Dispose()
                }
            }
        }
    } finally {
        foreach ($holder in $holders) { $holder.Dispose() }
        foreach ($file in [IO.Directory]::EnumerateFiles($folder,'demo-*.txt')) { [IO.File]::Delete($file) }
        [IO.Directory]::Delete($folder)
    }
}
$rows
