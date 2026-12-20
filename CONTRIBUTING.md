# Contributing to LockLens

Use a synthetic file and a disposable directory when testing deletion. Include the LockLens version, Windows build, system language, filesystem and whether the issue occurred in the inspector or Explorer review. [Test matrix](docs/testing.md)

```powershell
.\build.cmd test
pwsh -File .\benchmarks\Measure-LockLens.ps1 -Mode Fast -Repeats 5
```

Keep path names, account names and process command lines out of issue reports. For scan reports, run `--list --json --diagnostics`. For tray issues, enable session diagnostics and copy the report from the tray menu.

Versioned release notes come from this repository's changelog. Releases publish x64 and ARM64 packages after the Windows jobs pass.
