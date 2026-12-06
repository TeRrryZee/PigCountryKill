# 猪国杀（PigCountryKill）v2.0

基于 C++17 与 CMake 构建的双模式卡牌对战模拟器与 Windows Direct2D 客户端，包含完整核心规则引擎、隐藏信息概率 AI、5v5 斗猪猪经济账本与三平台自动化测试套件。

> **分支说明**：`master` 是当前活跃的 v2.0 开发与发布分支；`main` 仅保留仓库早期历史初始提交，请以 `master` 为开发与提 PR 的基准分支。

## 核心模式

- **经典身份模式（Classic）**：5～10 人身份局（主公 / 忠臣 / 反贼 / 内奸），支持 162 张牌组唯一物理所有权校验、12 个特色猪将双技能与原版无技能角色、60 轮终局裁定及确定性重放。
- **5v5 斗猪猪团战模式（TeamBattle）**：红蓝两队 5v5 交替回合对战，内置战力校准与动态十分之一整数赔率（`1.1x ~ 4.5x`，平局 `5.0x`）、12 位独立 RNG 隔离的 AI 赌徒与弹幕、64 字节定长 CRC32 WAL 经济账本、每日 3 次破产救济豆及版本化战绩统计（`stats_r2_s2.dat`）。

## v2.0 分层架构

```text
CMakeLists.txt / CMakePresets.json
├── src/core/        pig_core      规则引擎、162 物理牌所有权、状态哈希、确定性 RNG、回放与日志（零 UI / 零 Win32 依赖）
├── src/ai/          pig_ai        隐藏信息概率响应模型（TeamAlphaBeta / ClassicBelief / Heuristic / Random）
├── src/team/        pig_team      5v5 团战调度、赔率计算、WAL 经济账本、版本化战绩与文本解说
├── src/ui/          pig_ui_logic  纯布局与 60Hz 调度逻辑（零 Direct2D 运行时依赖，全平台可测）
├── src/ui/ + main   PigCountryKill_v2.0  Windows Direct2D / DirectWrite / WIC 客户端与 .rc 内嵌素材（仅 WIN32 构建）
└── tests/           9 个 CTest 套件 规则/技能、AI、经济与 WAL、进程强杀恢复、赔率校准、双模式压测、布局、烟雾、调度器
```

## 构建与测试

### Windows（MSVC / MinGW，含 Direct2D 客户端 + 9 项 CTest）

需要 CMake 3.20+、Ninja，以及 Visual Studio 2022 Build Tools（MSVC）或 MSYS2 MinGW64。

```powershell
# MSVC Release（在 x64 Native Tools / vcvars64 环境下执行）
cmake --preset msvc-release
cmake --build build/msvc-release --parallel
ctest --test-dir build/msvc-release --output-on-failure -V

# 可选：MSVC ASan / Debug CRT 泄漏检查 / MinGW64 Release
cmake --preset msvc-asan
cmake --preset msvc-debug-leaks
cmake --preset mingw-release
```

亦可使用仓库根目录的薄封装脚本：`build_msvc.bat`、`build_mingw.bat`、`build_tests_mingw.bat`。

### macOS / Linux（核心库 + 9 项 CTest，无需 Ninja）

需要 CMake 3.20+、`make` 及支持 C++17 的 Clang 或 GCC。非 Windows 平台默认跳过 `PigCountryKill_v2.0` Direct2D 客户端，完整编译所有静态库与 9 个自动化测试目标：

```bash
# Release 构建并运行全部 9 项 CTest
cmake --preset unix-release
cmake --build build/unix-release --parallel
ctest --test-dir build/unix-release --output-on-failure -V

# Debug 构建并运行测试
cmake --preset unix-debug
cmake --build build/unix-debug --parallel
ctest --test-dir build/unix-debug --output-on-failure -V
```

## 持久化与崩溃恢复语义（边界说明）

- **WAL 经济账本（`wallet_journal_v1.jnl`）**：
  - 采用固定 64 字节小端帧 + IEEE 802.3 CRC32 校验，严格先落盘再更新内存状态，具备单写者独占锁（Windows 独占写共享模式 / POSIX 非阻塞 `flock(LOCK_EX | LOCK_NB)`）。
  - 写入或刷新失败时自动截断回滚至 `prevSize` 并同步；若回滚本身也失败，则毒化当前句柄并拒绝后续写入，同时记录原始写入失败与回滚失败两层错误，直至重新打开走完整 CRC/序号恢复流程。
  - 尾部半写或末帧 CRC 损坏在重开时自动截断并退还残留 `LOCKED` 托管；中间帧损坏则备份为 `wallet_journal_corrupt_<ts>.jnl.bak` 并锁定写入，绝不静默覆盖。
- **版本化战绩统计（`stats_r2_s2.dat`）**：
  - 采用同目录临时文件完整写入 + 刷新关闭 + 原子重命名替换（Windows `FlushFileBuffers` + `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`；POSIX `write` + `fsync` + `close` + `rename` + 父目录 `fsync`）。
  - 旧版 `pigcoins.dat` 与 `stats.dat` 永不删除，首次迁移时保留 `.bak` 备份。
- **已验证边界（请勿过度外推）**：
  - 自动化测试（`wal_terminate_process_recovery` 与 `economy_and_wal_contract`）明确验证的是**操作系统级进程异常强杀**（Windows `TerminateProcess` 与 POSIX `SIGKILL`）以及受控 I/O 故障注入场景下的账本一致性与恢复行为。
  - 平台持久化调用遵循各自操作系统语义：Windows `FlushFileBuffers`、Linux/macOS `fsync()` 与父目录 `fsync()`（在底层文件系统支持时）负责将操作系统页缓存与目录项刷出；其中 macOS `fsync()` 与 `F_FULLFSYNC` 对磁盘易失性写缓存的物理落盘语义存在差异，且 CI 未模拟整机断电或存储控制器故障，因此本项目**不宣称**覆盖任意硬件断电场景的通用物理持久性保证。
