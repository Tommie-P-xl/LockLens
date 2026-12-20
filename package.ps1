param(
    [ValidateSet('x64','arm64')][string]$Architecture = 'x64',
    [ValidatePattern('^([a-fA-F0-9]{40})?$')][string]$SigningThumbprint = '',
    [string]$TimestampUrl = 'http://timestamp.digicert.com'
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
& .\build.cmd test $Architecture
if ($LASTEXITCODE -ne 0) { throw 'Build or tests failed.' }
if ($SigningThumbprint) {
    $signTool = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if (!$signTool) {
        $kit = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
        $signTool = Get-ChildItem -LiteralPath $kit -Directory |
            Sort-Object Name -Descending |
            ForEach-Object { Get-Item -LiteralPath (Join-Path $_.FullName 'x64\signtool.exe') -ErrorAction SilentlyContinue } |
            Select-Object -First 1
    }
    if (!$signTool) { throw 'Install the Windows SDK SignTool.' }
    $signExe = if ($signTool.Path) { $signTool.Path } else { $signTool.FullName }
    & $signExe sign /fd SHA256 /sha1 $SigningThumbprint /tr $TimestampUrl /td SHA256 .\build\LockLens.exe
    if ($LASTEXITCODE -ne 0) { throw 'Authenticode signing failed.' }
    & $signExe verify /pa .\build\LockLens.exe
    if ($LASTEXITCODE -ne 0) { throw 'Authenticode verification failed.' }
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$version = (Get-Item -LiteralPath .\build\LockLens.exe).VersionInfo.ProductVersion
$out = Join-Path $PSScriptRoot 'dist'
[void][IO.Directory]::CreateDirectory($out)
function New-LockLensPackage([string]$Suffix, [string[]]$Entries) {
    $name = "LockLens-$version-$Suffix.zip"
    $path = Join-Path $out $name
    $temp = "$path.$([guid]::NewGuid()).tmp"
    $zip = [IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($item in $Entries) {
            $entry = $item -replace '^build/', ''
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $zip, (Join-Path $PSScriptRoot $item), "LockLens/$entry")
        }
    } finally { $zip.Dispose() }
    Move-Item -LiteralPath $temp -Destination $path -Force
    return $path
}
$common = @('LICENSE','README.md','README.en.md','docs/banner.svg','docs/light.png','docs/dark.png','docs/english.png','docs/queue.png','docs/usage.png','docs/review-en.png')
$binary = Join-Path $out $(if ($Architecture -eq 'arm64') {'LockLens-arm64.exe'}else{'LockLens.exe'})
Copy-Item -LiteralPath .\build\LockLens.exe -Destination $binary -Force
$portable = New-LockLensPackage "windows-$Architecture" ($common + @('build/LockLens.exe'))
$artifacts = @($binary,$portable)
if ($Architecture -eq 'x64') {
    $source = New-LockLensPackage 'source' ($common + @(
        '.gitignore','.github/workflows/windows.yml','build.cmd','package.ps1',
        'src/app.cpp','src/cli.cpp','src/app.h','src/app.rc','src/app.manifest','src/locklens.ico','src/appearance.h','src/files.h','src/github-white.ico','src/github-black.ico',
        'src/scan.cpp','src/scan.h','src/tray.cpp','src/deletion.cpp','src/deletion.h','src/queue.cpp','tests/smoke.cpp','tests/cli.ps1','benchmarks/Measure-LockLens.ps1',
        'distribution/New-WinGetManifest.ps1','docs/testing.md','CHANGELOG.md','CONTRIBUTING.md',
        '.github/ISSUE_TEMPLATE/bug.yml','.github/ISSUE_TEMPLATE/feature.yml'))
    $artifacts += $source
}
$lines = foreach ($file in $artifacts) {
    $hash = Get-FileHash -LiteralPath $file -Algorithm SHA256
    '{0}  {1}' -f $hash.Hash.ToLowerInvariant(), [IO.Path]::GetFileName($file)
}
$lines | Set-Content -LiteralPath (Join-Path $out $(if ($Architecture -eq 'arm64') {'SHA256SUMS-arm64.txt'}else{'SHA256SUMS.txt'})) -Encoding ascii
$lines
