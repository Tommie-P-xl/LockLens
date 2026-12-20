$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
& .\build.cmd test
if ($LASTEXITCODE -ne 0) { throw 'Build or tests failed.' }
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
$binary = Join-Path $out 'LockLens.exe'
Copy-Item -LiteralPath .\build\LockLens.exe -Destination $binary -Force
$portable = New-LockLensPackage 'windows-x64' ($common + @('build/LockLens.exe'))
$source = New-LockLensPackage 'source' ($common + @(
    '.gitignore','.github/workflows/windows.yml','build.cmd','package.ps1',
    'src/app.cpp','src/app.h','src/app.rc','src/app.manifest','src/locklens.ico','src/appearance.h','src/files.h','src/github-white.ico','src/github-black.ico',
    'src/scan.cpp','src/scan.h','src/tray.cpp','src/deletion.cpp','src/deletion.h','src/queue.cpp','tests/smoke.cpp'))
$lines = foreach ($file in @($binary,$portable,$source)) {
    $hash = Get-FileHash -LiteralPath $file -Algorithm SHA256
    '{0}  {1}' -f $hash.Hash.ToLowerInvariant(), [IO.Path]::GetFileName($file)
}
$lines | Set-Content -LiteralPath (Join-Path $out 'SHA256SUMS.txt') -Encoding ascii
$lines
