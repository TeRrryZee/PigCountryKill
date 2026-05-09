# 5v5 自动战斗模拟器 实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）逐任务实现此计划。步骤使用复选框（`- [ ]`）语法来跟踪进度。

**目标：** 新建 TeamBattleEngine 类，实现 10 人 5v5 红蓝队自动对战

**架构：** 新增 `team_battle.h`/`team_battle.cpp`，TeamBattleEngine 内部封装一个 GameEngine 实例来复用它所有的卡牌结算逻辑（playKill/takeDamage/锦囊等），自己只负责：队伍分配、回合顺序、距离计算、死亡递补、轮数限制

**技术栈：** C++17, Win32, GDI+（UI 复用），MinGW g++ -static

---

### 文件结构

| 文件 | 职责 |
|------|------|
| `team_battle.h` (新建) | Team 枚举、TeamBattleEngine 类声明 |
| `team_battle.cpp` (新建) | 全部实现 |
| `game_engine.h` (修改) | 部分 private 成员改为 protected，允许 TeamBattleEngine 访问 |
| `ui_window.cpp` (修改) | 加模式切换，支持 teamBattle 入口 |
| `ui_render.cpp` (修改) | drawPlayer() 加队伍色环 |
| `app_state.h` (修改) | 加 TeamBattleEngine 实例和模式标志 |
| `build_mingw.bat` (修改) | 编译列表加 team_battle.cpp |

---

### 任务 1：team_battle.h — 类声明

**文件：** 新建 `D:\woRk\PigCountryKill\team_battle.h`

```cpp
#pragma once
#include <vector>
#include <deque>
#include "game_engine.h"

enum Team { TEAM_RED, TEAM_BLUE };

struct TeamPlayer {
    Player data;
    int slot;       // 1-5 站位号
    Team team;
};

class TeamBattleEngine {
public:
    TeamBattleEngine();

    // 初始化：传入 10 个角色，随机分两队各 5 人
    void initBattle(const PigCharacter chars[10]);

    // 步进——复用 ActionInfo，跟 GameEngine::step() 一样
    ActionInfo step();
    bool isGameOver() const { return m_gameOver; }
    int  currentPlayer() const { return m_currentGlobalId; }
    int  roundNumber()   const { return m_round; }
    Team winner()        const { return m_winner; }
    int  playerCount()   const { return 10; }

    // 查询
    const Player& player(int globalId) const;
    Team playerTeam(int globalId) const;
    const std::vector<int>& redSlots()  const { return m_redSlots; }
    const std::vector<int>& blueSlots() const { return m_blueSlots; }

    const std::vector<std::string>& recentLog() const;

private:
    // 10 个角色数据（全局 ID 1-10, 红1-5 蓝6-10）
    TeamPlayer m_players[10];

    // 红蓝队站位（值为全局ID，空位=0）
    std::vector<int> m_redSlots;   // 5 个位置
    std::vector<int> m_blueSlots;  // 5 个位置

    GameEngine m_engine;     // 内部引擎（复用卡牌结算）
    AIBrain*   m_brain;      // AI 决策

    int  m_round = 0;
    int  m_currentGlobalId = 1;
    bool m_gameOver = false;
    Team m_winner = TEAM_RED;

    // 回合顺序队列
    std::vector<int> m_turnOrder;
    size_t m_turnIdx = 0;
    bool   m_redFirst;

    // 内部方法
    void buildTurnOrder();
    int  teamDistance(int attackerGlobalId, int targetGlobalId) const;
    void applyDeathReplace(int globalId);
    void syncToEngine();    // 把 TeamPlayer 状态推到 m_engine
    void syncFromEngine();  // 从 m_engine 拉回 TeamPlayer 状态
    void runTeamTurn(int globalId);
};
```

---

### 任务 2：team_battle.cpp — initBattle()

**文件：** 新建 `D:\woRk\PigCountryKill\team_battle.cpp`

```cpp
#include "team_battle.h"
#include <algorithm>
#include <cstdlib>

TeamBattleEngine::TeamBattleEngine() {
    m_brain = new AIBrain();
}

void TeamBattleEngine::initBattle(const PigCharacter chars[10]) {
    // 1. 随机打乱 10 个角色
    PigCharacter shuffled[10];
    for (int i = 0; i < 10; i++) shuffled[i] = chars[i];
    for (int i = 0; i < 10; i++) {
        int j = rand() % 10;
        std::swap(shuffled[i], shuffled[j]);
    }

    // 2. 前 5 个给红队，后 5 个给蓝队
    for (int i = 0; i < 5; i++) {
        m_players[i].data.id = i + 1;
        m_players[i].data.identity = ID_ZP;  // 红队=忠猪（统一阵营）
        m_players[i].data.character = shuffled[i];
        m_players[i].slot = i + 1;
        m_players[i].team = TEAM_RED;
        m_players[i].data.alive = true;
        m_players[i].data.hp = charBaseHp(shuffled[i]);
        m_players[i].data.maxHp = m_players[i].data.hp;
        m_redSlots[i] = i + 1;  // 全局ID
    }
    for (int i = 0; i < 5; i++) {
        int gi = i + 6;
        m_players[gi-1].data.id = gi;
        m_players[gi-1].data.identity = ID_FP;  // 蓝队=反猪（敌对阵营）
        m_players[gi-1].data.character = shuffled[i+5];
        m_players[gi-1].slot = i + 1;
        m_players[gi-1].team = TEAM_BLUE;
        m_players[gi-1].data.alive = true;
        m_players[gi-1].data.hp = charBaseHp(shuffled[i+5]);
        m_players[gi-1].data.maxHp = m_players[gi-1].data.hp;
        m_blueSlots[i] = gi;
    }

    // 3. 同步到内部引擎
    syncToEngine();

    // 4. 随机先后手
    m_redFirst = (rand() % 2 == 0);
    m_round = 1;
    m_gameOver = false;
    buildTurnOrder();
}
```

- [ ] 编译验证

---

### 任务 3：team_battle.cpp — 回合与距离

**回合顺序** (`buildTurnOrder`)：按红1→蓝1→红2→蓝2...交替排列，只放入存活角色

```cpp
void TeamBattleEngine::buildTurnOrder() {
    m_turnOrder.clear();
    for (int slot = 1; slot <= 5; slot++) {
        int redId = m_redSlots[slot-1];
        int blueId = m_blueSlots[slot-1];
        if (m_redFirst) {
            if (redId > 0 && m_players[redId-1].data.alive)
                m_turnOrder.push_back(redId);
            if (blueId > 0 && m_players[blueId-1].data.alive)
                m_turnOrder.push_back(blueId);
        } else {
            if (blueId > 0 && m_players[blueId-1].data.alive)
                m_turnOrder.push_back(blueId);
            if (redId > 0 && m_players[redId-1].data.alive)
                m_turnOrder.push_back(redId);
        }
    }
    m_turnIdx = 0;
}
```

**距离** (`teamDistance`)：环形差值 + 1

```cpp
int TeamBattleEngine::teamDistance(int aId, int bId) const {
    if (aId == bId) return 0;
    const TeamPlayer& a = m_players[aId-1];
    const TeamPlayer& b = m_players[bId-1];

    // 同阵营 → 距离 1（队友紧挨着）
    if (a.team == b.team) return 1;

    // 跨阵营 → 环形站位差 + 1
    int diff = abs(a.slot - b.slot);          // 顺时针差
    int wrap = 5 - diff;                      // 逆时针差
    return (diff < wrap ? diff : wrap) + 1;
}
```

**死亡递补** (`applyDeathReplace`)：

```cpp
void TeamBattleEngine::applyDeathReplace(int globalId) {
    const TeamPlayer& dead = m_players[globalId-1];
    auto& slots = (dead.team == TEAM_RED) ? m_redSlots : m_blueSlots;

    // 标记空位
    for (int i = 0; i < 5; i++)
        if (slots[i] == globalId) slots[i] = 0;

    // 递补：后一个存活角色往前填
    for (int i = 0; i < 4; i++) {
        if (slots[i] == 0 && slots[i+1] != 0) {
            int moverId = slots[i+1];
            slots[i] = moverId;
            slots[i+1] = 0;
            m_players[moverId-1].slot = i + 1;
        }
    }
}
```

- [ ] 编译验证

---

### 任务 4：team_battle.cpp — step() 主循环

`step()` 内部委托给 `m_engine` 做单步操作，但外层由 `TeamBattleEngine` 控制回合切换：

```cpp
ActionInfo TeamBattleEngine::step() {
    if (m_gameOver) return {};

    // 检查胜负
    int redAlive = 0, blueAlive = 0;
    for (int i = 0; i < 10; i++) {
        if (m_players[i].data.alive) {
            if (m_players[i].team == TEAM_RED) redAlive++;
            else blueAlive++;
        }
    }
    if (redAlive == 0) { m_gameOver = true; m_winner = TEAM_BLUE; return {ActionInfo::DIE, 0, 0, 0, "蓝队胜利！"}; }
    if (blueAlive == 0) { m_gameOver = true; m_winner = TEAM_RED; return {ActionInfo::DIE, 0, 0, 0, "红队胜利！"}; }
    if (m_round > 20) {
        if (redAlive > blueAlive) { m_gameOver = true; m_winner = TEAM_RED; return {ActionInfo::DIE, 0, 0, 0, "红队胜利（人数优势）！"}; }
        if (blueAlive > redAlive) { m_gameOver = true; m_winner = TEAM_BLUE; return {ActionInfo::DIE, 0, 0, 0, "蓝队胜利（人数优势）！"}; }
        // 总 HP 判定
        int redHp = 0, blueHp = 0;
        for (int i = 0; i < 10; i++) if (m_players[i].data.alive) {
            if (m_players[i].team == TEAM_RED) redHp += m_players[i].data.hp;
            else blueHp += m_players[i].data.hp;
        }
        if (redHp > blueHp) { m_gameOver = true; m_winner = TEAM_RED; return {ActionInfo::DIE, 0, 0, 0, "红队胜利（HP优势）！"}; }
        if (blueHp > redHp) { m_gameOver = true; m_winner = TEAM_BLUE; return {ActionInfo::DIE, 0, 0, 0, "蓝队胜利（HP优势）！"}; }
        m_gameOver = true;
        m_winner = (rand() % 2) ? TEAM_RED : TEAM_BLUE;
        return {ActionInfo::DIE, 0, 0, 0, "平局随机判定！"};
    }

    // 回合队列为空则重新构建
    if (m_turnIdx >= m_turnOrder.size()) {
        m_round++;
        buildTurnOrder();
        if (m_turnOrder.empty()) {
            m_gameOver = true; m_winner = TEAM_RED;
            return {ActionInfo::DIE, 0, 0, 0, "双方全灭"}; 
        }
    }

    // 获取当前应行动的玩家
    m_currentGlobalId = m_turnOrder[m_turnIdx];

    // 委托给内部引擎执行一步
    syncToEngine();  // 确保引擎状态最新
    m_engine.setCurrentPlayer(m_currentGlobalId);  // 需要加到 GameEngine
    ActionInfo ai = m_engine.stepOneAction();  // 从 step() 中提取单步

    // 检查该玩家回合是否结束
    if (ai.type == ActionInfo::TURN_END) {
        m_turnIdx++;
        syncFromEngine();  // 拉回状态

        // 检查死亡，执行递补
        for (int i = 0; i < 10; i++) {
            if (!m_players[i].data.alive && m_players[i].slot > 0) {
                applyDeathReplace(i + 1);
            }
        }
    } else {
        syncFromEngine();
    }

    return ai;
}
```

由于 GameEngine::step() 是完整回合循环，需要把 GameEngine 内部拆出 `stepOneAction()` 或让 TeamBattleEngine 能够控制回合粒度。具体做法：

**方案**：在 `game_engine.h` 中把 `step()` 改为 virtual，或者新增一个 `stepOneAction()` public 方法，内部调用原 step() 逻辑但每步返回（不自动循环到下一回合）。同时把 `m_currentPlayer` 改为 protected 或加 setter。

**对 game_engine.h 的最小改动**：
```cpp
// 新增 public:
void setCurrentPlayer(int id) { m_currentPlayer = id; }

// 新增 public（从原 step() 提取）:
ActionInfo stepAtomic(); // 返回单步操作，不自动切换回合
```

- [ ] 编译验证

---

### 任务 5：game_engine.h — 暴露必要接口

**文件：** 修改 `D:\woRk\PigCountryKill\game_engine.h`

需要暴露给 TeamBattleEngine 的：
1. `void setCurrentPlayer(int id)` — 设置当前行动玩家
2. `void forcePhase(Phase p)` — 重置阶段
3. Player 可写访问 — 从 engine 外部修改 HP、身份标记等
4. `stepAtomic()` — 执行单步返回，不自动切到下一回合

```cpp
// 在 public 区添加：
void setCurrentPlayer(int id) { m_currentPlayer = id; }
void setPhase(Phase p) { m_phase = p; m_drawCount = 0; m_handIdx = 0; }
Player& playerRef(int i) { return m_players[i-1]; }  // 可写访问

// stepAtomic(): 把原 step() 逻辑复制一份，去掉回合切换部分
// 只在 PHASE_END 返回 TURN_END，让外层 TeamBattleEngine 控制
```

`stepAtomic()` 只需提取原 `step()` 的 PHASE_START/DRAW/PLAY 逻辑，在 PHASE_END 处返回 `TURN_END` 而不自动 `nextAlive()`。

- [ ] 编译验证

---

### 任务 6：team_battle.cpp — sync 和 stepAtomic 对接

**syncToEngine()**：把 TeamBattleEngine 的 10 个 Player 状态写回 GameEngine 的 m_players。覆盖现有玩家列表。

**syncFromEngine()**：反向拉取。

```cpp
void TeamBattleEngine::syncToEngine() {
    // 直接操作 m_engine 的玩家列表
    for (int i = 0; i < 10; i++) {
        Player& ep = m_engine.playerRef(i + 1);
        ep = m_players[i].data;  // 整结构体拷贝
    }
}

void TeamBattleEngine::syncFromEngine() {
    for (int i = 0; i < 10; i++) {
        m_players[i].data = m_engine.player(i + 1);
        // slot 和 team 不变
    }
}
```

`step()` 调用 `m_engine.stepAtomic()` 而非 `m_engine.step()`，由 TeamBattleEngine 控制回合切换。

- [ ] 编译验证

---

### 任务 7：UI 集成 — 队伍色环

**文件：** 修改 `D:\woRk\PigCountryKill\ui_render.cpp` `drawPlayer()`

在绘制玩家圆环时，外环颜色根据队伍显示：
- 红队：外环偏暖（用 COLOR_LORD 色系 `#e94560`）
- 蓝队：外环偏冷（用 COLOR_REBEL 色系 `#0f3460`）

```cpp
// drawPlayer() 外环部分添加队伍判断
Color teamCol = idCol;
if (g_app->mode == MODE_TEAM_BATTLE) {
    Team t = g_app->teamBattle.playerTeam(idx);
    teamCol = (t == TEAM_RED) ? AppState::COL_LORD : AppState::COL_REBEL;
}
// 用 teamCol 替代 idCol 绘制外环
```

**文件：** 修改 `D:\woRk\PigCountryKill\app_state.h`

```cpp
enum GameMode { MODE_CLASSIC, MODE_TEAM_BATTLE };
// 在 AppState 中添加：
GameMode mode = MODE_CLASSIC;
TeamBattleEngine teamBattle;
```

**文件：** 修改 `D:\woRk\PigCountryKill\ui_window.cpp`

在工具栏添加"斗猪猪"按钮（或用快捷键切换），切换 `g_app->mode`。在 `WM_PAINT` 里根据 mode 选择调用 `teamBattle.step()` 还是 `engine.step()`。

- [ ] 编译验证

---

### 任务 8：编译脚本 + 最终验证

**文件：** 修改 `D:\woRk\PigCountryKill\build_mingw.bat`

编译列表加 `team_battle.cpp`。

**验证：**
```bash
export PATH="/c/msys64/mingw64/bin:$PATH"
cd D:/woRk/PigCountryKill
g++ -O2 -std=c++17 -fexec-charset=UTF-8 -finput-charset=UTF-8 \
  main.cpp game_engine.cpp ai_engine.cpp ui_render.cpp ui_window.cpp \
  characters.cpp team_battle.cpp \
  -lgdiplus -lcomctl32 -mwindows -municode -static \
  -o PigCountryKill_v1.7.exe
```

运行后检查：
- 10 个角色分两队显示在桌面上
- 红蓝交替行动
- 伤害/死亡/技能正常触发
- 战斗正常结束并显示胜利方
