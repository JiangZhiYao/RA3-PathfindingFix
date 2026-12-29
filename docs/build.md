# 开发与离线测试

## 构建环境

Windows，Visual Studio 2022 或 Build Tools 2022，安装 MSVC x86/x64 工具和 Windows SDK。项目使用 C++17、x86 和静态 CRT。默认构建无需游戏、加载器、Python 或模组。以下命令均在源码仓库根目录的 PowerShell 运行。

```powershell
.\build.cmd
```

脚本通过 `vswhere` 查找带有 C++ 工具的 Visual Studio，也可直接从 x86 开发者命令提示符运行。构建输出为 `dist\PathfindingFix.asi` 和 `dist\PathfindingFix.ini`，中间文件写入 `work`。测试失败时返回非零退出码。基础测试包括重试策略、记录槽冲突、默认配置、诊断日志以及 32 位插件加载和导出检查。

## 可选的本地回归

使用自己安装的匹配版本游戏。将下面的示例路径改为本机文件路径。传入文件只用于离线读取。脚本不会启动游戏或写入游戏目录。

```powershell
$game = 'C:\Games\Red Alert 3\Data\ra3_1.12.game'
.\build.cmd $game
```

这会额外在独立测试进程内检查文件摘要、六组虚表入口、冲突保护、重复安装保护和定时审计。游戏文件版本不符时该测试失败。

需要验证原生状态调度流程时，在本地使用 Python 3.13 和独立虚拟环境。先执行上述构建，确保编译产物和 `work\plugin.map` 来自同一次构建。

```powershell
py -3.13 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tests\requirements.txt
.\.venv\Scripts\python.exe tests\emulate.py $game
```

模拟使用本地游戏文件、编译出的插件和人工构造的单位，替代了地图寻路服务及部分辅助调用。覆盖远距离误报完成、连续 100 次重试及第 101 次拦截、改令、停止、原生搜索未结束和其他排除条件。真实地形与多单位避让仍需在游戏内验证。可选的 `--installed` 会先要求已安装的插件与本次编译产物逐字节相同，重新编译后即使源码相同也可能因时间戳不同而失败。

## 源码导航

| 文件 | 负责内容 |
|---|---|
| `src/Plugin.cpp` | 入口、游戏构建检查、配置和旧移动流程 |
| `src/Bindings.h` | 绑定校验和定时审计 |
| `src/UnitObserver.h`、`src/UnitRecovery.h` | UnitAI 状态观察、原目标恢复和排除条件 |
| `src/Recovery.h`、`src/Episodes.h` | 重试规则、独立记录和回收 |
| `src/Diagnostics.h` | 事件采样、日志字段和汇总 |
| `tests/Tests.cpp`、`tests/Adapter.cpp` | 策略、配置、日志和本地构建兼容性测试 |
| `tests/emulate.py` | 可选的离线模拟回归 |

## 发布

```powershell
.\build.cmd
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
.\package.ps1
```

`release\RA3-PathfindingFix-v1.4-win32.zip` 只含插件、默认配置、可选加载器配置、文档与许可。脚本会输出 SHA-256。发布时把该 ZIP 作为 GitHub Release 附件，仓库只提交源文件。GitHub Actions 工作流会构建并上传测试产物，不会自动创建公开 Release。

发布前核对版本、配置、日志说明和支持的游戏摘要。不要提交本地游戏文件、测试用游戏镜像、加载器 DLL、回放、日志或工作目录。第三方依赖包括 [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)、[pefile](https://github.com/erocarrera/pefile) 和 [Unicorn](https://github.com/unicorn-engine/unicorn)。它们独立获取，原项目的许可继续适用。
