# RA3 Pathfinding Fix

《红色警戒 3》单机移动指令恢复插件 · v1.4 · Windows x86 · [0BSD](LICENSE)

An unofficial single-player plugin for Red Alert 3. Retries a point-move order when a unit reports completion or failure far from its assigned destination. Requires a matching 1.12 game build and a 32-bit ASI loader.

当你让一队船驶过狭窄水道，有时个别船只还离目标很远，引擎就把它们的移动任务判定为完成。这个插件会在原指令仍然有效时，让游戏沿用原目标重新寻路。你仍然可以随时让单位停止或改去其他位置。

## 我们的分工与开源初衷

有一轮实测，20 艘船接到移动指令，3 艘停在了半路。我们想解决的就是这件事。玩家下达一次命令后，应该能放心把注意力转回战场，不用一路回头找掉队的船。

- **项目发起人**（红警 3 玩家）提出问题、设计重试规则、决定哪些情况下必须尊重玩家的新指令，并在游戏里反复测试，记录掉队和恢复的过程。
- **OpenAI Codex**（AI 辅助开发）结合实测反馈和日志进行引擎逆向分析，设计并实现移动指令恢复逻辑，编写和运行离线回归测试。

我们选择用 [0BSD](LICENSE) 开源，希望遇到同样问题的玩家能直接用上这个修复，也希望其他开发者能在此基础上继续改进，少走一些弯路。欢迎自由使用、复制、修改和再发布本项目的原创代码与文档，无需署名。

## 适用范围

- **仅供单机遭遇战使用。** 已在日冕环境下测试舰船移动，其他模组、联机和 1.13 未验证。仅支持下面列出的 1.12 构建。
- 面向本地玩家的普通定点移动。排除飞机、采矿车、建筑、其他玩家、跟踪目标和录像回放等情况。
- 每个单位每次连续受阻默认最多重试 **100 次**。出现足够位移后重新计数。正常移动中不会因为选中单位而重复下令。
- 仍由游戏计算路线和处理碰撞。完全堵死、目标不可达、已失去原任务的闲置单位，或始终没有结束的 UnitAI 移动任务，可能无法恢复。

## 安装前核对版本

在游戏根目录打开 PowerShell，执行以下命令。文件名相同也可能属于不同构建。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\Data\ra3_1.12.game'
```

支持的构建为 `1.12.3444.25830`，SHA-256 应为

```text
BBB20686222678209DD16F11FBD8F2025072FE3F2D851EECEFD83639C5AEC0FD
```

插件校验游戏文件后才启用。若不匹配，请保留原文件，不要改名或替换游戏程序来尝试适配。

## 安装与停用

1. 退出游戏。使用 `RA3-PathfindingFix-v1.4-win32.zip`，或按[构建说明](docs/build.md)从源码生成。GitHub 自动提供的 Source code 压缩包只含源码。
2. 已有能加载 `Data\plugins` 中插件并调用 `InitializeASI` 的 32 位 ASI 加载器时，保留现有加载器。首次安装可从 [Ultimate ASI Loader v10.1.4](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v10.1.4) 获取 32 位 `Ultimate-ASI-Loader-NoPDB.zip`，将解压出的加载器 DLL 命名为 `winmm.dll`，放入游戏的 `Data` 目录，再把本项目的 `config\winmm.ini` 复制到该目录。若已有同名文件，请先核对用途，避免覆盖。保留已有的 `d3d9.dll` 等其他组件。
3. 将玩家包中的 `Data\PathfindingFix.ini` 和 `Data\plugins\PathfindingFix.asi` 按相同层级放入游戏目录。升级前备份原配置，确保只加载一份插件。
4. 照常启动单机遭遇战。打开 `Data\PathfindingFix.log`，核对最新时间的 `v1.4 ready`。出现 `partial` 表示只有部分入口生效，`build mismatch` 表示游戏构建不匹配。没有新日志时，先检查加载器、配置位置和目录写入权限。

```text
Red Alert 3/
└── Data/
    ├── ra3_1.12.game        游戏自带
    ├── winmm.dll            仅示例加载器方案需要，另行获取
    ├── winmm.ini            同上
    ├── PathfindingFix.ini
    └── plugins/
        └── PathfindingFix.asi
```

**停用**　退出游戏，把 `Data\PathfindingFix.ini` 中的 `Enabled` 改成 `0`。要移除插件，退出后移走该配置和 `Data\plugins\PathfindingFix.asi`。日志可自行保留。其他插件可能共用加载器，请勿一并删除。

## 设置和实测

编辑 `[Recovery]` 段，重新启动后生效。时间以游戏逻辑帧为准，正常速度约每秒 15 个逻辑帧。

| 参数 | 默认值 | 范围 | 含义 |
|---|---:|---|---|
| `Enabled` | 1 | 0 或 1 | 是否启用 |
| `MaxRetries` | 100 | 1–100 | 每次连续受阻的重试上限 |
| `RetryTicks` | 18 | 10–90 | 最小间隔，按单位编号额外错开 0–5 帧 |
| `ArrivalRadius` | 115 | 75–300 | 目标附近不再重试，单位为世界坐标距离 |
| `ProgressDistance` | 12 | 5–50 | 重置连续次数需要的位移，绕路也可能达到 |
| `StallTicks` | 30 | 15–150 | 旧移动流程的停滞阈值，UnitAI 不靠此值强制打断移动 |

用一队船通过狭窄水道，观察是否有单位在未收到新指令时自行恢复。在另一轮中途停止或改令，检查是否服从新指令。`retry far` 说明发起过重试，`progress after retry` 说明发生了位移，`near after retry` 才说明回到目标附近。详见[日志和排查](docs/diagnostics.md)。

## 开发与反馈

Windows 上安装 Visual Studio 2022 的 C++ 桌面开发工具后运行 `.\build.cmd`。编译和基础测试无需安装游戏。[开发说明](docs/build.md)介绍可选的本机离线回归、打包和源码分工。

反馈问题时请提供游戏构建、模组、单位类型、操作步骤、是否改令，以及相关时段的少量日志。请勿上传游戏文件、个人路径或完整游戏目录。

## 许可

本项目原创代码和文档采用 [BSD Zero Clause（0BSD）](LICENSE)，允许商用、修改、闭源和再分发，无需署名。软件按现状提供。游戏、模组、第三方加载器和测试依赖各自遵循原有许可，均未随本项目分发。本项目为非官方社区作品。
