# 回归测试底座实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 superpowers:executing-plans 逐任务实现此计划。步骤使用复选框语法来跟踪进度。

**目标：** 给当前 Win32 C++ 项目补上可重复运行的无 UI 回归测试，并清理已知编译警告。

**架构：** 新增 `tests/smoke_simulation.cpp` 作为控制台测试入口，复用现有引擎源码但不启动窗口。`TeamBattleEngine` 暴露只读校验接口，测试通过这些接口检查牌数守恒、站位一致性和团战目标合法性。

**技术栈：** C++17、MinGW g++、现有 Win32/GDI+ 头文件、批处理脚本。

---

### 任务 1：写失败的回归测试

**文件：**
- 创建：`tests/smoke_simulation.cpp`
- 创建：`build_tests_mingw.bat`

- [ ] **步骤 1：编写失败测试**

测试入口初始化 `AppState`，跑经典模式与团战模式 smoke 测试。团战测试调用尚不存在的 `TeamBattleEngine::countAllCards()` 和 `TeamBattleEngine::validateSlots()`，所以首次编译应失败。

- [ ] **步骤 2：运行测试验证失败**

运行：`cmd /c build_tests_mingw.bat`
预期：编译失败，提示 `countAllCards` 或 `validateSlots` 未定义。

### 任务 2：补只读校验接口

**文件：**
- 修改：`team_battle.h`
- 修改：`team_battle.cpp`

- [ ] **步骤 1：实现 `countAllCards()`**

将内部 `GameEngine::countAllCards()` 作为只读接口暴露给测试。

- [ ] **步骤 2：实现 `validateSlots()`**

检查红蓝站位长度、玩家 ID 范围、队伍归属、重复 ID、存活状态与 `slot` 字段一致。

### 任务 3：修牌流守恒问题

**文件：**
- 修改：`game_engine.cpp`

- [ ] **步骤 1：修延时锦囊放置**

放置新延时牌时，如果判定区已有牌，旧牌进入弃牌堆。

- [ ] **步骤 2：修延时牌重复入弃牌堆**

`playOneCard()` 和 `executeCardDecision()` 放置延时牌后不再立即把同一张牌放入弃牌堆。

### 任务 4：清理编译警告

**文件：**
- 修改：`cards.h`

- [ ] **步骤 1：修 UTF-8 hex escape 拼接**

将紧跟数字或十六进制字符的 `\x..` 字符串拆成相邻字面量，避免 `hex escape sequence out of range`。

### 任务 5：验证

- [ ] **步骤 1：运行测试脚本**

运行：`cmd /c build_tests_mingw.bat`
预期：编译成功，测试输出 `PASS`。

- [ ] **步骤 2：运行完整构建**

运行 MinGW 完整构建命令，输出到临时目录。
预期：退出码 0。
