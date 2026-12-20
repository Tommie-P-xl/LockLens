# Testing LockLens

## Automated checks

`.\build.cmd test` compiles the portable application and runs the native smoke and CLI checks. The tests create their own temporary files. They cover file and folder identity, localized known folders, same-name files, shared processes, sharing conflicts, compatible opens, CLI exit codes and redacted diagnostics. GitHub Actions runs the checks on x64 and ARM64.

## Interactive review matrix

Run with a disposable NTFS folder containing synthetic files. Create test locks with disposable applications or a PowerShell process holding a file stream.

| Scenario | Expected result |
| --- | --- |
| Explorer permanently deletes an unlocked file, recycles a file, or moves a file | Permanent-delete review stays closed. |
| Explorer starts two blocked deletions from different windows | One review window, with the original tasks kept separate. Cancelling one leaves the other in its original state. |
| Select a folder with two same-name files under different subfolders | Two rows with distinct paths. Only the checked and confirmed file can be removed. |
| Select three files, then filter one out | The hidden row stays checked and is excluded from all actions until it is visible. |
| Request normal close | Explorer's original task stops. Files remain while the app handles save prompts. Press F5 to check again. |
| Replace a selected file or modify the original Explorer task before confirming | An explicit failure appears in the per-file results. |
| Unknown source, unreadable path or a protected process | Inspect available evidence. Unverified deletion and termination stay disabled. |
| Long-running delete, tab change, redirected known folder | Only the originating operation can be cancelled automatically. If the path cannot be verified, inspect or rescan it manually. |
| Dark/light, narrower/wider layouts and several display scale factors | Filters, scrollbars and right-edge row selection remain usable. |

Repeat on Windows 10 and 11 where available, with Simplified Chinese, Traditional Chinese and English display languages. Test SMB shares, reparse points, cloud placeholders, extended paths and denied access separately. Record the actual OS build and which cases were exercised. Explorer dialogs and available metadata depend on the Windows build and filesystem.

## Performance

```powershell
pwsh -File .\benchmarks\Measure-LockLens.ps1 -Mode Fast -Repeats 5
pwsh -File .\benchmarks\Measure-LockLens.ps1 -Counts 500 -Mode Both -Repeats 5
```

Use PowerShell 7. Pass `-Executable` to compare packaged versions. The script records wall time, reported scan time, time to the first core result, CPU time, lock count, query counts, sampled working set and private bytes. The automated workload measures the CLI end to end. Measure the first visible GUI result separately if testing responsiveness. Use identical fixtures, Windows build and permissions for comparisons. Record skipped paths and timeouts alongside elapsed time. The full and conflict-only modes cover different sets of open files.

## Packaging

The release publishes portable executables and ZIP files. Use the matching SHA-256 list for each architecture. GitHub Actions also issues a build attestation. A Windows code-signing certificate can be used with `./package.ps1 -SigningThumbprint THUMBPRINT` on a machine configured with SignTool and access to the signing key. Public builds remain unsigned unless a signing identity is provisioned.

The included WinGet manifest generator uses the release binaries and their checksums. Community repository submission is a separate distribution step. The portable version uses the classic Explorer context menu, available under **Show more options** on Windows 11. A top-level Windows 11 entry would require a separately tested, signed shell integration package.
