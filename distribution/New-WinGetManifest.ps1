param(
    [Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version,
    [Parameter(Mandatory)][string]$AssetDirectory,
    [string]$OutputDirectory = "$PSScriptRoot\..\build\winget"
)
$ErrorActionPreference = 'Stop'
$root = 'https://github.com/Tommie-P-xl/LockLens/releases'
$identifier = 'TommieP.LockLens'
$assets = @(
    @{ Architecture='x64'; File='LockLens.exe' },
    @{ Architecture='arm64'; File='LockLens-arm64.exe' }
)
[void][IO.Directory]::CreateDirectory($OutputDirectory)
$installers = foreach ($asset in $assets) {
    $file = Join-Path $AssetDirectory $asset.File
    if (!(Test-Path -LiteralPath $file)) { continue }
    if ($IsWindows -and (Get-Item -LiteralPath $file).VersionInfo.ProductVersion -ne $Version) { throw "Wrong version for $file" }
    $hash = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    @"
- Architecture: $($asset.Architecture)
  InstallerUrl: $root/download/v$Version/$($asset.File)
  InstallerSha256: $hash
"@
}

if (!$installers) { throw 'No published executables found' }
$base = @"
PackageIdentifier: $identifier
PackageVersion: $Version
"@
@"
$base
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.6.0
"@ | Set-Content -LiteralPath (Join-Path $OutputDirectory "$identifier.yaml") -Encoding utf8
@"
$base
InstallerType: portable
Commands:
- locklens
Installers:
$($installers -join [Environment]::NewLine)
ManifestType: installer
ManifestVersion: 1.6.0
"@ | Set-Content -LiteralPath (Join-Path $OutputDirectory "$identifier.installer.yaml") -Encoding utf8
@"
$base
PackageLocale: en-US
Publisher: LockLens contributors
PublisherUrl: https://github.com/Tommie-P-xl/LockLens
PackageName: LockLens
PackageUrl: https://github.com/Tommie-P-xl/LockLens
License: MIT
LicenseUrl: https://github.com/Tommie-P-xl/LockLens/blob/v$Version/LICENSE
ShortDescription: Inspect file usage and review blocked permanent deletions in Windows Explorer.
ReleaseNotesUrl: $root/tag/v$Version
ManifestType: defaultLocale
ManifestVersion: 1.6.0
"@ | Set-Content -LiteralPath (Join-Path $OutputDirectory "$identifier.locale.en-US.yaml") -Encoding utf8
