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
  <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest/download/LockLens.exe"><strong>Download LockLens.exe</strong></a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest">Portable ZIP and checksums</a>
  &nbsp; · &nbsp; <a href="README.md">简体中文</a>
</p>

**One-time scan** — Drop one file or folder onto `LockLens.exe`. Close the inspector when you finish.<br>
**Keep it handy** — Double-click the EXE for silent tray mode. Select one item in Explorer and press <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>F10</kbd>.

<p align="center"><img src="docs/english.png" width="749" alt="A demo process, its PID, a file conflict and the two close actions"></p>

## Several locked files in one folder

Once Explorer reports the first lock and LockLens can verify the selected folder, it scans the remaining tree. There is no need to skip files one by one. Open **Usage details** for the full paths, process names and PIDs. A count of **Conflicts 2 / 3** means two of three open paths had a delete-sharing conflict. Files with the same name in different folders are listed separately. A shared process is ended only once.

To check before deleting, select one or more items in Explorer or on the desktop and choose **Review selection before deleting…** from the tray menu. This separate window starts with no items checked. Stop other deletion tasks first. The details list is read-only. Checking a folder for deletion includes all its contents.

## When permanent deletion is blocked

Run the tray app and use Explorer as usual. Supported English and Chinese permanent deletion conflicts open a shared queue. Successful deletions and Recycle Bin operations leave the queue closed.

LockLens checks the Explorer operation, so Shift + Delete, a permanent delete menu command or a direct deletion that bypasses the Recycle Bin can all work if the same supported dialog appears. Visible background operations remain monitored even during long deletes. Drives without a Recycle Bin, oversized items, virtual folders and remote paths depend on the actual dialog and the availability of a verifiable selection. Emptying the Recycle Bin is unsupported.

1. Check individual items, select all or clear the selection. A single initial target is checked by default. Later arrivals are added unchecked.
2. Select a name and open **Usage details** to review paths and processes. A single eligible process is preselected only when a conflict is detected. Save your work. A process can be shared with unchecked files.
3. Review the exact paths and processes before confirming.

| Action | Result |
| --- | --- |
| Cancel delete | Keep the checked files and processes. |
| End processes only | Keep the files. Retry Shift + Delete manually when ready. |
| End and delete permanently | End checked processes, verify the targets again and permanently delete checked items. If no process remains, confirm deletion alone. |

> [!IMPORTANT]
> A partial action stops the original Explorer batch before handling checked targets. Unchecked items remain in the queue. Folder deletion includes its contents. Cancellation cannot restore previously deleted items. Closing the queue leaves any still-active Explorer dialogs for manual handling.

The queue depends on recognizable Explorer dialogs and a verifiable selection. It does not intercept command-line or third-party deletion. Right-click the tray icon to see the current **Start with Windows** status.

### Why are some results view-only?

LockLens uses the current Windows locations of Desktop, Downloads, Documents, Pictures, Music, Videos and other known folders, including redirected folders and English, Simplified Chinese and Traditional Chinese names.

- **View only** explains why the path or file identity could not be confirmed. A candidate path may still show processes, PIDs and usage details. Check the full path. A name match alone never permits process termination or deletion.
- **Unknown path** can show the original Explorer message when available. Reselect the original target and click **Rescan** to try again. Recovered candidates remain view-only. Cancel the old task and start a new deletion to verify the original selection.

## Manual inspection

1. **Check the path.** Look for the LockLens button beside supported English or Chinese Explorer dialogs. You can also open the inspector, drop an item on it or paste a path and press Enter.
2. **Identify the app.** Check the process name, PID, executable path and example item. Select a row if several processes appear. Folder scans include the directory and its contents and can be cancelled.
3. **Save your work.** Try **Close app** first. Respond to any save prompts. After the results refresh, retry the original operation in Explorer.

> [!WARNING]
> **Force quit** ends the entire process and may lose unsaved work. LockLens asks for confirmation and rechecks process identity and file usage. The manual inspector does not delete files.

| Result | What it means |
| --- | --- |
| Conflict | A delete-access probe returned a sharing violation. Several apps can share a file and only some may prevent deletion. |
| In use | The app has the target open but may allow deletion. Try the original operation first. |
| Partial scan | Some items could not be checked. Review permissions or try a narrower path. |
| Disabled actions | Select a process first. Critical processes, Explorer, other users and unverified processes are view-only. |

## System resource usage

**The idle tray used about 11.3 MiB of working set in a local test.** It reacts to window events without periodically scanning drives. Manual scans run in a separate process that exits when the inspector closes.

| Local v1.2.1 test | Working set | Private bytes | Average CPU across the system | Observation or elapsed time |
| --- | ---: | ---: | ---: | ---: |
| Idle tray only | ~11.3 MiB | ~1.8–1.9 MiB | Near 0% | 60 seconds |
| Manual scan of 500 files, inspector only | ~16.3 MiB peak | ~2.7 MiB sampled peak | ~6.2% | 13.6–14.2 seconds |

<details>
<summary>Test conditions and larger folders</summary>

Windows 11 x64, 16 logical processors, local NTFS. The idle test sampled once per second with no measurable CPU time increase. Three scans of 500 small files in one folder, five held open by helper processes, were timed from inspector launch to results. Sampling was approximately every 20 ms. The inspector used roughly one logical processor. Its figures exclude the tray and helpers.

Working set includes resident pages that can be shared. Private bytes measure committed private memory. Do not add the columns. In a separate 10,000-file run, the test harness stopped after 45 seconds with 1,595 items checked. That cutoff applies only to the test. Performance varies with file count, storage, system load and other applications. For large folders, try scanning a smaller subfolder first.

</details>

## Tray and startup

Look in the notification area, including hidden icons. Click to inspect or right-click for settings. Running the EXE again also opens the inspector. **Start with Windows** launches the tray at sign-in. **Add to Explorer context menu** adds file and folder commands, sometimes under **Show more options** in Windows 11. Both settings are off by default and apply only to your Windows account.

<details>
<summary><b>Installation, updates and removal</b></summary>

Windows 10 version 1607 or later and Windows 11 x64. No separate runtime, driver or service is required. This executable is unsigned. Compare the output of `Get-FileHash .\LockLens.exe -Algorithm SHA256` with the matching release's `SHA256SUMS.txt`.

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

## Build and release

Install Visual Studio 2022 Build Tools with Desktop development with C++, x64 MSVC and a Windows SDK. Run `.\build.cmd test` for a build with disposable test fixtures or `.\package.ps1` to build, test and package into `dist`.

[GitHub Actions](.github/workflows/windows.yml) builds branches and pull requests. To publish, update the versions in `src/app.rc` and push a matching `vX.Y.Z` tag. The release job verifies checksums before publishing the executable, portable ZIP, source ZIP and SHA-256 list.

When reporting issues, include the Windows version, storage type and steps to reproduce. Redact account names, sensitive paths and filenames.

[MIT License](LICENSE) · LockLens contributors
