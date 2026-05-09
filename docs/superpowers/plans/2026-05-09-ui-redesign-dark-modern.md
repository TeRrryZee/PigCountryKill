# UI 重设计：暗夜极简风格 实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务实现此计划。步骤使用复选框（`- [ ]`）语法来跟踪进度。

**目标：** 将猪国杀桌面版 UI 从暗绿色朴素界面升级为暗夜极简风格（暗蓝黑底色 + 霓虹功能色 + 发光效果）

**架构：** 保持经典环形桌面布局，修改 3 个文件——`app_state.h`（颜色常量）、`ui_render.cpp`（9 个 draw 函数 + 新增 drawToolbar）、`ui_window.cpp`（工具栏从 Win32 控件改为自绘）

**技术栈：** C++17, Win32 API, GDI+, MinGW g++ (static linking)

---

### 任务 1：更新颜色常量 (app_state.h)

**文件：**
- 修改：`app_state.h:69-83`

- [ ] **步骤 1：替换全部颜色常量**

将 `app_state.h` 中第 69-83 行的颜色常量块替换为：

```cpp
    // 颜色 — 暗夜极简
    // 背景层次
    inline static const Color COL_BG       = Color(13,  17,  23);   // #0d1117 base
    inline static const Color COL_TABLE    = Color(22,  27,  34);   // #161b22 surface
    inline static const Color COL_ELEVATED = Color(33,  38,  45);   // #21262d elevated
    inline static const Color COL_BORDER   = Color(48,  54,  61);   // #30363d border
    inline static const Color COL_BORDER_HI= Color(72,  79,  88);   // #484f58 border-high
    // 文字
    inline static const Color COL_TEXT_PRIMARY   = Color(240, 246, 252); // #f0f6fc
    inline static const Color COL_TEXT_SECONDARY = Color(201, 209, 217); // #c9d1d9
    inline static const Color COL_TEXT_MUTED     = Color(139, 148, 158); // #8b949e
    // 功能色 — 霓虹
    inline static const Color COL_LORD    = Color(233, 69,  96);   // #e94560 主公/伤害
    inline static const Color COL_LOYAL   = Color(22,  199, 154);  // #16c79a 忠臣/治疗
    inline static const Color COL_REBEL   = Color(15,  52,  96);   // #0f3460 反贼
    inline static const Color COL_SPY     = Color(233, 168, 32);   // #e9a820 内奸
    inline static const Color COL_TRICK   = Color(83,  52,  131);  // #533483 锦囊
    // 兼容旧引用
    inline static const Color COL_RIM     = COL_BORDER;
    inline static const Color COL_WHITE   = COL_TEXT_PRIMARY;
    inline static const Color COL_RED     = COL_LORD;
    inline static const Color COL_GREEN   = COL_LOYAL;
    inline static const Color COL_BLUE    = COL_REBEL;
    inline static const Color COL_YELLOW  = COL_SPY;
    inline static const Color COL_ORANGE  = Color(255, 150, 50);
    inline static const Color COL_PURPLE  = COL_TRICK;
    inline static const Color COL_GRAY    = COL_TEXT_MUTED;
    inline static const Color COL_DARK    = Color(48,  54,  61);
    // 原 COL_LOG_BG 删除，各 draw 函数内联使用
```

- [ ] **步骤 2：更新 `idColor()` 函数**

将 `app_state.h:95-103` 中的 `idColor()` 替换为使用新常量：

```cpp
inline Color idColor(Identity id) {
    switch (id) {
        case ID_MP: return AppState::COL_LORD;
        case ID_ZP: return AppState::COL_LOYAL;
        case ID_FP: return AppState::COL_REBEL;
        case ID_NJ: return AppState::COL_SPY;
    }
    return AppState::COL_TEXT_MUTED;
}
```

- [ ] **步骤 3：更新版本号**

```cpp
constexpr const char* APP_VERSION = "v1.5";
```

- [ ] **步骤 4：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功，无错误（此时运行还是旧 UI 配色但新常量已就位）

---

### 任务 2：重写背景绘制 (drawBackground)

**文件：**
- 修改：`ui_render.cpp:33-45`

- [ ] **步骤 1：替换 `drawBackground()`**

```cpp
static void drawBackground(Graphics& g, int w, int h) {
    // 底层画布
    SolidBrush bgBrush(AppState::COL_BG);
    g.FillRectangle(&bgBrush, 0, 0, w, h);

    // 桌面椭圆 — surface 色
    SolidBrush tableBrush(AppState::COL_TABLE);
    Pen rimPen(AppState::COL_BORDER, 2.0f);
    double R = g_app->radius;
    double cx = g_app->cx, cy = g_app->cy;
    g.FillEllipse(&tableBrush, (REAL)(cx - R * 1.05), (REAL)(cy - R * 1.05),
                  (REAL)(R * 2.1), (REAL)(R * 2.1));
    g.DrawEllipse(&rimPen, (REAL)(cx - R * 1.05), (REAL)(cy - R * 1.05),
                  (REAL)(R * 2.1), (REAL)(R * 2.1));
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 3：重写玩家圆环 (drawPlayer)

**文件：**
- 修改：`ui_render.cpp:47-116`

- [ ] **步骤 1：替换 `drawPlayer()`**

```cpp
static void drawPlayer(Graphics& g, int idx) {
    const Player& pl = g_app->engine.player(idx);
    PointF c = playerPosF(idx);
    Color idCol = idColor(pl.identity);
    double pR = g_app->playerR;
    int curP = g_app->engine.currentPlayer();

    REAL outerR = (REAL)(pR * 1.12);
    REAL innerR = (REAL)(pR * 0.80);

    // 外环 — surface 底色
    {
        SolidBrush outerBr(AppState::COL_TABLE);
        Pen outerPen(AppState::COL_BORDER, (REAL)(pR * 0.06));
        g.FillEllipse(&outerBr, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);
        g.DrawEllipse(&outerPen, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);
    }

    // 当前回合呼吸光环
    if (curP == idx && pl.alive) {
        GraphicsState state = g.Save();
        // 半透明发光光晕
        SolidBrush glowBr(Color(40, idCol.GetR(), idCol.GetG(), idCol.GetB()));
        g.FillEllipse(&glowBr, c.X - outerR - 4, c.Y - outerR - 4,
                      (outerR + 4) * 2, (outerR + 4) * 2);
        Pen glowPen(Color(80, idCol.GetR(), idCol.GetG(), idCol.GetB()), 1.8f);
        g.DrawEllipse(&glowPen, c.X - outerR - 4, c.Y - outerR - 4,
                      (outerR + 4) * 2, (outerR + 4) * 2);
        g.Restore(state);
    }

    if (!pl.alive) {
        // 阵亡 — 暗灰色调
        SolidBrush deadOuter(AppState::COL_ELEVATED);
        g.FillEllipse(&deadOuter, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);
        Pen deadBorder(Color(100, 72, 79, 88), (REAL)(pR * 0.06));
        g.DrawEllipse(&deadBorder, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);

        SolidBrush deadInner(Color(130, 48, 54, 61));
        g.FillEllipse(&deadInner, c.X - innerR, c.Y - innerR, innerR * 2, innerR * 2);

        // X 标记
        Pen crossPen(Color(160, 233, 69, 96), 2.5f);
        REAL rr = innerR * 0.6f;
        g.DrawLine(&crossPen, c.X - rr, c.Y - rr, c.X + rr, c.Y + rr);
        g.DrawLine(&crossPen, c.X + rr, c.Y - rr, c.X - rr, c.Y + rr);
    } else {
        // 内圆 — 身份色渐变（用双色叠加模拟）
        SolidBrush innerBr(Color(
            (BYTE)(std::min)(255, idCol.GetR() + 30),
            (BYTE)(std::min)(255, idCol.GetG() + 30),
            (BYTE)(std::min)(255, idCol.GetB() + 30)));
        g.FillEllipse(&innerBr, c.X - innerR, c.Y - innerR, innerR * 2, innerR * 2);

        // 内圆边框（稍亮）
        Pen innerPen(Color(
            (BYTE)(std::min)(255, idCol.GetR() + 60),
            (BYTE)(std::min)(255, idCol.GetG() + 60),
            (BYTE)(std::min)(255, idCol.GetB() + 60)), 2.0f);
        g.DrawEllipse(&innerPen, c.X - innerR, c.Y - innerR, innerR * 2, innerR * 2);
    }

    // 数字
    Font f(L"Microsoft YaHei", (int)(pR * 0.42), FontStyleBold);
    SolidBrush numBr(pl.alive ? AppState::COL_TEXT_PRIMARY : AppState::COL_TEXT_MUTED);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    WCHAR buf[4]; wsprintfW(buf, L"%d", pl.id);
    g.DrawString(buf, -1, &f, RectF(c.X - innerR, c.Y - innerR, innerR * 2, innerR * 2), &sf, &numBr);

    // 身份标签
    Font f2(L"Microsoft YaHei", (int)(pR * 0.30), FontStyleBold);
    SolidBrush idBr(pl.alive ? idCol : AppState::COL_TEXT_MUTED);
    const char* idName = identityName(pl.identity);
    WCHAR wIdName[16]; MultiByteToWideChar(CP_UTF8, 0, idName, -1, wIdName, 16);
    g.DrawString(wIdName, -1, &f2, RectF(c.X - 40, c.Y - outerR - 20, 80, 18), &sf, &idBr);

    // HP 条（仅活着的玩家）
    if (pl.alive) {
        REAL hpBarW = (REAL)(pR * 1.5f), hpBarH = (REAL)(pR * 0.20f);
        REAL hpbx = c.X - hpBarW / 2, hpby = c.Y + outerR + 4;
        SolidBrush hpbarBg(AppState::COL_ELEVATED);
        g.FillRectangle(&hpbarBg, hpbx, hpby, hpBarW, hpBarH);
        double hpR = (double)pl.hp / pl.maxHp;
        Color hpc = hpR > 0.5 ? AppState::COL_LOYAL : (hpR > 0.25 ? AppState::COL_SPY : AppState::COL_LORD);
        SolidBrush hpBr2(hpc);
        g.FillRectangle(&hpBr2, hpbx, hpby, (REAL)(hpBarW * hpR), hpBarH);
        Pen hpFrame2(AppState::COL_BORDER, 0.5f);
        g.DrawRectangle(&hpFrame2, hpbx, hpby, hpBarW, hpBarH);
        Font hpf(L"Microsoft YaHei", (int)(hpBarH * 0.85), FontStyleBold);
        SolidBrush hptBr(AppState::COL_TEXT_PRIMARY);
        WCHAR hpBuf[16]; wsprintfW(hpBuf, L"%d/%d", pl.hp, pl.maxHp);
        g.DrawString(hpBuf, -1, &hpf, RectF(hpbx, hpby, hpBarW, hpBarH), &sf, &hptBr);
    }
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 4：重写手牌绘制 (drawHandCards)

**文件：**
- 修改：`ui_render.cpp:118-188`

- [ ] **步骤 1：替换 `drawHandCards()`**

```cpp
static void drawHandCards(Graphics& g, int idx, int viewH) {
    const Player& pl = g_app->engine.player(idx);
    if (!pl.alive || pl.hand.empty()) return;

    PointF c = playerPosF(idx);
    double pR = g_app->playerR;
    double cx = g_app->cx, cy = g_app->cy;
    REAL dx = c.X - (REAL)cx, dy = c.Y - (REAL)cy;
    REAL dist = sqrt(dx * dx + dy * dy);
    if (dist < 1.0f) return;
    REAL ux = dx / dist, uy = dy / dist;
    REAL tx = -uy, ty = ux;

    const REAL MC_W = (REAL)(pR * 0.57), MC_H = (REAL)(pR * 0.76), MC_GAP = 3.0f;
    const int MAX_SHOW = 7;
    int n = (int)pl.hand.size();
    int showN = (std::min)(n, MAX_SHOW);
    REAL totalW = showN * MC_W + (showN - 1) * MC_GAP;

    REAL offset = (REAL)(pR + MC_H / 2 + 20);
    REAL rowCX = c.X + ux * offset;
    REAL rowCY = c.Y + uy * offset;

    if (rowCY < MC_H + 50) {
        offset = (REAL)(pR + MC_H / 2 + 10);
        rowCX = c.X + ux * offset;
        rowCY = c.Y + uy * offset;
        if (rowCY < MC_H + 40) {
            rowCX = c.X; rowCY = c.Y + (REAL)pR + MC_H + 8;
        }
    }
    if (rowCY > viewH - 60) {
        rowCY = viewH - 60;
    }

    REAL startX = rowCX - tx * totalW / 2;
    REAL startY = rowCY - ty * totalW / 2;

    Font mcFont(L"Microsoft YaHei", 9, FontStyleBold);
    StringFormat mcSf; mcSf.SetAlignment(StringAlignmentCenter); mcSf.SetLineAlignment(StringAlignmentCenter);

    for (int i = 0; i < showN; i++) {
        unsigned char card = pl.hand[i];
        CardColor cc = cardColor(card);

        REAL mcCX = startX + tx * (i * (MC_W + MC_GAP) + MC_W / 2);
        REAL mcCY = startY + ty * (i * (MC_W + MC_GAP) + MC_W / 2);
        REAL mcx = mcCX - MC_W / 2, mcy = mcCY - MC_H / 2;

        // 卡片本体 — 圆角 5px（GDI+ 无直接圆角矩形，用 FillRectangle + DrawRectangle 近似）
        Color cardCol(cc.r, cc.g, cc.b);
        SolidBrush mcBg(cardCol);
        g.FillRectangle(&mcBg, mcx, mcy, MC_W, MC_H);

        // 顶部高亮条（模拟渐变）
        Color topCol((BYTE)(std::min)(255, cc.r + 40), (BYTE)(std::min)(255, cc.g + 40),
                     (BYTE)(std::min)(255, cc.b + 40));
        SolidBrush topBr(topCol);
        g.FillRectangle(&topBr, mcx, mcy, MC_W, MC_H * 0.3f);

        // 边框 — 半透白
        Pen mcPen(Color(28, 255, 255, 255), 0.8f);
        g.DrawRectangle(&mcPen, mcx, mcy, MC_W, MC_H);

        // 花色 + 短名
        SolidBrush mcText(AppState::COL_TEXT_PRIMARY);
        Font suitF(L"Microsoft YaHei", 7, FontStyleBold);
        g.DrawString(suitSymbol(cardSuit(card)), -1, &suitF,
                     RectF(mcx + 1, mcy, MC_W - 2, 12), &mcSf, &mcText);
        g.DrawString(cardShortWchar(card), -1, &mcFont,
                     RectF(mcx, mcy + 10, MC_W, MC_H - 10), &mcSf, &mcText);
    }

    // 数量标记
    Font cntFont(L"Microsoft YaHei", 10, FontStyleBold);
    SolidBrush cntBr(AppState::COL_TEXT_SECONDARY);
    WCHAR cntBuf[16]; wsprintfW(cntBuf, L"×%d", n);
    REAL cntX = startX + tx * (showN * (MC_W + MC_GAP));
    REAL cntY = startY + ty * (showN * (MC_W + MC_GAP));
    StringFormat cntSf; cntSf.SetAlignment(StringAlignmentCenter); cntSf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(cntBuf, -1, &cntFont,
                 RectF(cntX - 12, cntY - MC_H / 2, 28, MC_H), &cntSf, &cntBr);
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 5：更新箭头动画 (drawArrows)

**文件：**
- 修改：`ui_render.cpp:190-243`

此项改动最小——主要是箭头中段标签的配色适配新暗色背景。

- [ ] **步骤 1：替换 `drawArrows()` 中标签背景色**

将第 232-236 行的标签背景改为：

```cpp
        // 标签背景 — 暗色面板
        Color labelBg((BYTE)(colA.GetR() * 60 / 255), (BYTE)(colA.GetG() * 60 / 255),
                      (BYTE)(colA.GetB() * 60 / 255));
        SolidBrush cardBr(labelBg);
        REAL labelW = 72.0f, labelH = 22.0f;
        g.FillRectangle(&cardBr, mid.X - labelW / 2, mid.Y - labelH / 2, labelW, labelH);
        Pen labelPen(AppState::COL_BORDER, 0.8f);
        g.DrawRectangle(&labelPen, mid.X - labelW / 2, mid.Y - labelH / 2, labelW, labelH);
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 6：重写中央卡牌 (drawCenterCards) — 发光高亮，无阴影

**文件：**
- 修改：`ui_render.cpp:246-294`

- [ ] **步骤 1：替换 `drawCenterCards()`**

```cpp
static void drawCenterCards(Graphics& g) {
    ULONGLONG now = nowMs();
    double cx = g_app->cx, cy = g_app->cy;

    for (size_t i = 0; i < g_app->cards.size(); i++) {
        const auto& cc = g_app->cards[i];
        double elapsed = (double)(now - cc.birth);
        double alpha = 1.0;
        if (elapsed < 150) alpha = elapsed / 150.0;
        else if (elapsed > cc.lifeMs - 300)
            alpha = (std::max)(0.0, (cc.lifeMs - elapsed) / 300.0);

        REAL ox = (REAL)(cx - CARD_W / 2 + i * 6);
        REAL oy = (REAL)(cy - CARD_H / 2 - i * 4);

        Color col = gdiCardColor(cc.card);
        BYTE a = (BYTE)(alpha * 255);

        // 外层光晕 — radial 效果用半透明大椭圆模拟
        Color glowCol((BYTE)(a / 4), col.GetR(), col.GetG(), col.GetB());
        SolidBrush glowBr(glowCol);
        g.FillRectangle(&glowBr, ox - 8, oy - 8, (REAL)CARD_W + 16, (REAL)CARD_H + 16);

        // 卡片主体
        Color colA((BYTE)(std::min)(255, (int)col.GetR() + 20),
                   (BYTE)(std::min)(255, (int)col.GetG() + 20),
                   (BYTE)(std::min)(255, (int)col.GetB() + 20));
        SolidBrush cardBg(colA);
        g.FillRectangle(&cardBg, ox, oy, (REAL)CARD_W, (REAL)CARD_H);

        // 边框 — 半透白
        Pen cardPen(Color(a, 255, 255, 255), 1.2f);
        g.DrawRectangle(&cardPen, ox, oy, (REAL)CARD_W, (REAL)CARD_H);

        // 内边框装饰
        Pen innerPen(Color((BYTE)(a / 5), 255, 255, 255), 0.6f);
        g.DrawRectangle(&innerPen, ox + 4, oy + 4, (REAL)CARD_W - 8, (REAL)CARD_H - 8);

        // 卡名
        Font f1(L"Microsoft YaHei", 20, FontStyleBold);
        SolidBrush wBr(Color(a, 255, 255, 255));
        const char* cn = cardName(cc.card);
        WCHAR wcn[16]; MultiByteToWideChar(CP_UTF8, 0, cn, -1, wcn, 16);
        StringFormat csf; csf.SetAlignment(StringAlignmentCenter); csf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(wcn, -1, &f1, RectF(ox, oy + 4, (REAL)CARD_W, (REAL)CARD_H - 8), &csf, &wBr);

        // 角标
        Font f3(L"Microsoft YaHei", 9, FontStyleBold);
        WCHAR corner[8];
        int rk = cardRank(cc.card);
        const wchar_t* rankStr;
        wchar_t rbuf[4];
        if (rk == 1) rankStr = L"A";
        else if (rk == 11) rankStr = L"J";
        else if (rk == 12) rankStr = L"Q";
        else if (rk == 13) rankStr = L"K";
        else { wsprintfW(rbuf, L"%d", rk); rankStr = rbuf; }
        wsprintfW(corner, L"%s%s", suitSymbol(cardSuit(cc.card)), rankStr);
        SolidBrush cornerBr(Color(a, 255, 255, 255));
        g.DrawString(corner, -1, &f3, RectF(ox + 3, oy + (REAL)CARD_H - 16, (REAL)CARD_W - 6, 12), nullptr, &cornerBr);
    }
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 7：重写日志面板 (drawLogPanel)

**文件：**
- 修改：`ui_render.cpp:296-361`

- [ ] **步骤 1：替换 `drawLogPanel()`**

```cpp
static void drawLogPanel(Graphics& g, int w, int h) {
    REAL lx = (REAL)(w * 0.76);
    REAL ly = 10.0f;
    REAL lw = (REAL)(w - lx - 8);
    REAL lh = (REAL)(h - 50);

    // 面板背景
    SolidBrush panelBg(AppState::COL_TABLE);
    g.FillRectangle(&panelBg, lx, ly, lw, lh);
    Pen panelPen(AppState::COL_BORDER, 1.0f);
    g.DrawRectangle(&panelPen, lx, ly, lw, lh);

    // 标题栏
    SolidBrush titleBg(AppState::COL_ELEVATED);
    g.FillRectangle(&titleBg, lx, ly, lw, 26.0f);
    Pen titleSep(AppState::COL_BORDER, 0.8f);
    g.DrawLine(&titleSep, lx, ly + 26, lx + lw, ly + 26);

    Font titleFont(L"Microsoft YaHei", 13, FontStyleBold);
    SolidBrush titleBr(AppState::COL_TEXT_SECONDARY);
    StringFormat titleSf; titleSf.SetAlignment(StringAlignmentCenter); titleSf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"游戏日志", -1, &titleFont, RectF(lx, ly, lw, 26), &titleSf, &titleBr);

    // 日志条目
    Font logFont(L"Microsoft YaHei", 12);
    StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
    const auto& log = g_app->engine.recentLog();
    int maxLines = (int)((lh - 36) / 20);
    int start = (std::max)(0, (int)log.size() - maxLines);

    for (int i = start; i < (int)log.size(); i++) {
        REAL lineY = ly + 30 + (i - start) * 20;
        if (lineY > ly + lh - 6) break;

        const std::string& s = log[i];
        Color col = AppState::COL_TEXT_MUTED;

        // 颜色映射 — 使用新霓虹色
        if (s.find("摸") != std::string::npos || s.find("自救") != std::string::npos)
            col = AppState::COL_LOYAL;
        else if (s.find("使用桃") != std::string::npos || s.find("桃园") != std::string::npos || s.find("回复") != std::string::npos)
            col = AppState::COL_LOYAL;
        else if (s.find("伤害") != std::string::npos || s.find("阵亡") != std::string::npos)
            col = Color(248, 81, 73);  // 亮红色
        else if (s.find("使用杀") != std::string::npos || s.find("决斗") != std::string::npos)
            col = AppState::COL_SPY;
        else if (s.find("无懈") != std::string::npos)
            col = Color(188, 140, 255);
        else if (s.find("南蛮") != std::string::npos || s.find("万箭") != std::string::npos)
            col = Color(255, 140, 60);
        else if (s.find("过河拆桥") != std::string::npos || s.find("拆掉") != std::string::npos)
            col = Color(100, 160, 220);
        else if (s.find("顺手牵羊") != std::string::npos || s.find("顺走") != std::string::npos)
            col = Color(80, 210, 160);
        else if (s.find("无中生有") != std::string::npos)
            col = Color(100, 180, 240);
        else if (s.find("借刀") != std::string::npos)
            col = Color(220, 120, 100);
        else if (s.find("乐不思蜀") != std::string::npos || s.find("闪电") != std::string::npos)
            col = AppState::COL_TRICK;
        else if (s.find("判定") != std::string::npos)
            col = Color(180, 160, 100);
        else if (s.find("装备") != std::string::npos || s.find("武器") != std::string::npos)
            col = Color(80, 200, 240);
        else if (s.find("八卦阵") != std::string::npos)
            col = Color(200, 180, 60);
        else if (s.find("坐骑") != std::string::npos)
            col = Color(160, 200, 80);
        else if (s.find("回合") != std::string::npos)
            col = AppState::COL_TEXT_PRIMARY;

        SolidBrush lineBr(col);
        WCHAR wline[256];
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, wline, 256);
        g.DrawString(wline, -1, &logFont, RectF(lx + 6, lineY, lw - 12, 19), &sf, &lineBr);
    }

    // 底部渐变淡出
    if (log.size() > (size_t)maxLines) {
        Color fadeTop(0, 22, 27, 34);
        Color fadeBot(40, 22, 27, 34);
        REAL fadeY = ly + lh - 18;
        SolidBrush fadeBr(fadeBot);
        g.FillRectangle(&fadeBr, lx + 1, fadeY, lw - 2, 18);
    }
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 8：重写牌堆绘制 (drawCardPile)

**文件：**
- 修改：`ui_render.cpp:363-424`

- [ ] **步骤 1：替换 `drawCardPile()`**

```cpp
static void drawCardPile(Graphics& g, int /*viewH*/) {
    REAL px = 12.0f, py = 8.0f;
    REAL pw = 54.0f, ph = 72.0f;

    Font f(L"Microsoft YaHei", 11, FontStyleBold);
    SolidBrush labelBr(AppState::COL_TEXT_MUTED);

    // 弃牌堆
    g.DrawString(L"弃牌堆", -1, &f, RectF(px, py, 60, 16), nullptr, &labelBr);
    py += 16;
    int dsz = g_app->engine.discardPileSize();
    for (int i = 0; i < 2 && dsz > 0; i++) {
        SolidBrush pileBr(i == 0 ? AppState::COL_ELEVATED : AppState::COL_TABLE);
        Pen pilePen(AppState::COL_BORDER, 1.0f);
        g.FillRectangle(&pileBr, px + i * 2, py - i * 2, pw, ph);
        g.DrawRectangle(&pilePen, px + i * 2, py - i * 2, pw, ph);
    }
    WCHAR dbuf[32]; wsprintfW(dbuf, L"%d 张", dsz);
    g.DrawString(dbuf, -1, &f, RectF(px, py + ph + 2, pw, 14), nullptr, &labelBr);

    // 抽牌堆
    REAL dx = px + pw + 24;
    REAL dpy = 24.0f;
    g.DrawString(L"抽牌堆", -1, &f, RectF(dx, dpy - 16, 60, 16), nullptr, &labelBr);
    int csz = g_app->engine.cardPileSize();
    for (int i = 0; i < 3 && csz > 0; i++) {
        Color pileC = (i == 0) ? Color(26, 39, 64) : AppState::COL_ELEVATED;  // 顶层略蓝
        SolidBrush pileBr(pileC);
        Pen pilePen((i == 0) ? AppState::COL_REBEL : AppState::COL_BORDER, 1.0f);
        g.FillRectangle(&pileBr, dx + i * 3, dpy - i * 3, pw, ph);
        g.DrawRectangle(&pilePen, dx + i * 3, dpy - i * 3, pw, ph);
    }
    WCHAR buf[32]; wsprintfW(buf, L"%d 张", csz);
    g.DrawString(buf, -1, &f, RectF(dx, dpy + ph + 2, pw, 14), nullptr, &labelBr);

    // 预览
    REAL previewX = dx + pw + 16;
    Font pf(L"Microsoft YaHei", 10);
    SolidBrush pfBr(AppState::COL_TEXT_MUTED);
    g.DrawString(L"即将:", -1, &pf, RectF(previewX, dpy - 16, 40, 14), nullptr, &pfBr);

    REAL pcw = 38.0f, pch = 52.0f, pcgap = 3.0f;
    StringFormat pcsf; pcsf.SetAlignment(StringAlignmentCenter); pcsf.SetLineAlignment(StringAlignmentCenter);
    Font pcFont(L"Microsoft YaHei", 8, FontStyleBold);

    for (int i = 0; i < 3 && i < csz; i++) {
        unsigned char cid = g_app->engine.peekPile(i);
        CardColor cc = cardColor(cid);
        REAL pcx = previewX + i * (pcw + pcgap);
        REAL pcy = dpy;

        SolidBrush pcBg(Color(cc.r, cc.g, cc.b));
        g.FillRectangle(&pcBg, pcx, pcy, pcw, pch);
        Pen pcPen(Color(40, 255, 255, 255), 0.8f);
        g.DrawRectangle(&pcPen, pcx, pcy, pcw, pch);

        SolidBrush pcText(AppState::COL_TEXT_PRIMARY);
        WCHAR pbuf[16];
        wsprintfW(pbuf, L"%s%s", suitSymbol(cardSuit(cid)), cardShortWchar(cid));
        g.DrawString(pbuf, -1, &pcFont, RectF(pcx, pcy, pcw, pch), &pcsf, &pcText);
    }
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 9：重写悬停详情面板 (drawPlayerDetail)

**文件：**
- 修改：`ui_render.cpp:426-561`

- [ ] **步骤 1：替换 `drawPlayerDetail()`**

```cpp
static void drawPlayerDetail(Graphics& g, int idx) {
    const Player& pl = g_app->engine.player(idx);
    REAL px = 14.0f, py = 110.0f;
    REAL pw = 200.0f;

    // 面板背景 — elevated 色
    SolidBrush panelBg(AppState::COL_TABLE);
    g.FillRectangle(&panelBg, px, py, pw, 310);
    Pen panelPen(AppState::COL_BORDER, 1.0f);
    g.DrawRectangle(&panelPen, px, py, pw, 310);

    REAL lx = px + 10;
    REAL ly = py + 8;
    Font hf(L"Microsoft YaHei", 14, FontStyleBold);
    Font sf(L"Microsoft YaHei", 11, FontStyleBold);
    Font nf(L"Microsoft YaHei", 10);
    StringFormat leftSf; leftSf.SetAlignment(StringAlignmentNear); leftSf.SetLineAlignment(StringAlignmentNear);

    Color idCol = idColor(pl.identity);
    SolidBrush idBr(idCol);
    SolidBrush whBr(AppState::COL_TEXT_PRIMARY);
    SolidBrush grBr(AppState::COL_TEXT_MUTED);

    // 头部 — 身份色背景条
    SolidBrush headerBg(Color(20, idCol.GetR(), idCol.GetG(), idCol.GetB()));
    g.FillRectangle(&headerBg, px, py, pw, 28);
    WCHAR title[64];
    const char* idn = identityName(pl.identity);
    WCHAR widn[16]; MultiByteToWideChar(CP_UTF8, 0, idn, -1, widn, 16);
    wsprintfW(title, L"玩家 %d  [%s]", pl.id, widn);
    g.DrawString(title, -1, &hf, RectF(lx, py + 4, pw - 20, 20), nullptr, &idBr);
    ly = py + 36;

    if (pl.alive) {
        WCHAR hpStr[32];
        wsprintfW(hpStr, L"体力: %d / %d", pl.hp, pl.maxHp);
        g.DrawString(hpStr, -1, &sf, RectF(lx, ly, pw - 20, 18), nullptr, &whBr);
        ly += 18;
        REAL hpBarW = pw - 30, hpBarH = 8;
        SolidBrush hpBg(AppState::COL_ELEVATED);
        g.FillRectangle(&hpBg, lx + 2, ly, hpBarW, hpBarH);
        double hpR = (double)pl.hp / pl.maxHp;
        Color hpc = hpR > 0.5 ? AppState::COL_LOYAL : (hpR > 0.25 ? AppState::COL_SPY : AppState::COL_LORD);
        SolidBrush hpBr(hpc);
        g.FillRectangle(&hpBr, lx + 2, ly, (REAL)(hpBarW * hpR), hpBarH);
        Pen hpPen(AppState::COL_BORDER, 0.5f);
        g.DrawRectangle(&hpPen, lx + 2, ly, hpBarW, hpBarH);
        ly += hpBarH + 12;
    } else {
        SolidBrush deadBr(AppState::COL_LORD);
        g.DrawString(L"已阵亡", -1, &sf, RectF(lx, ly, pw - 20, 18), nullptr, &deadBr);
        ly += 24;
    }

    // 分隔
    Pen sepPen(AppState::COL_BORDER, 0.6f);
    g.DrawLine(&sepPen, lx, ly, lx + pw - 20, ly);
    ly += 8;

    g.DrawString(L"—— 装备 ——", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr);
    ly += 18;
    WCHAR eqBuf[80], cnBuf[32];
    if (pl.weapon != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.weapon), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"⚔ 武器: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &whBr);
        ly += 17;
    } else { g.DrawString(L"  武器: 无", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr); ly += 17; }

    if (pl.armor != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.armor), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🛡 防具: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &whBr);
        ly += 17;
    } else { g.DrawString(L"  防具: 无", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr); ly += 17; }

    if (pl.mount_p1 != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.mount_p1), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🐎 +1坐骑: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &whBr);
        ly += 17;
    } else { g.DrawString(L"  +1坐骑: 无", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr); ly += 17; }

    if (pl.mount_m1 != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.mount_m1), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🐎 -1坐骑: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &whBr);
        ly += 17;
    } else { g.DrawString(L"  -1坐骑: 无", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr); ly += 17; }

    // 分隔
    g.DrawLine(&sepPen, lx, ly, lx + pw - 20, ly);
    ly += 8;

    g.DrawString(L"—— 状态 ——", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr);
    ly += 18;
    if (pl.is_loyal) {
        SolidBrush lb(AppState::COL_LOYAL);
        g.DrawString(L"✓ 已跳忠", -1, &sf, RectF(lx, ly, pw - 20, 16), nullptr, &lb);
        ly += 17;
    }
    if (pl.is_rebel) {
        SolidBrush rb(AppState::COL_LORD);
        g.DrawString(L"✗ 已跳反", -1, &sf, RectF(lx, ly, pw - 20, 16), nullptr, &rb);
        ly += 17;
    }
    if (pl.is_anti_mp) {
        SolidBrush ab(AppState::COL_SPY);
        g.DrawString(L"⚠ 类反猪", -1, &sf, RectF(lx, ly, pw - 20, 16), nullptr, &ab);
        ly += 17;
    }
    if (!pl.is_loyal && !pl.is_rebel && !pl.is_anti_mp) {
        g.DrawString(L"  身份未明", -1, &nf, RectF(lx, ly, pw - 20, 16), nullptr, &grBr);
        ly += 17;
    }

    if (pl.delayed != 0xFF) {
        SolidBrush dBg(AppState::COL_TRICK);
        WCHAR dname[32];
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.delayed), -1, dname, 32);
        WCHAR dbuf[64]; wsprintfW(dbuf, L"⏳ 判定区: %s", dname);
        g.DrawString(dbuf, -1, &sf, RectF(lx, ly, pw - 20, 16), nullptr, &dBg);
        ly += 17;
    }

    g.DrawLine(&sepPen, lx, ly, lx + pw - 20, ly);
    ly += 8;

    WCHAR hcnt[32]; wsprintfW(hcnt, L"手牌: %d 张", (int)pl.hand.size());
    g.DrawString(hcnt, -1, &sf, RectF(lx, ly, pw - 20, 16), nullptr, &whBr);
    ly += 20;

    if (!pl.hand.empty()) {
        REAL mcw = 28.0f, mch = 36.0f;
        Font mcf(L"Microsoft YaHei", 7, FontStyleBold);
        StringFormat mcSf; mcSf.SetAlignment(StringAlignmentCenter); mcSf.SetLineAlignment(StringAlignmentCenter);
        int maxShow = (std::min)((int)pl.hand.size(), 6);
        for (int i = 0; i < maxShow; i++) {
            unsigned char ccId = pl.hand[i];
            CardColor ccol = cardColor(ccId);
            REAL mcx = lx + i * (mcw + 3), mcy = ly;
            SolidBrush mcBg(Color(ccol.r, ccol.g, ccol.b));
            g.FillRectangle(&mcBg, mcx, mcy, mcw, mch);
            Pen mcPen(Color(30, 255, 255, 255), 0.8f);
            g.DrawRectangle(&mcPen, mcx, mcy, mcw, mch);
            SolidBrush mcText(AppState::COL_TEXT_PRIMARY);
            WCHAR mcbuf[8]; wsprintfW(mcbuf, L"%s%s", suitSymbol(cardSuit(ccId)), cardShortWchar(ccId));
            g.DrawString(mcbuf, -1, &mcf, RectF(mcx, mcy, mcw, mch), &mcSf, &mcText);
        }
        if ((int)pl.hand.size() > maxShow) {
            WCHAR more[8]; wsprintfW(more, L"+%d", (int)pl.hand.size() - maxShow);
            Font mf(L"Microsoft YaHei", 8);
            g.DrawString(more, -1, &mf, RectF(lx + maxShow * (mcw + 3), ly + 8, 24, 16), nullptr, &whBr);
        }
    }
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 10：重写游戏结束覆盖层 (drawGameOverOverlay)

**文件：**
- 修改：`ui_render.cpp:563-573`

- [ ] **步骤 1：替换 `drawGameOverOverlay()`**

```cpp
static void drawGameOverOverlay(Graphics& g, int w, int h) {
    // 遮罩
    SolidBrush ov(Color(180, 0, 0, 0));
    g.FillRectangle(&ov, 0, 0, w, h);

    // GAME OVER 副标题
    Font subF(L"Microsoft YaHei", 16, FontStyleBold);
    SolidBrush subBr(AppState::COL_TEXT_MUTED);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"GAME OVER", -1, &subF, RectF(0, (REAL)(h * 0.38), (REAL)w, 30), &sf, &subBr);

    // 胜利文字
    Font f(L"Microsoft YaHei", 34, FontStyleBold);
    const std::string& res = g_app->engine.result();
    WCHAR wres[64]; MultiByteToWideChar(CP_UTF8, 0, res.c_str(), -1, wres, 64);

    // 根据结果选择颜色
    Color winCol = AppState::COL_TEXT_PRIMARY;
    if (res.find("主") != std::string::npos) winCol = AppState::COL_LORD;
    else if (res.find("忠") != std::string::npos) winCol = AppState::COL_LOYAL;
    else if (res.find("反") != std::string::npos) winCol = AppState::COL_REBEL;
    else if (res.find("内") != std::string::npos) winCol = AppState::COL_SPY;

    SolidBrush tBr(winCol);
    WCHAR msg[128]; wsprintfW(msg, L"%s 胜利", wres);
    g.DrawString(msg, -1, &f, RectF(0, (REAL)(h * 0.42), (REAL)w, 50), &sf, &tBr);
}
```

- [ ] **步骤 2：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 11：新增自绘工具栏 (drawToolbar) + 更新 drawFrame

**文件：**
- 修改：`ui_render.h` — 声明 `drawToolbar()`
- 修改：`ui_render.cpp` — 新增 `drawToolbar()` 函数，更新 `drawFrame()`

- [ ] **步骤 1：在 `ui_render.h` 中添加声明**

在现有声明后添加：

```cpp
void drawToolbar(HDC hdc, int w, int y);
int  hitTestToolbar(int mx, int my, int w, int toolbarY, int toolbarH);
```

- [ ] **步骤 2：在 `ui_render.cpp` 末尾（`drawFrame` 之前）添加 `drawToolbar()`**

```cpp
// ==================== 工具栏自绘 ====================
void drawToolbar(HDC hdc, int w, int y) {
    int th = g_app->toolbarH;
    // 创建兼容 DC 用于双缓冲绘制工具栏
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, th);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    Graphics g(memDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);

    // 背景
    SolidBrush barBg(AppState::COL_TABLE);
    g.FillRectangle(&barBg, 0, 0, w, th);
    Pen topLine(AppState::COL_BORDER, 1.0f);
    g.DrawLine(&topLine, 0, 0, w, 0);

    int bh = th - 12;
    int by = (th - bh) / 2;

    // 按钮布局（比例同旧版）
    int x1 = (int)(w * 0.012);
    int x2 = (int)(w * 0.140);
    int x3 = (int)(w * 0.245);
    int x4 = (int)(w * 0.350);
    int x5 = (int)(w * 0.400);
    int x6 = (int)(w * 0.595);
    int x7 = (int)(w * 0.645);
    int bw1 = (int)(w * 0.115);
    int bw2 = (int)(w * 0.090);
    int bw3 = (int)(w * 0.090);
    int bw4 = (int)(w * 0.040);
    int bw5 = (int)(w * 0.185);
    int bw6 = (int)(w * 0.040);
    int bw7 = w - x7 - 12;

    Font btnFont(L"Microsoft YaHei", (int)(bh * 0.38), FontStyleBold);
    StringFormat btnSf; btnSf.SetAlignment(StringAlignmentCenter); btnSf.SetLineAlignment(StringAlignmentCenter);

    // 播放按钮 — 红色主按钮
    {
        SolidBrush btnBg(AppState::COL_LORD);
        g.FillRectangle(&btnBg, x1, by, bw1, bh);
        SolidBrush btnText(AppState::COL_TEXT_PRIMARY);
        const wchar_t* playLabel = g_app->running ? L"⏸ 暂停" : L"▶ 自动运行";
        g.DrawString(playLabel, -1, &btnFont, RectF((REAL)x1, (REAL)by, (REAL)bw1, (REAL)bh), &btnSf, &btnText);
    }

    // 单步按钮
    {
        Pen btnPen(AppState::COL_BORDER, 1.0f);
        SolidBrush btnBg(AppState::COL_ELEVATED);
        g.FillRectangle(&btnBg, x2, by, bw2, bh);
        g.DrawRectangle(&btnPen, x2, by, bw2, bh);
        SolidBrush btnText(AppState::COL_TEXT_SECONDARY);
        g.DrawString(L"⏭ 单步", -1, &btnFont, RectF((REAL)x2, (REAL)by, (REAL)bw2, (REAL)bh), &btnSf, &btnText);
    }

    // 重置按钮
    {
        Pen btnPen(AppState::COL_BORDER, 1.0f);
        SolidBrush btnBg(AppState::COL_ELEVATED);
        g.FillRectangle(&btnBg, x3, by, bw3, bh);
        g.DrawRectangle(&btnPen, x3, by, bw3, bh);
        SolidBrush btnText(AppState::COL_TEXT_SECONDARY);
        g.DrawString(L"↻ 重置", -1, &btnFont, RectF((REAL)x3, (REAL)by, (REAL)bw3, (REAL)bh), &btnSf, &btnText);
    }

    // "速度:" 标签
    {
        SolidBrush lblBr(AppState::COL_TEXT_MUTED);
        Font lblFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        g.DrawString(L"速度:", -1, &lblFont, RectF((REAL)x4, (REAL)by, (REAL)bw4, (REAL)bh), &btnSf, &lblBr);
    }

    // 自定义滑块
    {
        int sliderCY = by + bh / 2;
        // 轨道
        Pen trackPen(AppState::COL_BORDER, 3.0f);
        g.DrawLine(&trackPen, x5, sliderCY, x5 + bw5, sliderCY);
        // 滑块圆点
        int range = 2000 - 200;
        double frac = (double)(g_app->speedMs - 200) / range;
        int dotX = x5 + (int)(bw5 * frac);
        SolidBrush dotBr(AppState::COL_BORDER_HI);
        g.FillEllipse(&dotBr, dotX - 5, sliderCY - 5, 10, 10);
    }

    // 速度值标签
    {
        SolidBrush valBr(AppState::COL_TEXT_MUTED);
        Font valFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        WCHAR sbuf[16]; wsprintfW(sbuf, L"%dms", g_app->speedMs);
        g.DrawString(sbuf, -1, &valFont, RectF((REAL)x6, (REAL)by, (REAL)bw6, (REAL)bh), &btnSf, &valBr);
    }

    // 状态文字
    {
        SolidBrush statBr(AppState::COL_TEXT_MUTED);
        Font statFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        WCHAR statBuf[128];
        if (g_app->engine.isGameOver()) {
            WCHAR wres[64];
            MultiByteToWideChar(CP_UTF8, 0, g_app->engine.result().c_str(), -1, wres, 64);
            wsprintfW(statBuf, L"游戏结束! %s胜利", wres);
        } else if (!g_app->running) {
            wcscpy(statBuf, L"已暂停");
        } else {
            wsprintfW(statBuf, L"回合: 玩家%d | 牌堆: %d  剩余: %d 张",
                      g_app->engine.currentPlayer(), g_app->engine.cardPileSize(),
                      g_app->engine.cardPileSize());
        }
        g.DrawString(statBuf, -1, &statFont, RectF((REAL)x7, (REAL)by, (REAL)bw7, (REAL)bh), &btnSf, &statBr);
    }

    BitBlt(hdc, 0, y, w, th, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

// 工具栏点击区域检测
int hitTestToolbar(int mx, int my, int w, int toolbarY, int toolbarH) {
    if (my < toolbarY || my > toolbarY + toolbarH) return 0;

    int x1 = (int)(w * 0.012);
    int x2 = (int)(w * 0.140);
    int x3 = (int)(w * 0.245);
    int x5 = (int)(w * 0.400);
    int bw1 = (int)(w * 0.115);
    int bw2 = (int)(w * 0.090);
    int bw3 = (int)(w * 0.090);
    int bw5 = (int)(w * 0.185);

    if (mx >= x1 && mx < x1 + bw1) return ID_BTN_PLAY;
    if (mx >= x2 && mx < x2 + bw2) return ID_BTN_STEP;
    if (mx >= x3 && mx < x3 + bw3) return ID_BTN_RESET;
    if (mx >= x5 && mx < x5 + bw5) return ID_SLIDER;
    return 0;
}
```

- [ ] **步骤 3：更新 `drawFrame()` 末尾**

将 `ui_render.cpp:634-636` 的工具条分隔线替换为：

```cpp
    // 工具栏（在窗口底部额外绘制）
    // drawFrame 现在不画分隔线，由 drawToolbar 处理
```

- [ ] **步骤 4：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功（`hitTestToolbar` 和 `drawToolbar` 暂时未调用，但已定义）。

---

### 任务 12：ui_window.cpp 改用自绘工具栏

**文件：**
- 修改：`ui_window.cpp` — WM_CREATE、WM_SIZE、WM_COMMAND、WM_HSCROLL、WM_PAINT、WM_LBUTTONDOWN、WM_CTLCOLORSTATIC

- [ ] **步骤 1：修改 `WM_CREATE` — 不创建 Win32 控件**

将 `ui_window.cpp:142-158` 中 `WM_CREATE` 的代码改为不调用 `createToolbar()`：

```cpp
    case WM_CREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        g_app = (AppState*)cs->CreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)g_app);

        GdiplusStartupInput gdiSI;
        GdiplusStartup(&g_app->gdiToken, &gdiSI, nullptr);

        g_app->engine.initRandom();

        g_app->toolbarH = 44;  // 默认高度
        SetTimer(hwnd, ANIM_TIMER, 1000 / ANIM_FPS, nullptr);
        return 0;
    }
```

- [ ] **步骤 2：修改 `WM_SIZE` — 不使用 layoutToolbar**

```cpp
    case WM_SIZE: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        RECT rc; GetClientRect(hwnd, &rc);
        g_app->toolbarH = (int)(rc.bottom * 0.058);
        if (g_app->toolbarH < 36) g_app->toolbarH = 36;
        if (g_app->toolbarH > 54) g_app->toolbarH = 54;
        recalcLayout(rc.right, rc.bottom);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
```

- [ ] **步骤 3：修改 `WM_COMMAND` — 去掉 SetWindowTextW 调用**

因为不再有按钮控件，所有 `SetWindowTextW(g_app->hBtnPlay, ...)` 和 `SetWindowTextW(g_app->hStatus, ...)` 调用改为 `InvalidateRect(hwnd, nullptr, FALSE)` 触发重绘。以下是完整的 `WM_COMMAND` 处理（不再依赖控件句柄）：

```cpp
    case WM_COMMAND: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        WORD id = LOWORD(wp);
        if (id == ID_BTN_PLAY) {
            if (g_app->engine.isGameOver()) return 0;
            if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            } else {
                g_app->running = true;
                SetTimer(hwnd, TIMER_ID, g_app->speedMs, nullptr);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (id == ID_BTN_STEP) {
            if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            }
            doStep(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        else if (id == ID_BTN_RESET) {
            if (g_app->running) {
                g_app->running = false;
                KillTimer(hwnd, TIMER_ID);
            }
            g_app->arrows.clear(); g_app->cards.clear();
            g_app->engine.initRandom();
            RECT rc; GetClientRect(hwnd, &rc);
            recalcLayout(rc.right, rc.bottom);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
```

- [ ] **步骤 4：删除 `WM_HSCROLL`（不再有原生滑块）**

将 `WM_HSCROLL` case 完全移除。滑块交互改为在 `WM_LBUTTONDOWN` 中处理。

- [ ] **步骤 5：新增 `WM_LBUTTONDOWN` — 工具栏点击检测**

在 `WM_MOUSEMOVE` case 之后添加：

```cpp
    case WM_LBUTTONDOWN: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        int mx = LOWORD(lp), my = HIWORD(lp);
        RECT rc; GetClientRect(hwnd, &rc);
        int toolbarY = rc.bottom - g_app->toolbarH;
        int hit = hitTestToolbar(mx, my, rc.right, toolbarY, g_app->toolbarH);
        if (hit == ID_BTN_PLAY || hit == ID_BTN_STEP || hit == ID_BTN_RESET) {
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(hit, 0), 0);
        } else if (hit == ID_SLIDER) {
            // 滑块拖拽 — 从点击位置计算速度值
            int x5 = (int)(rc.right * 0.400);
            int bw5 = (int)(rc.right * 0.185);
            double frac = (double)(mx - x5) / bw5;
            if (frac < 0) frac = 0; if (frac > 1) frac = 1;
            g_app->speedMs = 200 + (int)(frac * 1800);
            if (g_app->running) {
                KillTimer(hwnd, TIMER_ID);
                SetTimer(hwnd, TIMER_ID, g_app->speedMs, nullptr);
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
```

- [ ] **步骤 6：修改 `WM_PAINT` — 调用 drawToolbar**

```cpp
    case WM_PAINT: {
        g_app = (AppState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        if (!g_app) return 0;
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom - g_app->toolbarH;
        drawFrame(hdc, w, h);
        drawToolbar(hdc, w, h);  // 在游戏区域下方绘制工具栏
        EndPaint(hwnd, &ps);
        return 0;
    }
```

- [ ] **步骤 7：删除 `WM_CTLCOLORSTATIC` case**

不再需要原生 STATIC 控件着色。

- [ ] **步骤 8：编译验证**

```bash
bash build_mingw.bat
```

预期：编译成功。

---

### 任务 13：最终编译 & 运行验证

- [ ] **步骤 1：完整编译**

```bash
bash build_mingw.bat
```

预期：编译成功，生成 `PigCountryKill_v1.5.exe`。

- [ ] **步骤 2：运行验证**

启动 `PigCountryKill_v1.5.exe`，检查：
- 背景和桌面椭圆为暗蓝黑配色
- 玩家圆环为双环发光样式
- 点击播放按钮（红色主按钮），游戏自动运行
- 中央卡牌发光效果
- 右侧日志面板暗色风格
- 底栏按钮和滑块正常交互
- 悬停详情面板风格一致
- 游戏结束覆盖层显示新样式

- [ ] **步骤 3：更新编译脚本输出文件名**

将 `build_mingw.bat` 第 25 行的输出文件名更新：

```batch
set "OUTEXE=PigCountryKill_v1.5.exe"
```

---

## 任务依赖

```
任务 1 (颜色常量)
  ├── 任务 2 (背景)
  ├── 任务 3 (玩家)  
  ├── 任务 4 (手牌)
  ├── 任务 5 (箭头)
  ├── 任务 6 (中央卡牌)
  ├── 任务 7 (日志)
  ├── 任务 8 (牌堆)
  ├── 任务 9 (详情面板)
  ├── 任务 10 (结束覆盖层)
  └── 任务 11 (工具栏绘制)
       └── 任务 12 (窗口交互)
            └── 任务 13 (最终验证)
```

任务 2-11 可以并行执行（都依赖任务 1），任务 12 依赖任务 11。
