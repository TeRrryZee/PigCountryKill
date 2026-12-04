// ====================================================================
//  ui_render.cpp — GDI+ 绘制函数实现
// ====================================================================
#include "ui_render.h"
#include <cmath>
#include <algorithm>

// ==================== 坐标计算 ====================
void recalcLayout(int w, int h) {
    int n = (g_app->mode == MODE_TEAM_BATTLE) ? 10 : g_app->engine.playerCount();
    if (n == 0) return;

    if (g_app->mode == MODE_TEAM_BATTLE) {
        // 5v5 团战布局：红队上排、蓝队下排
        int gameW = (int)(w * 0.74);  // 左边 74% 给游戏区
        int leftPad = (int)(w * 0.02);
        int rowW = gameW - leftPad * 2;
        int slotW = rowW / 5;  // 每列宽度

        g_app->playerR = (std::min)(slotW * 0.22, h * 0.08);
        if (g_app->playerR < 15.0) g_app->playerR = 15.0;  // 最小防止渲染崩溃
        g_app->fontScale = g_app->playerR / 42.0;
        if (g_app->fontScale < 0.55) g_app->fontScale = 0.55;
        if (g_app->fontScale > 1.6) g_app->fontScale = 1.6;

        g_app->cx = w * 0.37;  // 游戏区中心
        g_app->cy = h * 0.43;
        g_app->radius = g_app->playerR * 3.0;

        g_app->posf.resize(10);
        int redY  = (int)(h * 0.26);
        int blueY = (int)(h * 0.60);

        for (int i = 0; i < 5; i++) {
            int cx = leftPad + slotW * i + slotW / 2;
            g_app->posf[i]     = PointF((REAL)cx, (REAL)redY);   // 红队 1-5
            g_app->posf[i + 5] = PointF((REAL)cx, (REAL)blueY);  // 蓝队 6-10
        }
    } else {
        // 经典圆形布局
        g_app->cx = w * 0.46;
        g_app->cy = h * 0.46;
        g_app->radius = (std::min)(w * 0.36, h * 0.34);
        g_app->playerR = g_app->radius * 0.21;
        g_app->fontScale = g_app->playerR / 42.0;
        if (g_app->fontScale < 0.55) g_app->fontScale = 0.55;
        if (g_app->fontScale > 1.6) g_app->fontScale = 1.6;

        g_app->posf.resize(n);
        for (int i = 0; i < n; i++) {
            double ang = -3.14159265358979323846 / 2.0 + 2.0 * 3.14159265358979323846 * i / n;
            double px  = g_app->cx + g_app->radius * cos(ang);
            double py  = g_app->cy + g_app->radius * sin(ang);
            g_app->posf[i] = PointF((REAL)px, (REAL)py);
        }
    }
}

PointF playerPosF(int idx) {
    if (idx < 1 || idx > (int)g_app->posf.size()) return PointF((REAL)g_app->cx, (REAL)g_app->cy);
    return g_app->posf[idx - 1];
}

// ==================== 绘制函数 ====================
static void drawBackground(Graphics& g, int w, int h) {
    SolidBrush bgBrush(AppState::COL_BG);
    g.FillRectangle(&bgBrush, 0, 0, w, h);

    SolidBrush tableBrush(AppState::COL_TABLE);
    Pen rimPen(AppState::COL_BORDER, 2.0f);
    double R = g_app->radius;
    double cx = g_app->cx, cy = g_app->cy;
    g.FillEllipse(&tableBrush, (REAL)(cx - R * 1.05), (REAL)(cy - R * 1.05),
                  (REAL)(R * 2.1), (REAL)(R * 2.1));
    g.DrawEllipse(&rimPen, (REAL)(cx - R * 1.05), (REAL)(cy - R * 1.05),
                  (REAL)(R * 2.1), (REAL)(R * 2.1));
}

static void drawPlayer(Graphics& g, int idx) {
    auto getPlayer = [](int i) -> const Player& {
        return (g_app->mode == MODE_TEAM_BATTLE) ? g_app->teamBattle.player(i) : g_app->engine.player(i);
    };
    auto getCurrentPlayer = []() -> int {
        return (g_app->mode == MODE_TEAM_BATTLE) ? g_app->teamBattle.currentPlayer() : g_app->engine.currentPlayer();
    };
    const Player& pl = getPlayer(idx);
    PointF c = playerPosF(idx);
    Color idCol = idColor(pl.identity);
    double pR = g_app->playerR;
    int curP = getCurrentPlayer();

    // 团队模式：用队色替换身份色
    if (g_app->mode == MODE_TEAM_BATTLE) {
        Team t = g_app->teamBattle.playerTeam(idx);
        idCol = (t == TEAM_RED) ? AppState::COL_LORD : AppState::COL_REBEL;
    }

    REAL outerR = (REAL)(pR * 1.12);
    REAL innerR = (REAL)(pR * 0.80);

    // 外环 — 根据模式选择颜色
    {
        Color outerCol = AppState::COL_TABLE;
        Color outerBorderCol = AppState::COL_BORDER;
        if (g_app->mode == MODE_TEAM_BATTLE) {
            Team t = g_app->teamBattle.playerTeam(idx);
            outerCol = (t == TEAM_RED) ? Color(50, 233, 69, 96) : Color(50, 15, 52, 96);
            outerBorderCol = (t == TEAM_RED) ? AppState::COL_LORD : AppState::COL_REBEL;
        }
        SolidBrush outerBr(outerCol);
        Pen outerPen(outerBorderCol, (REAL)(pR * 0.06));
        g.FillEllipse(&outerBr, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);
        g.DrawEllipse(&outerPen, c.X - outerR, c.Y - outerR, outerR * 2, outerR * 2);
    }

    // 当前回合发光光环
    if (curP == idx && pl.alive) {
        SolidBrush glowBr(Color(40, idCol.GetR(), idCol.GetG(), idCol.GetB()));
        g.FillEllipse(&glowBr, c.X - outerR - 4, c.Y - outerR - 4,
                      (outerR + 4) * 2, (outerR + 4) * 2);
        Pen glowPen(Color(80, idCol.GetR(), idCol.GetG(), idCol.GetB()), 1.8f);
        g.DrawEllipse(&glowPen, c.X - outerR - 4, c.Y - outerR - 4,
                      (outerR + 4) * 2, (outerR + 4) * 2);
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
        // 内圆 — 身份色渐变（亮色变体）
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
    WCHAR wIdName[32]; MultiByteToWideChar(CP_UTF8, 0, idName, -1, wIdName, 32);
    WCHAR cLabel[48];
    if (g_app->mode == MODE_TEAM_BATTLE) {
        wsprintfW(cLabel, L"%s", charShortW(pl.character));
    } else if (pl.character != CHAR_NONE) {
        wsprintfW(cLabel, L"%s·%s", wIdName, charShortW(pl.character));
    } else {
        wsprintfW(cLabel, L"%s", wIdName);
    }
    g.DrawString(cLabel, -1, &f2, RectF(c.X - (REAL)(g_app->fontScale * 50), c.Y - outerR - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 100), (REAL)(g_app->fontScale * 18)), &sf, &idBr);

    // HP 条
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

static void drawHandCards(Graphics& g, int idx, int viewH) {
    auto getPlayer = [](int i) -> const Player& {
        return (g_app->mode == MODE_TEAM_BATTLE) ? g_app->teamBattle.player(i) : g_app->engine.player(i);
    };
    const Player& pl = getPlayer(idx);
    if (!pl.alive || pl.hand.empty()) return;

    PointF c = playerPosF(idx);
    double pR = g_app->playerR;
    double cx = g_app->cx, cy = g_app->cy;
    REAL dx = c.X - (REAL)cx, dy = c.Y - (REAL)cy;
    REAL dist = sqrt(dx * dx + dy * dy);
    if (dist < 1.0f) return;
    REAL ux = dx / dist, uy = dy / dist;
    REAL tx = -uy, ty = ux;

    const REAL MC_W = (REAL)(pR * 0.57), MC_H = (REAL)(pR * 0.76), MC_GAP = (REAL)(g_app->fontScale * 3.0);
    const int MAX_SHOW = 7;
    int n = (int)pl.hand.size();
    int showN = (std::min)(n, MAX_SHOW);
    REAL totalW = showN * MC_W + (showN - 1) * MC_GAP;

    REAL offset = (REAL)(pR + MC_H / 2 + g_app->fontScale * 20);
    REAL rowCX = c.X + ux * offset;
    REAL rowCY = c.Y + uy * offset;

    if (rowCY < MC_H + (REAL)(g_app->fontScale * 50)) {
        offset = (REAL)(pR + MC_H / 2 + g_app->fontScale * 10);
        rowCX = c.X + ux * offset;
        rowCY = c.Y + uy * offset;
        if (rowCY < MC_H + (REAL)(g_app->fontScale * 40)) {
            rowCX = c.X; rowCY = c.Y + (REAL)pR + MC_H + (REAL)(g_app->fontScale * 8);
        }
    }
    if (rowCY > viewH - (int)(g_app->fontScale * 60)) {
        rowCY = (REAL)(viewH - (int)(g_app->fontScale * 60));
    }

    REAL startX = rowCX - tx * totalW / 2;
    REAL startY = rowCY - ty * totalW / 2;

    Font mcFont(L"Microsoft YaHei", (REAL)(g_app->fontScale * 9), FontStyleBold);
    StringFormat mcSf; mcSf.SetAlignment(StringAlignmentCenter); mcSf.SetLineAlignment(StringAlignmentCenter);

    for (int i = 0; i < showN; i++) {
        unsigned char card = pl.hand[i];
        CardColor cc = cardColor(card);

        REAL mcCX = startX + tx * (i * (MC_W + MC_GAP) + MC_W / 2);
        REAL mcCY = startY + ty * (i * (MC_W + MC_GAP) + MC_W / 2);
        REAL mcx = mcCX - MC_W / 2, mcy = mcCY - MC_H / 2;

        // 卡片本体
        SolidBrush mcBg(Color(cc.r, cc.g, cc.b));
        g.FillRectangle(&mcBg, mcx, mcy, MC_W, MC_H);

        // 顶部高亮条
        Color topCol((BYTE)(std::min)(255, cc.r + 40), (BYTE)(std::min)(255, cc.g + 40),
                     (BYTE)(std::min)(255, cc.b + 40));
        SolidBrush topBr(topCol);
        g.FillRectangle(&topBr, mcx, mcy, MC_W, MC_H * 0.3f);

        // 半透白边框
        Pen mcPen(Color(28, 255, 255, 255), 0.8f);
        g.DrawRectangle(&mcPen, mcx, mcy, MC_W, MC_H);

        // 花色 + 短名
        SolidBrush mcText(AppState::COL_TEXT_PRIMARY);
        Font suitF(L"Microsoft YaHei", (REAL)(g_app->fontScale * 7), FontStyleBold);
        g.DrawString(suitSymbol(cardSuit(card)), -1, &suitF,
                     RectF(mcx + (REAL)(g_app->fontScale * 1), mcy, MC_W - (REAL)(g_app->fontScale * 2), (REAL)(g_app->fontScale * 12)), &mcSf, &mcText);
        g.DrawString(cardShortWchar(card), -1, &mcFont,
                     RectF(mcx, mcy + (REAL)(g_app->fontScale * 10), MC_W, MC_H - (REAL)(g_app->fontScale * 10)), &mcSf, &mcText);
    }

    // 数量标记
    Font cntFont(L"Microsoft YaHei", (REAL)(g_app->fontScale * 10), FontStyleBold);
    SolidBrush cntBr(AppState::COL_TEXT_SECONDARY);
    WCHAR cntBuf[16]; wsprintfW(cntBuf, L"×%d", n);
    REAL cntX = startX + tx * (showN * (MC_W + MC_GAP));
    REAL cntY = startY + ty * (showN * (MC_W + MC_GAP));
    StringFormat cntSf; cntSf.SetAlignment(StringAlignmentCenter); cntSf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(cntBuf, -1, &cntFont,
                 RectF(cntX - (REAL)(g_app->fontScale * 12), cntY - MC_H / 2, (REAL)(g_app->fontScale * 28), MC_H), &cntSf, &cntBr);
}

static void drawArrows(Graphics& g) {
    ULONGLONG now = nowMs();
    double pR = g_app->playerR;

    for (const auto& arrow : g_app->arrows) {
        double elapsed = (double)(now - arrow.birth);
        double progress = (std::min)(elapsed / 300.0, 1.0);
        double alpha = 1.0;
        if (elapsed > arrow.lifeMs - 300)
            alpha = (std::max)(0.0, (arrow.lifeMs - elapsed) / 300.0);

        PointF s = playerPosF(arrow.from);
        PointF e = playerPosF(arrow.to);
        REAL dx = e.X - s.X, dy = e.Y - s.Y;
        REAL len = sqrt(dx * dx + dy * dy);
        if (len < 1) continue;
        REAL ux = dx / len, uy = dy / len;

        PointF start(s.X + ux * (REAL)(pR + 4), s.Y + uy * (REAL)(pR + 4));
        PointF end(e.X - ux * (REAL)(pR + 4), e.Y - uy * (REAL)(pR + 4));
        PointF curEnd(start.X + (end.X - start.X) * (REAL)progress,
                      start.Y + (end.Y - start.Y) * (REAL)progress);

        Color col = gdiCardColor(arrow.card);
        BYTE a = (BYTE)(alpha * 255);
        Color colA((BYTE)((col.GetR() * a) / 255), (BYTE)((col.GetG() * a) / 255),
                   (BYTE)((col.GetB() * a) / 255));

        Pen pen(colA, 3.5f);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        g.DrawLine(&pen, start, curEnd);

        if (progress >= 0.85) {
            REAL aLen = 16;
            PointF back(end.X - ux * aLen, end.Y - uy * aLen);
            PointF wing1(back.X + uy * aLen * 0.45f, back.Y - ux * aLen * 0.45f);
            PointF wing2(back.X - uy * aLen * 0.45f, back.Y + ux * aLen * 0.45f);
            PointF pts[3] = { end, wing1, wing2 };
            SolidBrush arrBr(colA);
            g.FillPolygon(&arrBr, pts, 3);
        }

        PointF mid((start.X + end.X) * 0.5f, (start.Y + end.Y) * 0.5f);
        Color labelBg((BYTE)(colA.GetR() * 60 / 255), (BYTE)(colA.GetG() * 60 / 255),
                      (BYTE)(colA.GetB() * 60 / 255));
        SolidBrush cardBr(labelBg);
        REAL labelW = (REAL)(g_app->fontScale * 72), labelH = (REAL)(g_app->fontScale * 22);
        g.FillRectangle(&cardBr, mid.X - labelW / 2, mid.Y - labelH / 2, labelW, labelH);
        Pen labelPen(AppState::COL_BORDER, 0.8f);
        g.DrawRectangle(&labelPen, mid.X - labelW / 2, mid.Y - labelH / 2, labelW, labelH);
        Font cf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 12), FontStyleBold);
        SolidBrush ctf(AppState::COL_TEXT_PRIMARY);
        const char* cname = cardName(arrow.card);
        WCHAR wname[16]; MultiByteToWideChar(CP_UTF8, 0, cname, -1, wname, 16);
        StringFormat csf; csf.SetAlignment(StringAlignmentCenter); csf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(wname, -1, &cf, RectF(mid.X - labelW / 2, mid.Y - labelH / 2, labelW, labelH), &csf, &ctf);
    }
}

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

        // 外层光晕
        Color glowCol((BYTE)(a / 4), col.GetR(), col.GetG(), col.GetB());
        SolidBrush glowBr(glowCol);
        g.FillRectangle(&glowBr, ox - 8, oy - 8, (REAL)CARD_W + 16, (REAL)CARD_H + 16);

        // 卡片主体 — 稍亮
        Color colA((BYTE)(std::min)(255, (int)col.GetR() + 20),
                   (BYTE)(std::min)(255, (int)col.GetG() + 20),
                   (BYTE)(std::min)(255, (int)col.GetB() + 20));
        SolidBrush cardBg(colA);
        g.FillRectangle(&cardBg, ox, oy, (REAL)CARD_W, (REAL)CARD_H);

        // 半透白边框
        Pen cardPen(Color(a, 255, 255, 255), 1.2f);
        g.DrawRectangle(&cardPen, ox, oy, (REAL)CARD_W, (REAL)CARD_H);

        // 内边框装饰
        Pen innerPen(Color((BYTE)(a / 5), 255, 255, 255), 0.6f);
        g.DrawRectangle(&innerPen, ox + 4, oy + 4, (REAL)CARD_W - 8, (REAL)CARD_H - 8);

        // 卡名
        Font f1(L"Microsoft YaHei", (REAL)(g_app->fontScale * 20), FontStyleBold);
        SolidBrush wBr(Color(a, 255, 255, 255));
        const char* cn = cardName(cc.card);
        WCHAR wcn[16]; MultiByteToWideChar(CP_UTF8, 0, cn, -1, wcn, 16);
        StringFormat csf; csf.SetAlignment(StringAlignmentCenter); csf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(wcn, -1, &f1, RectF(ox, oy + (REAL)(g_app->fontScale * 4), (REAL)CARD_W, (REAL)CARD_H - (REAL)(g_app->fontScale * 8)), &csf, &wBr);

        // 角标
        Font f3(L"Microsoft YaHei", (REAL)(g_app->fontScale * 9), FontStyleBold);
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
        g.DrawString(corner, -1, &f3, RectF(ox + (REAL)(g_app->fontScale * 3), oy + (REAL)CARD_H - (REAL)(g_app->fontScale * 16), (REAL)CARD_W - (REAL)(g_app->fontScale * 6), (REAL)(g_app->fontScale * 12)), nullptr, &cornerBr);
    }
}

static void drawLogPanel(Graphics& g, int w, int h) {
    REAL lx = (REAL)(w * 0.76);
    REAL ly = (REAL)(g_app->fontScale * 10);
    REAL lw = (REAL)(w - lx - (REAL)(g_app->fontScale * 8));
    REAL lh = (REAL)(h - (REAL)(g_app->fontScale * 50));

    // 面板背景
    SolidBrush panelBg(AppState::COL_TABLE);
    g.FillRectangle(&panelBg, lx, ly, lw, lh);
    Pen panelPen(AppState::COL_BORDER, 1.0f);
    g.DrawRectangle(&panelPen, lx, ly, lw, lh);

    // 标题栏 — 占满整行，文字居中
    REAL titleH = (REAL)(g_app->fontScale * 22);
    SolidBrush titleBg(AppState::COL_ELEVATED);
    g.FillRectangle(&titleBg, lx, ly, lw, titleH);
    Pen titleSep(AppState::COL_BORDER, 0.8f);
    g.DrawLine(&titleSep, lx, ly + titleH, lx + lw, ly + titleH);

    Font titleFont(L"Microsoft YaHei", (REAL)(g_app->fontScale * 11), FontStyleBold);
    SolidBrush titleBr(AppState::COL_TEXT_SECONDARY);
    StringFormat titleSf; titleSf.SetAlignment(StringAlignmentCenter); titleSf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"游戏日志", -1, &titleFont, RectF(lx, ly, lw, titleH), &titleSf, &titleBr);

    REAL lineH = (REAL)(g_app->fontScale * 12);
    REAL firstLineY = ly + titleH + (REAL)(g_app->fontScale * 4);
    Font logFont(L"Microsoft YaHei", (REAL)(g_app->fontScale * 7));
    StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetLineAlignment(StringAlignmentNear);
    const auto& log = (g_app->mode == MODE_TEAM_BATTLE) ? g_app->teamBattle.recentLog() : g_app->engine.recentLog();
    int maxLines = (int)((lh - titleH - (REAL)(g_app->fontScale * 4)) / lineH);
    int start = (std::max)(0, (int)log.size() - maxLines);

    for (int i = start; i < (int)log.size(); i++) {
        REAL lineY = firstLineY + (i - start) * lineH;
        if (lineY + lineH > ly + lh - (REAL)(g_app->fontScale * 2)) break;

        const std::string& s = log[i];
        Color col = AppState::COL_TEXT_MUTED;

        // 颜色映射
        if (s.find("摸") != std::string::npos || s.find("自救") != std::string::npos)
            col = AppState::COL_LOYAL;
        else if (s.find("使用桃") != std::string::npos || s.find("桃园") != std::string::npos || s.find("回复") != std::string::npos)
            col = AppState::COL_LOYAL;
        else if (s.find("伤害") != std::string::npos || s.find("阵亡") != std::string::npos)
            col = Color(248, 81, 73);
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
        g.DrawString(wline, -1, &logFont, RectF(lx + (REAL)(g_app->fontScale * 6), lineY, lw - (REAL)(g_app->fontScale * 12), lineH), &sf, &lineBr);
    }

    // 底部渐变淡出
    if ((int)log.size() > maxLines) {
        Color fadeTop(0, 22, 27, 34);
        Color fadeBot(40, 22, 27, 34);
        REAL fadeH = lineH;
        REAL fadeY = ly + lh - fadeH;
        SolidBrush fadeBr(fadeBot);
        g.FillRectangle(&fadeBr, lx + 1, fadeY, lw - 2, fadeH);
    }
}

static void drawCardPile(Graphics& g, int /*viewH*/) {
    REAL px = (REAL)(g_app->fontScale * 8), py = (REAL)(g_app->fontScale * 5);
    REAL pw = (REAL)(g_app->fontScale * 36), ph = (REAL)(g_app->fontScale * 48);

    Font f(L"Microsoft YaHei", (REAL)(g_app->fontScale * 7), FontStyleBold);
    SolidBrush labelBr(AppState::COL_TEXT_MUTED);

    // 弃牌堆
    g.DrawString(L"弃牌堆", -1, &f, RectF(px, py, (REAL)(g_app->fontScale * 48), (REAL)(g_app->fontScale * 12)), nullptr, &labelBr);
    py += (REAL)(g_app->fontScale * 12);
    int dsz = g_app->engine.discardPileSize();
    for (int i = 0; i < 2 && dsz > 0; i++) {
        SolidBrush pileBr(i == 0 ? AppState::COL_ELEVATED : AppState::COL_TABLE);
        Pen pilePen(AppState::COL_BORDER, 1.0f);
        g.FillRectangle(&pileBr, px + (REAL)(g_app->fontScale * i), py - (REAL)(g_app->fontScale * i), pw, ph);
        g.DrawRectangle(&pilePen, px + (REAL)(g_app->fontScale * i), py - (REAL)(g_app->fontScale * i), pw, ph);
    }
    WCHAR dbuf[32]; wsprintfW(dbuf, L"%d 张", dsz);
    Font fcnt(L"Microsoft YaHei", (REAL)(g_app->fontScale * 6), FontStyleBold);
    g.DrawString(dbuf, -1, &fcnt, RectF(px, py + ph + (REAL)(g_app->fontScale * 1), pw, (REAL)(g_app->fontScale * 10)), nullptr, &labelBr);

    // 抽牌堆
    REAL dx = px + pw + (REAL)(g_app->fontScale * 20);
    REAL dpy = (REAL)(g_app->fontScale * 16);
    g.DrawString(L"抽牌堆", -1, &f, RectF(dx, dpy - (REAL)(g_app->fontScale * 12), (REAL)(g_app->fontScale * 48), (REAL)(g_app->fontScale * 12)), nullptr, &labelBr);
    int csz = g_app->engine.cardPileSize();
    for (int i = 0; i < 3 && csz > 0; i++) {
        Color pileC = (i == 0) ? Color(26, 39, 64) : AppState::COL_ELEVATED;
        SolidBrush pileBr(pileC);
        Pen pilePen((i == 0) ? AppState::COL_REBEL : AppState::COL_BORDER, 1.0f);
        g.FillRectangle(&pileBr, dx + (REAL)(g_app->fontScale * i * 2), dpy - (REAL)(g_app->fontScale * i * 2), pw, ph);
        g.DrawRectangle(&pilePen, dx + (REAL)(g_app->fontScale * i * 2), dpy - (REAL)(g_app->fontScale * i * 2), pw, ph);
    }
    WCHAR buf[32]; wsprintfW(buf, L"%d 张", csz);
    g.DrawString(buf, -1, &fcnt, RectF(dx, dpy + ph + (REAL)(g_app->fontScale * 1), pw, (REAL)(g_app->fontScale * 10)), nullptr, &labelBr);

    // 预览
    REAL previewX = dx + pw + (REAL)(g_app->fontScale * 16);
    Font pf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 6));
    SolidBrush pfBr(AppState::COL_TEXT_MUTED);
    g.DrawString(L"即将:", -1, &pf, RectF(previewX, dpy - (REAL)(g_app->fontScale * 12), (REAL)(g_app->fontScale * 35), (REAL)(g_app->fontScale * 10)), nullptr, &pfBr);

    REAL pcw = (REAL)(g_app->fontScale * 25), pch = (REAL)(g_app->fontScale * 35), pcgap = (REAL)(g_app->fontScale * 2);
    StringFormat pcsf; pcsf.SetAlignment(StringAlignmentCenter); pcsf.SetLineAlignment(StringAlignmentCenter);
    Font pcFont(L"Microsoft YaHei", (REAL)(g_app->fontScale * 6), FontStyleBold);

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

static void drawPlayerDetail(Graphics& g, int idx) {
    auto getPlayer = [](int i) -> const Player& {
        return (g_app->mode == MODE_TEAM_BATTLE) ? g_app->teamBattle.player(i) : g_app->engine.player(i);
    };
    const Player& pl = getPlayer(idx);
    REAL px = (REAL)(g_app->fontScale * 14), py = (REAL)(g_app->fontScale * 110);
    REAL pw = (REAL)(g_app->fontScale * 200);

    // 面板背景
    SolidBrush panelBg(AppState::COL_TABLE);
    g.FillRectangle(&panelBg, px, py, pw, (REAL)(g_app->fontScale * 310));
    Pen panelPen(AppState::COL_BORDER, 1.0f);
    g.DrawRectangle(&panelPen, px, py, pw, (REAL)(g_app->fontScale * 310));

    REAL lx = px + (REAL)(g_app->fontScale * 10);
    REAL ly = py + (REAL)(g_app->fontScale * 8);
    Font hf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 14), FontStyleBold);
    Font sf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 11), FontStyleBold);
    Font nf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 10));
    StringFormat leftSf; leftSf.SetAlignment(StringAlignmentNear); leftSf.SetLineAlignment(StringAlignmentNear);

    Color idCol = idColor(pl.identity);
    SolidBrush idBr(idCol);
    SolidBrush whBr(AppState::COL_TEXT_PRIMARY);
    SolidBrush grBr(AppState::COL_TEXT_MUTED);

    // 头部 — 身份色背景条
    SolidBrush headerBg(Color(20, idCol.GetR(), idCol.GetG(), idCol.GetB()));
    g.FillRectangle(&headerBg, px, py, pw, (REAL)(g_app->fontScale * 28));
    WCHAR title[64];
    const char* idn = identityName(pl.identity);
    WCHAR widn[16]; MultiByteToWideChar(CP_UTF8, 0, idn, -1, widn, 16);
    wsprintfW(title, L"玩家 %d  [%s]", pl.id, widn);
    g.DrawString(title, -1, &hf, RectF(lx, py + (REAL)(g_app->fontScale * 4), pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 20)), nullptr, &idBr);
    // 角色名
    {
        WCHAR charBuf[64];
        WCHAR wTitle[32];
        MultiByteToWideChar(CP_UTF8, 0, charTitle(pl.character), -1, wTitle, 32);
        wsprintfW(charBuf, L"角色: %s · %s", charShortW(pl.character), wTitle);
        g.DrawString(charBuf, -1, &nf, RectF(lx, py + (REAL)(g_app->fontScale * 28), pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr);
    }
    ly = py + (REAL)(g_app->fontScale * 48);

    if (pl.alive) {
        WCHAR hpStr[32];
        wsprintfW(hpStr, L"体力: %d / %d", pl.hp, pl.maxHp);
        g.DrawString(hpStr, -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 18)), nullptr, &whBr);
        ly += (REAL)(g_app->fontScale * 18);
        REAL hpBarW = pw - (REAL)(g_app->fontScale * 30), hpBarH = (REAL)(g_app->fontScale * 8);
        SolidBrush hpBg(AppState::COL_ELEVATED);
        g.FillRectangle(&hpBg, lx + (REAL)(g_app->fontScale * 2), ly, hpBarW, hpBarH);
        double hpR = (double)pl.hp / pl.maxHp;
        Color hpc = hpR > 0.5 ? AppState::COL_LOYAL : (hpR > 0.25 ? AppState::COL_SPY : AppState::COL_LORD);
        SolidBrush hpBr(hpc);
        g.FillRectangle(&hpBr, lx + (REAL)(g_app->fontScale * 2), ly, (REAL)(hpBarW * hpR), hpBarH);
        Pen hpPen(AppState::COL_BORDER, 0.5f);
        g.DrawRectangle(&hpPen, lx + (REAL)(g_app->fontScale * 2), ly, hpBarW, hpBarH);
        ly += hpBarH + (REAL)(g_app->fontScale * 12);
    } else {
        SolidBrush deadBr(AppState::COL_LORD);
        g.DrawString(L"已阵亡", -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 18)), nullptr, &deadBr);
        ly += (REAL)(g_app->fontScale * 24);
    }

    // 分隔
    Pen sepPen(AppState::COL_BORDER, 0.6f);
    g.DrawLine(&sepPen, lx, ly, lx + pw - (REAL)(g_app->fontScale * 20), ly);
    ly += (REAL)(g_app->fontScale * 8);

    g.DrawString(L"—— 装备 ——", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr);
    ly += (REAL)(g_app->fontScale * 18);
    WCHAR eqBuf[80], cnBuf[32];
    if (pl.weapon != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.weapon), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"⚔ 武器: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
        ly += (REAL)(g_app->fontScale * 17);
    } else { g.DrawString(L"  武器: 无", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr); ly += (REAL)(g_app->fontScale * 17); }

    if (pl.armor != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.armor), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🛡 防具: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
        ly += (REAL)(g_app->fontScale * 17);
    } else { g.DrawString(L"  防具: 无", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr); ly += (REAL)(g_app->fontScale * 17); }

    if (pl.mount_p1 != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.mount_p1), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🐎 +1坐骑: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
        ly += (REAL)(g_app->fontScale * 17);
    } else { g.DrawString(L"  +1坐骑: 无", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr); ly += (REAL)(g_app->fontScale * 17); }

    if (pl.mount_m1 != 0xFF) {
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.mount_m1), -1, cnBuf, 32);
        wsprintfW(eqBuf, L"🐎 -1坐骑: %s", cnBuf);
        g.DrawString(eqBuf, -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
        ly += (REAL)(g_app->fontScale * 17);
    } else { g.DrawString(L"  -1坐骑: 无", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr); ly += (REAL)(g_app->fontScale * 17); }

    // 分隔
    g.DrawLine(&sepPen, lx, ly, lx + pw - (REAL)(g_app->fontScale * 20), ly);
    ly += (REAL)(g_app->fontScale * 8);

    g.DrawString(L"—— 状态 ——", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr);
    ly += (REAL)(g_app->fontScale * 18);
    if (pl.is_loyal) {
        SolidBrush lb(AppState::COL_LOYAL);
        g.DrawString(L"✓ 已跳忠", -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &lb);
        ly += (REAL)(g_app->fontScale * 17);
    }
    if (pl.is_rebel) {
        SolidBrush rb(AppState::COL_LORD);
        g.DrawString(L"✗ 已跳反", -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &rb);
        ly += (REAL)(g_app->fontScale * 17);
    }
    if (pl.is_anti_mp) {
        SolidBrush ab(AppState::COL_SPY);
        g.DrawString(L"⚠ 类反猪", -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &ab);
        ly += (REAL)(g_app->fontScale * 17);
    }
    if (!pl.is_loyal && !pl.is_rebel && !pl.is_anti_mp) {
        g.DrawString(L"  身份未明", -1, &nf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &grBr);
        ly += (REAL)(g_app->fontScale * 17);
    }

    if (pl.delayed != 0xFF) {
        SolidBrush dBg(AppState::COL_TRICK);
        WCHAR dname[32];
        MultiByteToWideChar(CP_UTF8, 0, cardName(pl.delayed), -1, dname, 32);
        WCHAR dbuf[64]; wsprintfW(dbuf, L"⏳ 判定区: %s", dname);
        g.DrawString(dbuf, -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &dBg);
        ly += (REAL)(g_app->fontScale * 17);
    }

    g.DrawLine(&sepPen, lx, ly, lx + pw - (REAL)(g_app->fontScale * 20), ly);
    ly += (REAL)(g_app->fontScale * 8);

    WCHAR hcnt[32]; wsprintfW(hcnt, L"手牌: %d 张", (int)pl.hand.size());
    g.DrawString(hcnt, -1, &sf, RectF(lx, ly, pw - (REAL)(g_app->fontScale * 20), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
    ly += (REAL)(g_app->fontScale * 20);

    if (!pl.hand.empty()) {
        REAL mcw = (REAL)(g_app->fontScale * 28), mch = (REAL)(g_app->fontScale * 36);
        Font mcf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 7), FontStyleBold);
        StringFormat mcSf; mcSf.SetAlignment(StringAlignmentCenter); mcSf.SetLineAlignment(StringAlignmentCenter);
        int maxShow = (std::min)((int)pl.hand.size(), 6);
        for (int i = 0; i < maxShow; i++) {
            unsigned char ccId = pl.hand[i];
            CardColor ccol = cardColor(ccId);
            REAL mcx = lx + i * (mcw + (REAL)(g_app->fontScale * 3)), mcy = ly;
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
            Font mf(L"Microsoft YaHei", (REAL)(g_app->fontScale * 8));
            g.DrawString(more, -1, &mf, RectF(lx + maxShow * (mcw + (REAL)(g_app->fontScale * 3)), ly + (REAL)(g_app->fontScale * 8), (REAL)(g_app->fontScale * 24), (REAL)(g_app->fontScale * 16)), nullptr, &whBr);
        }
    }
}

static void drawGameOverOverlay(Graphics& g, int w, int h) {
    // 遮罩
    SolidBrush ov(Color(180, 0, 0, 0));
    g.FillRectangle(&ov, 0, 0, w, h);

    // GAME OVER 副标题
    Font subF(L"Microsoft YaHei", (REAL)(g_app->fontScale * 16), FontStyleBold);
    SolidBrush subBr(AppState::COL_TEXT_MUTED);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"GAME OVER", -1, &subF, RectF(0, (REAL)(h * 0.38), (REAL)w, (REAL)(g_app->fontScale * 30)), &sf, &subBr);

    // 胜利文字
    Font f(L"Microsoft YaHei", (REAL)(g_app->fontScale * 34), FontStyleBold);
    std::string res;
    if (g_app->mode == MODE_TEAM_BATTLE) {
        res = (g_app->teamBattle.winner() == TEAM_RED) ? "红队" : "蓝队";
    } else {
        res = g_app->engine.result();
    }
    WCHAR wres[64]; MultiByteToWideChar(CP_UTF8, 0, res.c_str(), -1, wres, 64);

    Color winCol = AppState::COL_TEXT_PRIMARY;
    if (res.find("主") != std::string::npos) winCol = AppState::COL_LORD;
    else if (res.find("忠") != std::string::npos) winCol = AppState::COL_LOYAL;
    else if (res.find("反") != std::string::npos) winCol = AppState::COL_REBEL;
    else if (res.find("内") != std::string::npos) winCol = AppState::COL_SPY;
    else if (res.find("红") != std::string::npos) winCol = AppState::COL_LORD;
    else if (res.find("蓝") != std::string::npos) winCol = AppState::COL_REBEL;

    SolidBrush tBr(winCol);
    WCHAR msg[128]; wsprintfW(msg, L"%s 胜利", wres);
    g.DrawString(msg, -1, &f, RectF(0, (REAL)(h * 0.42), (REAL)w, (REAL)(g_app->fontScale * 50)), &sf, &tBr);
}

// ==================== 工具栏自绘 ====================
void drawToolbar(HDC hdc, int w, int y) {
    int th = g_app->toolbarH;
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

    // 按钮布局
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
        Pen trackPen(AppState::COL_BORDER, 3.0f);
        g.DrawLine(&trackPen, x5, sliderCY, x5 + bw5, sliderCY);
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
        if (g_app->mode == MODE_TEAM_BATTLE) {
            if (g_app->teamBattle.isGameOver())
                wcscpy(statBuf, (g_app->teamBattle.winner() == TEAM_RED) ? L"红队胜利！" : L"蓝队胜利！");
            else
                if (g_app->devMode) {
                    int bestC = 0; double bestR = 0;
                    for (int i = 0; i < CHAR_STAT_COUNT; i++) {
                        if (g_app->charGames[i] > 0) {
                            double r = (double)g_app->charWins[i] / g_app->charGames[i] * 100;
                            if (r > bestR) { bestR = r; bestC = i; }
                        }
                    }
                    wsprintfW(statBuf, L"DEV·%dms·第%d轮 | %s %.0f%%(%d/%d)",
                        g_app->speedMs, g_app->teamBattle.roundNumber(),
                        charShortW((PigCharacter)(bestC+1)), bestR,
                        g_app->charWins[bestC], g_app->charGames[bestC]);
                } else {
                    wsprintfW(statBuf, L"斗猪猪 · 第%d轮", g_app->teamBattle.roundNumber());
                }
        } else if (g_app->engine.isGameOver()) {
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

// 无缓冲版工具栏（用于统一缓冲区）
void drawToolbarGdi(Graphics& g, int w, int th) {
    SolidBrush barBg(AppState::COL_TABLE);
    g.FillRectangle(&barBg, 0, 0, w, th);
    Pen topLine(AppState::COL_BORDER, 1.0f);
    g.DrawLine(&topLine, 0, 0, w, 0);

    int bh = th - 12;
    int by = (th - bh) / 2;
    int x1 = (int)(w * 0.012), x2 = (int)(w * 0.140), x3 = (int)(w * 0.245);
    int x4 = (int)(w * 0.350), x5 = (int)(w * 0.400), x6 = (int)(w * 0.595), x7 = (int)(w * 0.645);
    int bw1 = (int)(w * 0.115), bw2 = (int)(w * 0.090), bw3 = (int)(w * 0.090);
    int bw4 = (int)(w * 0.040), bw5 = (int)(w * 0.185), bw6 = (int)(w * 0.040), bw7 = w - x7 - 12;

    Font btnFont(L"Microsoft YaHei", (int)(bh * 0.38), FontStyleBold);
    StringFormat btnSf; btnSf.SetAlignment(StringAlignmentCenter); btnSf.SetLineAlignment(StringAlignmentCenter);

    { SolidBrush btnBg(AppState::COL_LORD);
        g.FillRectangle(&btnBg, x1, by, bw1, bh);
        SolidBrush btnText(AppState::COL_TEXT_PRIMARY);
        g.DrawString(g_app->running ? L"⏸ 暂停" : L"▶ 自动运行", -1, &btnFont, RectF((REAL)x1, (REAL)by, (REAL)bw1, (REAL)bh), &btnSf, &btnText); }
    { Pen btnPen(AppState::COL_BORDER, 1.0f); SolidBrush btnBg(AppState::COL_ELEVATED);
        g.FillRectangle(&btnBg, x2, by, bw2, bh); g.DrawRectangle(&btnPen, x2, by, bw2, bh);
        SolidBrush btnText(AppState::COL_TEXT_SECONDARY);
        g.DrawString(L"⏭ 单步", -1, &btnFont, RectF((REAL)x2, (REAL)by, (REAL)bw2, (REAL)bh), &btnSf, &btnText); }
    { Pen btnPen(AppState::COL_BORDER, 1.0f); SolidBrush btnBg(AppState::COL_ELEVATED);
        g.FillRectangle(&btnBg, x3, by, bw3, bh); g.DrawRectangle(&btnPen, x3, by, bw3, bh);
        SolidBrush btnText(AppState::COL_TEXT_SECONDARY);
        g.DrawString(L"↻ 重置", -1, &btnFont, RectF((REAL)x3, (REAL)by, (REAL)bw3, (REAL)bh), &btnSf, &btnText); }
    { SolidBrush lblBr(AppState::COL_TEXT_MUTED); Font lblFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        g.DrawString(L"速度:", -1, &lblFont, RectF((REAL)x4, (REAL)by, (REAL)bw4, (REAL)bh), &btnSf, &lblBr); }
    { int sliderCY = by + bh / 2; Pen trackPen(AppState::COL_BORDER, 3.0f);
        g.DrawLine(&trackPen, x5, sliderCY, x5 + bw5, sliderCY);
        double frac = (double)(g_app->speedMs - 200) / 1800;
        int dotX = x5 + (int)(bw5 * frac);
        SolidBrush dotBr(AppState::COL_BORDER_HI); g.FillEllipse(&dotBr, dotX - 5, sliderCY - 5, 10, 10); }
    { SolidBrush valBr(AppState::COL_TEXT_MUTED); Font valFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        WCHAR sbuf[16]; wsprintfW(sbuf, L"%dms", g_app->speedMs);
        g.DrawString(sbuf, -1, &valFont, RectF((REAL)x6, (REAL)by, (REAL)bw6, (REAL)bh), &btnSf, &valBr); }
    { SolidBrush statBr(AppState::COL_TEXT_MUTED); Font statFont(L"Microsoft YaHei", (int)(bh * 0.33), FontStyleBold);
        WCHAR statBuf[128];
        if (g_app->mode == MODE_TEAM_BATTLE) {
            if (g_app->teamBattle.isGameOver())
                wcscpy(statBuf, (g_app->teamBattle.winner() == TEAM_RED) ? L"红队胜利！" : L"蓝队胜利！");
            else
                if (g_app->devMode) {
                    int bestC = 0; double bestR = 0;
                    for (int i = 0; i < CHAR_STAT_COUNT; i++) {
                        if (g_app->charGames[i] > 0) {
                            double r = (double)g_app->charWins[i] / g_app->charGames[i] * 100;
                            if (r > bestR) { bestR = r; bestC = i; }
                        }
                    }
                    wsprintfW(statBuf, L"DEV·%dms·第%d轮 | %s %.0f%%(%d/%d)",
                        g_app->speedMs, g_app->teamBattle.roundNumber(),
                        charShortW((PigCharacter)(bestC+1)), bestR,
                        g_app->charWins[bestC], g_app->charGames[bestC]);
                } else {
                    wsprintfW(statBuf, L"斗猪猪 · 第%d轮", g_app->teamBattle.roundNumber());
                }
        } else if (g_app->engine.isGameOver()) {
            WCHAR wres[64]; MultiByteToWideChar(CP_UTF8, 0, g_app->engine.result().c_str(), -1, wres, 64);
            wsprintfW(statBuf, L"游戏结束! %s胜利", wres);
        } else if (!g_app->running) {
            wcscpy(statBuf, L"已暂停");
        } else {
            wsprintfW(statBuf, L"回合: 玩家%d | 牌堆: %d", g_app->engine.currentPlayer(), g_app->engine.cardPileSize());
        }
        g.DrawString(statBuf, -1, &statFont, RectF((REAL)x7, (REAL)by, (REAL)bw7, (REAL)bh), &btnSf, &statBr); }
}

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

// ==================== 完整帧渲染 ====================
void drawFrame(HDC hdc, int w, int h) {
    // 双缓冲
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h + g_app->toolbarH);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    Graphics g(memDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);

    // 清理过期动画
    ULONGLONG now = nowMs();
    g_app->arrows.erase(std::remove_if(g_app->arrows.begin(), g_app->arrows.end(),
        [now](const FlyArrow& a) { return now - a.birth > (ULONGLONG)a.lifeMs; }),
        g_app->arrows.end());
    g_app->cards.erase(std::remove_if(g_app->cards.begin(), g_app->cards.end(),
        [now](const CenterCard& c) { return now - c.birth > (ULONGLONG)c.lifeMs; }),
        g_app->cards.end());

    // ==== 绘制顺序 ====
    int pc = (g_app->mode == MODE_TEAM_BATTLE) ? 10 : g_app->engine.playerCount();

    drawBackground(g, w, h);

    // 类反标记连线（仅在经典模式）
    if (g_app->mode != MODE_TEAM_BATTLE) {
        for (int i = 1; i <= pc; i++) {
            const Player& pl = g_app->engine.player(i);
            if (!pl.alive || !pl.is_anti_mp) continue;
            PointF mp = playerPosF(1), tp = playerPosF(i);
            Pen dashPen(AppState::COL_ORANGE, 1.3f);
            dashPen.SetDashStyle(DashStyleDash);
            g.DrawLine(&dashPen, mp, tp);
        }
    }

    // 玩家
    for (int i = 1; i <= pc; i++) {
        drawPlayer(g, i);
        drawHandCards(g, i, h);
    }

    // 箭头
    drawArrows(g);

    // 中央卡片
    drawCenterCards(g);

    // 牌堆
    drawCardPile(g, h);

    // 日志
    drawLogPanel(g, w, h);

    // 悬停详情面板
    if (g_app->hoverPlayer > 0) drawPlayerDetail(g, g_app->hoverPlayer);

    // 游戏结束
    if (g_app->mode == MODE_TEAM_BATTLE ? g_app->teamBattle.isGameOver() : g_app->engine.isGameOver())
        drawGameOverOverlay(g, w, h);

    // 工具栏由 drawToolbar() 单独绘制

    // Blit
    BitBlt(hdc, 0, 0, w, h + g_app->toolbarH, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

// 无缓冲版（用于统一缓冲区绘制）
void drawFrameGdi(Graphics& g, int w, int h) {
    ULONGLONG now = nowMs();
    g_app->arrows.erase(std::remove_if(g_app->arrows.begin(), g_app->arrows.end(),
        [now](const FlyArrow& a) { return now - a.birth > (ULONGLONG)a.lifeMs; }),
        g_app->arrows.end());
    g_app->cards.erase(std::remove_if(g_app->cards.begin(), g_app->cards.end(),
        [now](const CenterCard& c) { return now - c.birth > (ULONGLONG)c.lifeMs; }),
        g_app->cards.end());

    int pc = (g_app->mode == MODE_TEAM_BATTLE) ? 10 : g_app->engine.playerCount();
    drawBackground(g, w, h);

    if (g_app->mode != MODE_TEAM_BATTLE) {
        for (int i = 1; i <= pc; i++) {
            const Player& pl = g_app->engine.player(i);
            if (!pl.alive || !pl.is_anti_mp) continue;
            PointF mp = playerPosF(1), tp = playerPosF(i);
            Pen dashPen(AppState::COL_ORANGE, 1.3f);
            dashPen.SetDashStyle(DashStyleDash);
            g.DrawLine(&dashPen, mp, tp);
        }
    }

    for (int i = 1; i <= pc; i++) {
        drawPlayer(g, i);
        drawHandCards(g, i, h);
    }
    drawArrows(g);
    drawCenterCards(g);
    drawCardPile(g, h);
    drawLogPanel(g, w, h);
    if (g_app->hoverPlayer > 0) drawPlayerDetail(g, g_app->hoverPlayer);
    if (g_app->mode == MODE_TEAM_BATTLE ? g_app->teamBattle.isGameOver() : g_app->engine.isGameOver())
        drawGameOverOverlay(g, w, h);
}
