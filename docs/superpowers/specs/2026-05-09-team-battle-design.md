# 5v5 自动战斗模拟器 设计规格

**日期**: 2026-05-09  
**版本**: v1.7 子项目 1/6  
**范围**: 无 UI 变更的 TeamBattleEngine + 现有 UI 复用  

---

## 1. 架构

- 新增 `team_battle.h` / `team_battle.cpp`，`TeamBattleEngine` 类
- 复用 `Player`、`CardDef`、`cards.h`、`characters.h`、`AIBrain`
- **不修改** `GameEngine`、`ai_engine`、`ui_render`、`ui_window`
- UI 层仅加模式切换判断，同一个 `drawFrame()` 渲染 10 人

## 2. 站位与对位

```
初始对位:
红1↔蓝1  红2↔蓝2  红3↔蓝3  红4↔蓝4  红5↔蓝5

环形站位(5个):
   位1
  /   \
位5   位2
 |     |
位4 - 位3
```

**距离计算**：距离 = min(顺时针步数, 逆时针步数) + 1
- 同阵营互打：距离=1
- 对位：距离=1
- 错一位：距离=2
- 错两位：距离=3

**死亡递补**：小号位优先补位，保持队形紧凑。例：红2死 → 原红3递补为红2，红4→红3，红5→红4。

## 3. 回合流程

- 随机决定红队或蓝队先手
- 红1→蓝1→红2→蓝2→... 交替行动
- 每轮 = 双方各存活角色行动一次
- 超过 20 轮未分胜负：存活人数多者胜 → 总剩余 HP 高者胜 → 随机

## 4. TeamBattleEngine API

```cpp
// 初始化
void initBattle(const PigCharacter chars[10]);

// 每步原子操作，复用 ActionInfo（UI 层无缝对接）
ActionInfo step();
bool isGameOver() const;
int  currentPlayer() const;    // 1-10
int  roundNumber() const;      // 1-20
Team winner() const;           // RED / BLUE / DRAW

// 队伍查询
Team playerTeam(int id) const;
```

- 内部复用 AIBrain 做每步决策
- 牌堆、手牌、装备、技能等全部沿用现有机制
- 角色技能通过 `onTurnStart/onDrawPhase/onTargeting/...` 钩子自动触发

## 5. UI 集成

- 现有 `drawFrame()` 不做改动
- `drawPlayer()` 加队伍色环：红队偏暖（#e94560 色系），蓝队偏冷（#0f3460 色系）
- 桌面圆形排列：红队坐上半弧，蓝队坐下半弧
- 其余 UI（动画、日志、详情面板）全部复用

## 6. 非目标

- 不涉及押注、AI 赌徒、币系统
- 不涉及文字直播、趣味战报
- 不涉及新 UI 界面
