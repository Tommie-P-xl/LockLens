<p align="center">
  <img src="docs/banner.svg" width="100%" alt="LockLens · Windows File Usage Inspector">
</p>

<p align="center">
  <a href="https://github.com/Tommie-P-xl/LockLens/actions/workflows/windows.yml"><img alt="Build" src="https://github.com/Tommie-P-xl/LockLens/actions/workflows/windows.yml/badge.svg?branch=main"></a>
  <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/Tommie-P-xl/LockLens?color=00736e&label=release"></a>
  <img alt="Windows 10 and 11 x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20%C2%B7%20x64-166697">
  <a href="LICENSE"><img alt="MIT" src="https://img.shields.io/badge/license-MIT-476174"></a>
</p>

<h3 align="center">Find the app keeping a Windows file or folder in use.</h3>
<p align="center">Single executable · Silent tray · System light and dark themes · English and Chinese</p>
<p align="center">
  <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest/download/LockLens.exe"><strong>Download the latest LockLens.exe</strong></a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest">Portable ZIP and checksums</a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/tag/v1.4.0">v1.4.0 release notes</a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest/download/LockLens-arm64.exe">Windows ARM64</a>
  &nbsp; · &nbsp; <a href="README.md">简体中文</a>
</p>

**One-time scan** — Drop one file or folder onto `LockLens.exe`. Close the inspector when you finish.<br>
**Keep it handy** — Double-click the EXE for silent tray mode. Select one item in Explorer and press <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>F10</kbd>.

<p align="center"><img src="docs/english.png" width="931" alt="A demo process, its PID, a file conflict and the two close actions"></p>

## Several locked files in one folder

Once Explorer reports the first lock and LockLens can verify the selected folder, it probes the remaining tree for sharing conflicts and streams results. Use Deep scan to look for compatible opens and accessible mapped modules. There is no need to skip files one by one. Each row shows one file, its folder, process names, PIDs and status. Files sharing a process appear together, sorted by file name within each group. Files with the same name in different folders are listed separately. A shared process is ended only once.

### Conflict or In use?

<p align="center"><img src="docs/review-en.png" width="931" alt="Six open files, five conflicts and two checked rows. Timeline.pdf is in use."></p>

All six files are open. Windows reported five conflicts. **Selected 2 / 6** counts the two files you checked.

| Status | What LockLens found | What to try |
| --- | --- | --- |
| **Conflict** | Windows reported a sharing violation when LockLens requested delete access. | Save your work, close the document, then press F5 to check again. |
| **In use** | An app has the file open. The check did not report a sharing violation. | Try deleting the file in Explorer before ending a process. |

The same process has both `Research notes.pdf` and `Timeline.pdf` open, but only the first has a conflict. A conflict applies to a path. When multiple processes share that path, the check cannot identify which one blocks deletion. A folder can also count as a conflict.

The check does not delete anything. Permissions and other restrictions can still prevent deletion. Resize the window as needed. Highlighting and clicks extend to the right edge of the table and adjust when the scrollbar appears.

To check before deleting, select one or more items in Explorer or on the desktop and choose **Review selection before deleting…** from the tray menu. This separate window starts with no items checked. Stop other deletion tasks first. The list shows open paths within a folder. Other contents are kept.

## When permanent deletion is blocked

Run the tray app and use Explorer as usual. Supported English and Chinese permanent deletion conflicts open a shared queue. Successful deletions and Recycle Bin operations leave the queue closed.

LockLens checks the Explorer operation, so Shift + Delete, a permanent delete menu command or a direct deletion that bypasses the Recycle Bin can all work if the same supported dialog appears. Visible background operations remain monitored even during long deletes. Drives without a Recycle Bin, oversized items, virtual folders and remote paths depend on the actual dialog and the availability of a verifiable selection. Emptying the Recycle Bin is unsupported.

Search by file name, process or PID. You can show conflicts only or jump to the next conflict. Actions apply to visible checked rows. Hidden checks are preserved when you clear the filter.

1. Use the header checkbox to select or clear all rows. A dash indicates a partial selection. Space toggles the current row. Only a single initial file is preselected in an automatic queue. Later arrivals and newly discovered descendants start unchecked.
2. Click a file for its full path. Click the process column to choose which processes to end. A single eligible process is preselected only when a conflict is detected. Save your work. A process can be shared with unchecked files.
3. Review the exact paths and processes before confirming.

| Action | Result |
| --- | --- |
| Cancel delete | Keep the checked files and processes. |
| Close app | Request a normal close. Respond to save prompts, then press F5 to check again. |
| Force quit | End the selected processes and keep the files. |
| End and delete permanently | End checked processes, verify the targets again and permanently delete checked items. If no process remains, confirm deletion alone. |

> [!IMPORTANT]
> A partial action stops the original Explorer batch before handling checked targets. Unchecked items remain in the queue. Only explicitly checked files and empty folders can be deleted. Cancellation cannot restore previously deleted items. Closing the queue leaves any still-active Explorer dialogs for manual handling.

The queue depends on recognizable Explorer dialogs and a verifiable selection. It does not intercept command-line or third-party deletion. Right-click the tray icon to see the current **Start with Windows** status.

### Why are some results view-only?

LockLens uses the current Windows locations of Desktop, Downloads, Documents, Pictures, Music, Videos and other known folders, including redirected folders and English, Simplified Chinese and Traditional Chinese names.

- **View only** explains why the path or file identity could not be confirmed. A candidate path may still show processes, PIDs and usage details. Check the full path. A name match alone never permits process termination or deletion.
- **Unknown path** can show the original Explorer message when available. Reselect the original target and press F5 or right-click and choose **Rescan** to try again. Recovered candidates remain view-only. Cancel the old task and start a new deletion to verify the original selection.

## Manual inspection

1. **Check the path.** Look for the LockLens button beside supported English or Chinese Explorer dialogs. You can also open the inspector, drop an item on it or paste a path and press Enter.
2. **Identify the app.** Select a file, then click the process column if more than one app is using it. Press Ctrl+C to copy the file and process details. Folder scans include the directory and its contents and can be cancelled.
3. **Save your work.** Try **Close app** first. Respond to any save prompts. After the results refresh, retry the original operation in Explorer.

> [!WARNING]
> **Force quit** ends the entire process and may lose unsaved work. LockLens asks for confirmation and rechecks process identity and file usage. The manual inspector does not delete files.

| Result | What it means |
| --- | --- |
| Partial scan | Some items could not be checked. Review permissions or try a narrower path. |
| Disabled actions | Select a process first. Critical processes, Explorer, other users and unverified processes are view-only. |

## System resource usage

On Windows 11 x64 with local NTFS, v1.4.0's conflict-only CLI took **0.286–0.303 s** for 500 files with 5 sharing conflicts and **2.767–2.863 s** for 10,000 files with 50 conflicts. All expected conflicts were found in three runs per scenario. The v1.3.0 numbers below measured full GUI inspection. [Benchmark script](benchmarks/Measure-LockLens.ps1)

**The idle tray used about 12.1 MiB of working set in a local test.** It reacts to window events without periodically scanning drives. Manual scans run in a separate process that exits when the inspector closes.

| Local v1.3.0 test | Working set | Private bytes | Average CPU across the system | Observation or elapsed time |
| --- | ---: | ---: | ---: | ---: |
| Idle tray only | ~12.1 MiB | ~1.8–2.0 MiB | Near 0% | 60 seconds |
| Manual scan of 500 files, inspector only | ~17.0 MiB peak | ~2.7 MiB sampled peak | ~6.1% | 15.5–16.1 seconds |

<details>
<summary>Test conditions and larger folders</summary>

Windows 11 x64, 16 logical processors, local NTFS. The idle test sampled once per second with no measurable CPU time increase. Three scans of 500 small files in one folder, five held open by helper processes, were timed from inspector launch to results. Sampling was approximately every 20 ms. The inspector used roughly one logical processor. Its figures exclude the tray and helpers.

Working set includes resident pages that can be shared. Private bytes measure committed private memory. Do not add the columns. In a separate 10,000-file run with v1.2.1, the test harness stopped after 45 seconds with 1,595 items checked. That cutoff applies only to the test. Performance varies with file count, storage, system load and other applications. For large folders, try scanning a smaller subfolder first.

</details>

## Tray and startup

Look in the notification area, including hidden icons. Click to inspect or right-click for settings. Running the EXE again also opens the inspector. **Start with Windows** launches the tray at sign-in. **Add to Explorer context menu** adds file and folder commands, sometimes under **Show more options** in Windows 11. Both settings are off by default and apply only to your Windows account.

<details>
<summary><b>Installation, updates and removal</b></summary>

Portable builds support Windows 10 version 1607 or later and Windows 11 on x64, and Windows 11 on ARM64. The public executables are unsigned. The release includes matching SHA-256 files and GitHub build attestations.

Exit the tray and any inspector windows before replacing the EXE. Before moving or removing it, turn off the two optional integrations from the original location. The [Chinese guide](README.md) lists the per-user registry keys.
</details>

<details>
<summary><b>Privacy, scope and fallback options</b></summary>

The tray responds to desktop events. It scans on request or when a supported permanent deletion conflict is detected. The queue stays in memory. No scan history or telemetry is collected. Windows may contact a server when accessing network paths.

The dialog button depends on the window class and title and uses the last active Explorer selection. Verify the path before acting. If the shortcut is taken or the selection is unavailable, use drag and drop.

Local NTFS is the primary test target. LockLens queries native file information and falls back to [Restart Manager](https://learn.microsoft.com/windows/win32/api/restartmanager/nf-restartmanager-rmgetlist) for individual files when needed. Reparse points including links and some cloud placeholders are skipped. Network shares, drivers, restricted paths and momentary locks can produce incomplete results.
</details>

## Command line

```powershell
.\LockLens.exe --open
.\LockLens.exe --tray
.\LockLens.exe "C:\Example\notes.txt"
.\LockLens.exe --review-delete "C:\Example\Project" "C:\Example\notes.txt"
.\LockLens.exe --en --open
.\LockLens.exe --dark --open
```

You can also use `--zh` or `--light`. By default, the inspector follows your Windows app theme.

`--review-delete` opens an interactive review for one or more full paths. Wildcards, drive roots and share roots are rejected. Deletion requires checking targets and confirming in the UI. There is no silent delete mode.

### Read-only CLI

```powershell
& .\LockLens.exe --list --json 'C:\Example\report.pdf' 'C:\Example\Work' | ConvertFrom-Json
& .\LockLens.exe --list --json --conflicts-only --diagnostics 'C:\Example\Work'
```

Use `--deep` to check for accessible mapped modules. Diagnostic output omits paths, process names and PIDs. Exit codes are `0` for no sharing conflict, `1` for detected sharing conflicts, `2` for an incomplete result or scan error, and `64` for argument or output errors. Enable session diagnostics from the tray menu to copy counts for Explorer events without including file paths.

## Build and release

[Changelog](CHANGELOG.md) · [Compatibility and benchmark instructions](docs/testing.md) · [Contributing](CONTRIBUTING.md)

Install Visual Studio 2022 Build Tools with Desktop development with C++, x64 MSVC and a Windows SDK. Run `.\build.cmd test` for a build with disposable test fixtures or `.\package.ps1` to build, test and package into `dist`. Use `./package.ps1 -Architecture arm64` with the ARM64 toolchain.

[GitHub Actions](.github/workflows/windows.yml) builds branches and pull requests. To publish, update the versions in `src/app.rc` and push a matching `vX.Y.Z` tag. The release job verifies checksums before publishing the executable, portable ZIP, source ZIP and SHA-256 list.

When reporting issues, include the Windows version, storage type and steps to reproduce. Redact account names, sensitive paths and filenames.

[MIT License](LICENSE) · LockLens contributors
