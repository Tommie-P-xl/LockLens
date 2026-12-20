<p align="center">
  <img src="docs/banner.svg" width="100%" alt="LockLens · Windows File Usage Inspector">
</p>

<p align="center">
  <a href="https://github.com/Tommie-P-xl/LockLens/actions/workflows/windows.yml"><img alt="Build" src="https://github.com/Tommie-P-xl/LockLens/actions/workflows/windows.yml/badge.svg?branch=main"></a>
  <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/Tommie-P-xl/LockLens?color=00736e&label=release"></a>
  <img alt="Windows x64 and ARM64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20%C2%B7%20x64%20%2B%20ARM64-166697">
  <a href="LICENSE"><img alt="MIT" src="https://img.shields.io/badge/license-MIT-476174"></a>
</p>

<h3 align="center">Windows 提示“文件正在使用”？看看是哪个程序占着它。</h3>
<p align="center">单文件运行 · 静默托盘 · 跟随系统明暗主题 · 支持中文和英文</p>

<p align="center">
  <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest/download/LockLens.exe"><strong>下载最新版 LockLens.exe</strong></a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest">便携包与校验文件</a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/tag/v1.4.0">v1.4.0 更新说明</a>
  &nbsp; · &nbsp; <a href="https://github.com/Tommie-P-xl/LockLens/releases/latest/download/LockLens-arm64.exe">Windows ARM64</a>
  &nbsp; · &nbsp; <a href="README.en.md">English</a>
</p>

**只用一次**　把一个文件或文件夹拖到 `LockLens.exe` 图标上，检测完关掉窗口即可。<br>
**经常使用**　双击 EXE 静默启动。在资源管理器选中一项，按 <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>F10</kbd>。

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/dark.png">
    <img src="docs/light.png" width="931" alt="LockLens 显示演示程序的进程名称、PID、删除冲突和关闭按钮">
  </picture>
  <br>
  <sub><a href="docs/light.png">浅色界面</a>　·　<a href="docs/dark.png">深色界面</a>　·　<a href="docs/english.png">English UI</a></sub>
</p>

## 文件夹里有多个文件删不掉？

资源管理器第一次报告占用时，只要能核验最初选中的文件夹，LockLens 就会扫描它和仍在里面的子目录、文件。**不需要在资源管理器里逐个点「跳过」。** 系统弹出的队列优先扫描删除冲突，已找到的项目会陆续显示。可用「深度扫描」补查允许共享删除的占用和可读取的加载模块。每个路径单独一行，直接显示文件名、所在文件夹、进程名、PID 和状态。共享进程的文件排在一起，组内按文件名排序。不同目录下的同名文件可以分别处理。

### 「删除冲突」和「正在使用」有什么区别？

<p align="center"><img src="docs/usage.png" width="931" alt="六个打开的文件中有五个删除冲突。Timeline.pdf 仅显示正在使用。"></p>

图中 6 个文件都被程序打开，只有 5 个检测到了删除冲突。左上角「已选 2 / 6」表示你勾选了两项，和冲突数量分开统计。

| 状态 | 检测结果 | 建议 |
| --- | --- | --- |
| **删除冲突** | Windows 在测试删除访问时报告共享冲突。 | 保存工作，先关闭相关文档，再按 F5 复查。 |
| **正在使用** | 程序打开了文件，但测试时没有报告共享冲突。 | 可先回到资源管理器重试删除，无需急着结束进程。 |

例如，图中的 `Research notes.pdf` 和 `Timeline.pdf` 由同一个进程打开，状态却不同。**冲突按路径判断**。同一文件被多个进程打开时，仅凭此结果无法判定是哪一个进程阻止删除。文件夹本身如果发生冲突，也会计入总数。

检测不会实际删除文件。权限不足、链接、驱动或瞬时占用可能影响结果，「正在使用」也不能保证删除一定成功。

**想先检查再删？** 在资源管理器或桌面选中一个或多个项目，右击托盘里的 LockLens，选择「永久删除前检查所选项…」。这个独立窗口默认不勾选目标，不会自动删除。请先停止其他删除任务。只想查占用时，仍可直接拖放到 EXE。

## 永久删除遇到占用

双击启动托盘后，照常在资源管理器里永久删除。**只有检测到受支持的永久删除占用提示时，才自动打开处理窗口。** 正常删除、移动和回收站操作不会打开这个窗口。

识别依据是资源管理器显示的操作和占用提示，无需监听按键。后台文件操作窗口在显示期间也会持续检查，适合删除耗时较长的大目录。

| 入口 | 支持范围 |
| --- | --- |
| Shift + Delete、菜单或工具栏的永久删除、按住 Shift 选择删除 | 出现可识别的资源管理器永久删除占用提示时自动打开。 |
| 禁用回收站后直接删除、超出回收站容量或不支持回收站的位置 | 取决于实际提示和能否核验原选中项，无法保证所有磁盘和网络路径。 |
| 普通移入回收站、清空回收站 | 不接管。回收站里的原始路径和磁盘对象可能已经不同。 |
| CMD、PowerShell、脚本、第三方文件管理器 | 不监听其他程序的删除命令。可先通过托盘或下方命令行入口打开检查窗口。 |

<p align="center"><img src="docs/queue.png" width="931" alt="深色主题中的文件列表，表头显示部分勾选"></p>

窗口可以调整大小。搜索框支持文件名、进程名或 PID，也可切换「仅看冲突」或跳到下一条冲突。**操作只应用于当前可见且勾选的行**。隐藏的勾选会保留，清除筛选后可继续处理。

1. **勾选文件**　点击表头勾选框可全选或清空，横线表示部分选中。按空格可切换当前行。自动弹窗仅在最初只有一个独立文件时预勾选它。后续加入的文件、文件夹内新发现的占用项均需自行勾选。
2. **核对进程**　点击文件名查看完整路径。点击进程列或右键可选择要结束的进程。只有一个进程且检测到冲突、允许结束时才会预选。多个进程共用文件时，请逐个核对。同一个进程只会结束一次。结束共享进程可能影响其他文件，确认窗口会列出已识别的关联项。
3. **选择操作**　结束进程和永久删除前会再次显示目标清单。请先保存工作。

| 操作 | 对勾选项的影响 |
| --- | --- |
| 取消删除 | 保留项目和进程，从队列移除所选项。 |
| 正常关闭 | 请求程序正常退出，保留文件。处理保存提示后按 F5 复查。 |
| 强制结束 | 结束所选进程并保留文件。 |
| 结束进程并永久删除 | 结束勾选的进程，重新核验占用和文件身份后永久删除。已无进程占用时，按钮会显示「永久删除所选项」。 |

> [!IMPORTANT]
> Windows 可能把多项合并成一个任务。处理其中一部分时，LockLens 先停止对应的原批次，未勾选的项目留在窗口里，不会自动删除。直接关窗不会执行勾选操作，未停止的任务请回到资源管理器处理。已删除的项目无法恢复。**仅删除已勾选并再次确认的文件和空文件夹。** 文件夹中未列出的内容会保留。

队列依赖资源管理器的中英文操作窗口和当前选中项。文件已经移走、身份无法核验、多个窗口来源不明或系统版本不兼容时，请手动检查。文件夹扫描列出检测到占用的项目。处理完占用后，如需删除剩余内容，可回到资源管理器重试。

### 为什么有时只能查看占用？

LockLens 按当前 Windows 账户的实际位置识别桌面、下载、文档、图片、音乐、视频等目录，兼容简体中文、繁体中文和英文显示名，也支持已迁移到其他盘的特殊目录。

- **仅供查看**　原选中项丢失、来源不符或文件标识无法读取时，窗口会说明原因。若能找到候选路径，仍会显示检测到的进程、PID 和文件路径。请先核对完整路径。仅凭同名匹配不能结束进程或删除文件。
- **路径未知**　无法定位目标或有多个同名候选项时，窗口会尽量显示资源管理器的提示。重新选中原项目后按 F5 或右键选择「刷新」可尝试补查。补查结果只供查看，如需处理，请取消原任务并重新发起删除。

## 手动检测

1. **找到目标**　托盘运行时，部分中英文资源管理器占用弹窗旁会出现「LockLens · 检测占用」。单击后核对路径。没有出现按钮时，可以拖放目标，或打开检测窗口粘贴路径并按回车。
2. **确认进程**　点击文件行查看完整路径。若同一个文件由多个进程占用，点击进程列选择要关闭的程序。按 Ctrl+C 可复制当前行的文件和进程信息。扫描文件夹时会检查子目录，可随时取消。
3. **保存并关闭**　优先使用「正常关闭」，处理程序自己的保存提示。检测结果会自动刷新。回到资源管理器，重试删除、移动或重命名。

> [!WARNING]
> 「强制结束」会终止整个进程，未保存的工作可能丢失。LockLens 会先请求确认，并重新核对进程身份和占用关系。手动检测窗口不执行删除。批量操作完成后可点「处理结果」展开逐项清单。

| 看到的结果 | 如何处理 |
| --- | --- |
| **检测不完整** | 部分对象无法检查。核对权限，或缩小到具体的本地文件。 |
| **关闭按钮不可用** | 多条结果请先选一行。关键进程、资源管理器、其他用户和无法核验身份的进程仅供查看。 |

## 系统资源占用

v1.4.0 在 Windows 11 x64、本地 NTFS 用命令行快速模式测试，每个场景运行 3 次。500 个文件、5 个共享冲突用时 **0.286–0.303 秒**。10,000 个文件、50 个共享冲突用时 **2.767–2.863 秒**。每次都找到了预设冲突。这里统计的是找删除冲突的命令行路径，下面 v1.3.0 的数据是完整检测窗口，覆盖范围和计时入口不同。 [复测脚本](benchmarks/Measure-LockLens.ps1)

**日常只运行托盘时，实测工作集约 12.1 MiB。** 托盘响应窗口事件，空闲时不会定期扫描磁盘。打开检测窗口后，独立进程按需检查目标，关窗后退出。

| v1.3.0 本地测试 | 工作集 | 私有提交内存 | 平均 CPU（整机） | 观察时间或耗时 |
| --- | ---: | ---: | ---: | ---: |
| 仅托盘，空闲 | 约 12.1 MiB | 约 1.8–2.0 MiB | 接近 0% | 连续 60 秒 |
| 手动扫描 500 个文件，单独统计检测进程 | 峰值约 17.0 MiB | 采样峰值约 2.7 MiB | 约 6.1% | 15.5–16.1 秒 |

<details>
<summary>测试条件与大目录表现</summary>

Windows 11 x64，16 个逻辑处理器，本地 NTFS。空闲时每秒采样一次，60 秒内未测出进程 CPU 时间增长。扫描测试在同一目录放入 500 个小文件，其中 5 个被测试进程占用。从启动检测窗口到显示结果共测 3 次，期间每约 20 毫秒采样。扫描时的 CPU 用量约相当于一个逻辑处理器，扫描行不含托盘及测试辅助程序。

工作集包含可共享的驻留内存，私有提交内存是另一种统计口径，两列不能相加。v1.2.1 的 10,000 个文件测试在 45 秒时已检查 1,595 项，随后测试脚本停止了本次测量。软件本身没有这个时限。文件数量、磁盘、系统负载和同时运行的程序都会影响结果。大目录建议先选中具体子目录检测。

</details>

## 托盘和开机自启

双击后没有弹窗是正常的。请在任务栏通知区域或隐藏图标里找放大镜图标。**单击检测，右击设置**。再次双击 EXE 也能打开检测窗口。

| 右键选项 | 作用 |
| --- | --- |
| 开机自启 | 右键菜单直接显示「已开启」「已关闭」或「系统已禁用」。开启后当前用户登录 Windows 时静默进入托盘。默认关闭。 |
| 添加到右键菜单 | 右击文件或文件夹即可检测。Windows 11 可能需要点「显示更多选项」。默认关闭。 |
| 退出 LockLens | 停止托盘、快捷键和占用弹窗辅助按钮。 |

<details>
<summary><b>安装、更新和卸载</b></summary>

提供 Windows 10 1607 及以上和 Windows 11 的 x64 便携版，以及 Windows 11 ARM64 原生便携版。只需一个 EXE，无需安装服务、驱动或额外运行库。建议先把 EXE 放到固定位置，再启用可选集成。发布的 EXE 尚未做 Authenticode 签名。可下载对应架构的 SHA-256 清单，也可通过 GitHub 验证构建来源。

```powershell
Get-FileHash .\LockLens.exe -Algorithm SHA256
```

原地更新时退出托盘、关闭检测窗口，再替换 EXE。移动或卸载前，用原位置的程序取消已经勾选的两个选项，然后退出并移动或删除文件。

两个可选功能仅作用于当前用户，使用以下注册表位置。

- `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 下的 `LockLens` 值
- `HKCU\Software\Classes\*\shell\LockLens`
- `HKCU\Software\Classes\Directory\shell\LockLens`

</details>

<details>
<summary><b>快捷键没有反应，或自动选中的路径不对？</b></summary>

若其他程序已占用快捷键，托盘菜单不会显示该组合键。可直接单击图标。弹窗按钮读取最近活动的资源管理器视图所选的单个对象。多个窗口、多选、虚拟目录或某些系统版本可能导致识别失败，请改用拖放。辅助按钮依赖对话框的类型和标题，无法覆盖所有语言及第三方文件管理器。

</details>

<details>
<summary><b>隐私与检测范围</b></summary>

托盘响应窗口事件，在用户手动检测或识别到永久删除占用时扫描目标。队列仅在内存中维护。LockLens 不保存路径历史、不收集遥测、不上传检测结果。检测网络路径时，Windows 可能连接相应服务器。

主要测试环境为本地 NTFS。程序先查询 Windows 原生文件信息，查询不可用时尝试对单个文件使用 [Restart Manager](https://learn.microsoft.com/windows/win32/api/restartmanager/nf-restartmanager-rmgetlist)。目录本身不支持此回退。重解析点（包括符号链接、目录联接和部分云端文件）会跳过。受限目录、远程共享、内核驱动和瞬时占用可能查不到。工具不修改其他进程的文件句柄。

</details>

## 命令行

```powershell
.\LockLens.exe --open                  # 只打开检测窗口
.\LockLens.exe --tray                  # 静默启动，已在运行时直接返回
.\LockLens.exe "C:\Example\notes.txt"  # 检测指定路径
.\LockLens.exe --review-delete "C:\Example\Project" "C:\Example\notes.txt"
.\LockLens.exe --en --open             # 本次使用英文，也可指定 --zh
.\LockLens.exe --dark --open           # 本次使用深色，也可指定 --light
```

`--review-delete` 只打开检查窗口，支持多个完整路径，不接受通配符、磁盘根目录或共享根目录。需要手动勾选并确认才能永久删除。程序没有静默删除模式。

### 只读命令行

```powershell
& .\LockLens.exe --list --json 'C:\Example\report.pdf' 'C:\Example\Work' | ConvertFrom-Json
& .\LockLens.exe --list --json --conflicts-only --diagnostics 'C:\Example\Work'
```

`--conflicts-only` 启用快速模式。`--deep` 允许用已加载的可执行模块补查。`--diagnostics` 只输出计数、耗时和错误码，省略路径、进程名和 PID。退出码 `0` 表示无共享冲突，`1` 表示发现共享冲突，`2` 表示至少一项无法完整检测，`64` 表示参数或输出错误。托盘也可选择「记录本次托盘诊断」及「复制托盘诊断」，记录仅保留在本次运行内。

## 构建和发布

[更新日志](CHANGELOG.md) · [兼容性和性能测试](docs/testing.md) · [参与开发](CONTRIBUTING.md)

安装 Visual Studio 2022 或 Build Tools，勾选「使用 C++ 的桌面开发」、MSVC x64 工具和 Windows SDK。在项目根目录打开 PowerShell。

```powershell
.\build.cmd test     # 编译、运行临时文件和进程测试
.\package.ps1               # x64
.\package.ps1 -Architecture arm64  # 使用 ARM64 MSVC 工具链，生成 dist 目录
```

[GitHub Actions](.github/workflows/windows.yml) 在分支推送和拉取请求中构建并测试。发布时更新 `src/app.rc` 的版本号，再推送匹配的 `vX.Y.Z` 标签。工作流校验版本和 SHA-256 后发布 EXE、便携 ZIP、源码 ZIP 及校验文件。只有标签发布任务拥有仓库写权限。

提交问题时请附上 Windows 版本、操作步骤和文件所在的存储类型。请隐去用户名、真实文件路径和敏感文件名。

[MIT License](LICENSE) · LockLens contributors
