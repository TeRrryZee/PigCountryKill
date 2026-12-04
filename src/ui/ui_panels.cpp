#include "ui/d2d_renderer.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

#include "core/cards.h"
#include "core/characters.h"
#include "core/versions.h"
#include "team/betting_system.h"

namespace pig::ui {

namespace {

std::string fmtOdds(int32_t tenths) {
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + "x";
}

std::string fmtCoinsLocal(int64_t coins) {
    std::string s = std::to_string(coins);
    if (s.size() <= 3) return s;
    std::string out;
    int cnt = 0;
    for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
        if (cnt > 0 && cnt % 3 == 0 && s[static_cast<size_t>(i)] != '-') out.push_back(',');
        out.push_back(s[static_cast<size_t>(i)]);
        ++cnt;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

RgbaColor logAccent(EventType et) {
    switch (et) {
        case EventType::PlayKill:
        case EventType::Damage:
        case EventType::Die:
        case EventType::Duel:
        case EventType::AreaSpell:
        case EventType::FireAttack:   return theme::kCinnabar;
        case EventType::Heal:
        case EventType::Garden:       return theme::kJade;
        case EventType::Dodge:
        case EventType::Wuxie:        return theme::kIndigo;
        case EventType::SkillTrigger:
        case EventType::ChainLink:
        case EventType::DelayedJudge: return theme::kPlum;
        case EventType::Equip:
        case EventType::MatchEnd:     return theme::kAmber;
        default:                      return theme::kTextMuted;
    }
}

} // namespace

void D2DRenderer::drawSidebarLog(ID2D1RenderTarget* rt, const AppUiState& state) {
    const RectDip& sb = state.layout.sidebarRect;
    fillRoundRect(rt, sb, 0.0f, theme::kPanelLacquer);
    setBrush(rt, theme::kGoldDim);
    rt->DrawLine(D2D1::Point2F(sb.x, sb.y), D2D1::Point2F(sb.x, sb.bottom()), sharedBrush_.get(), 1.0f);

    // 侧栏标题
    const RectDip hdr = { sb.x + 12.0f, sb.y + 8.0f, sb.w - 24.0f, 24.0f };
    drawText(rt, state.mode == MatchMode::TeamBattle ? L"实时战报 · 文字直播" : L"实时战报",
             hdr, fmtHeading_.get(), theme::kGoldBright);

    const std::wstring followTag = state.autoFollowLog ? L"自动滚底" : L"手动翻阅";
    drawText(rt, followTag, hdr, fmtTiny_.get(), state.autoFollowLog ? theme::kJade : theme::kAmber,
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    setBrush(rt, theme::kBorderSubtle);
    rt->DrawLine(D2D1::Point2F(sb.x + 10.0f, sb.y + 36.0f),
                 D2D1::Point2F(sb.right() - 10.0f, sb.y + 36.0f), sharedBrush_.get(), 1.0f);

    // 战报滚动视口（严格裁剪防溢出）
    const RectDip& vp = state.layout.logViewport;
    rt->PushAxisAlignedClip(toRectF(vp), D2D1_ANTIALIAS_MODE_ALIASED);

    const float rowH = 26.0f;
    const float totalH = static_cast<float>(state.logLines.size()) * rowH;
    const float maxScroll = std::max(0.0f, totalH - vp.h);
    const float scrollY = state.autoFollowLog ? maxScroll : std::clamp(state.logScrollDip, 0.0f, maxScroll);

    const size_t firstIdx = static_cast<size_t>(std::max(0.0f, std::floor(scrollY / rowH)));
    const size_t visibleCnt = static_cast<size_t>(std::ceil(vp.h / rowH)) + 2;
    const size_t endIdx = std::min(state.logLines.size(), firstIdx + visibleCnt);

    for (size_t i = firstIdx; i < endIdx; ++i) {
        const auto& line = state.logLines[i];
        const float y = vp.y + static_cast<float>(i) * rowH - scrollY;
        const RectDip rowRc = { vp.x, y + 1.0f, vp.w - 6.0f, rowH - 2.0f };

        if (i % 2 == 1) {
            fillRoundRect(rt, rowRc, 4.0f, hexColor(0x1B202C, 0.45f));
        }

        // 左侧语义色条
        const RectDip bar = { rowRc.x + 2.0f, rowRc.y + 5.0f, 3.0f, rowRc.h - 10.0f };
        fillRoundRect(rt, bar, 1.5f, logAccent(line.type));

        const RectDip txtRc = { rowRc.x + 10.0f, rowRc.y, rowRc.w - 12.0f, rowRc.h };
        drawText(rt, utf8ToW(line.text), txtRc, fmtSmall_.get(),
                 line.highlight ? theme::kGoldBright : theme::kTextPrimary);
    }

    // 滚动条指示器
    if (maxScroll > 1.0f) {
        const float thumbH = std::max(24.0f, vp.h * (vp.h / totalH));
        const float thumbY = vp.y + (scrollY / maxScroll) * (vp.h - thumbH);
        const RectDip thumb = { vp.right() - 4.0f, thumbY, 3.0f, thumbH };
        fillRoundRect(rt, thumb, 1.5f, theme::kGoldDim);
    }

    rt->PopAxisAlignedClip();
}

void D2DRenderer::drawBettingPanel(ID2D1RenderTarget* rt, const AppUiState& state) {
    const RectDip& bp = state.layout.bettingPanel;
    if (bp.w < 100.0f || bp.h < 100.0f) return;

    fillRoundRect(rt, bp, 10.0f, hexColor(0x14171F, 0.96f));
    drawRoundRect(rt, bp, 10.0f, theme::kGoldPrimary, 1.4f);
    drawGildedCornerOrnaments(rt, bp, 10.0f, theme::kGoldBright);

    const auto& br = state.teamSession.betting();
    const auto& od = br.odds();
    const double rem = br.remainingSec();

    // 标题与真实 steady_clock 倒计时
    const RectDip hdr = { bp.x + 12.0f, bp.y + 8.0f, bp.w - 24.0f, 22.0f };
    drawText(rt, L"斗猪猪押注大厅", hdr, fmtHeading_.get(), theme::kGoldBright);

    std::ostringstream tss;
    tss << "封盘倒计时 " << std::fixed << std::setprecision(1) << rem << "s";
    drawText(rt, utf8ToW(tss.str()), hdr, fmtSmall_.get(),
             (rem <= 10.0) ? theme::kCinnabar : theme::kAmber,
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // 倒计时进度条
    const RectDip progBg = { bp.x + 12.0f, bp.y + 33.0f, bp.w - 24.0f, 5.0f };
    fillRoundRect(rt, progBg, 2.5f, theme::kSurfaceCard);
    const float frac = static_cast<float>(std::clamp(rem / kBettingWindowSec, 0.0, 1.0));
    fillRoundRect(rt, { progBg.x, progBg.y, progBg.w * frac, progBg.h }, 2.5f,
                  (rem <= 10.0) ? theme::kCinnabar : theme::kGoldPrimary);

    // 红蓝奖池拔河条
    const int64_t redPool  = br.totalRedBets();
    const int64_t bluePool = br.totalBlueBets();
    const int64_t sumPool  = redPool + bluePool;
    const float redRatio = (sumPool > 0) ? static_cast<float>(redPool) / static_cast<float>(sumPool) : 0.5f;

    const RectDip poolTxt = { bp.x + 12.0f, bp.y + 42.0f, bp.w - 24.0f, 16.0f };
    drawText(rt, utf8ToW("红池 " + fmtCoinsLocal(redPool)), poolTxt, fmtTiny_.get(), theme::kCinnabar);
    drawText(rt, utf8ToW("蓝池 " + fmtCoinsLocal(bluePool)), poolTxt, fmtTiny_.get(), theme::kIndigo,
             DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const RectDip tugBg = { bp.x + 12.0f, bp.y + 60.0f, bp.w - 24.0f, 6.0f };
    fillRoundRect(rt, tugBg, 3.0f, theme::kIndigo);
    fillRoundRect(rt, { tugBg.x, tugBg.y, tugBg.w * redRatio, tugBg.h }, 3.0f, theme::kCinnabar);

    // 选边与实时整数十分之一赔率卡片
    auto drawSideBtn = [&](HitId id, BetChoice ch, const std::string& title, int32_t oddsT, RgbaColor accent) {
        for (const auto& hz : state.layout.hitZones) {
            if (hz.id != id) continue;
            const bool sel = (state.selectedBetSide == ch);
            const bool hov = (state.hoveredHit == id);
            RgbaColor bg = sel ? accent : (hov ? theme::kSurfaceHover : theme::kSurfaceCard);
            if (sel) bg.a = 0.30f;
            fillRoundRect(rt, hz.rect, 6.0f, bg);
            drawRoundRect(rt, hz.rect, 6.0f, sel ? theme::kGoldBright : accent, sel ? 1.8f : 1.0f);

            const RectDip topR = { hz.rect.x, hz.rect.y + 3.0f, hz.rect.w, hz.rect.h * 0.45f };
            const RectDip botR = { hz.rect.x, hz.rect.y + hz.rect.h * 0.46f, hz.rect.w, hz.rect.h * 0.50f };
            drawText(rt, utf8ToW(title), topR, fmtSmall_.get(), theme::kTextPrimary,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            drawText(rt, utf8ToW(fmtOdds(oddsT)), botR, fmtHeading_.get(), theme::kGoldBright,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
    };

    drawSideBtn(HitId::BetSideRed,  BetChoice::Red,  "红队胜", od.redOddsTenths(),  theme::kCinnabar);
    drawSideBtn(HitId::BetSideBlue, BetChoice::Blue, "蓝队胜", od.blueOddsTenths(), theme::kIndigo);
    drawSideBtn(HitId::BetSideDraw, BetChoice::Draw, "平局",   od.drawOddsTenths(), theme::kAmber);

    // 筹码档位按钮
    auto drawChip = [&](HitId id, const std::string& label, int64_t val) {
        for (const auto& hz : state.layout.hitZones) {
            if (hz.id != id) continue;
            const bool sel = (val > 0 && state.selectedStake == val);
            const bool hov = (state.hoveredHit == id);
            fillRoundRect(rt, hz.rect, 5.0f, sel ? theme::kAmberSoft : (hov ? theme::kSurfaceHover : theme::kSurfaceCard));
            drawRoundRect(rt, hz.rect, 5.0f, sel ? theme::kGoldBright : theme::kBorderSubtle, sel ? 1.4f : 1.0f);
            drawText(rt, utf8ToW(label), hz.rect, fmtSmall_.get(),
                     sel ? theme::kGoldBright : theme::kTextPrimary,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
    };

    drawChip(HitId::BetChip100,   "100",   100);
    drawChip(HitId::BetChip500,   "500",   500);
    drawChip(HitId::BetChip1000,  "1000",  1000);
    drawChip(HitId::BetChipAllIn, "全压",  -1);

    // 确认锁单 & 提前开战按钮
    const bool alreadyBet = br.hasPlayerBet();
    for (const auto& hz : state.layout.hitZones) {
        if (hz.id == HitId::BetBtnConfirm) {
            const RgbaColor bg = alreadyBet ? theme::kJadeSoft : theme::kGoldPrimary;
            const RgbaColor fg = alreadyBet ? theme::kJade : theme::kBgObsidian;
            fillRoundRect(rt, hz.rect, 6.0f, bg);
            drawRoundRect(rt, hz.rect, 6.0f, alreadyBet ? theme::kJade : theme::kGoldBright, 1.3f);
            std::string label;
            if (alreadyBet && br.playerBetRecord()) {
                const auto* pb = br.playerBetRecord();
                label = std::string("已锁 ") + betChoiceName(pb->choice) + " " +
                        fmtCoinsLocal(pb->amount) + " @" + fmtOdds(pb->lockedOddsTenths);
            } else {
                label = std::string("锁定 ") + betChoiceName(state.selectedBetSide) + " " +
                        fmtCoinsLocal(state.selectedStake);
            }
            drawText(rt, utf8ToW(label), hz.rect, fmtSmall_.get(), fg,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        } else if (hz.id == HitId::BetBtnStartNow) {
            const bool hov = (state.hoveredHit == HitId::BetBtnStartNow);
            fillRoundRect(rt, hz.rect, 6.0f, hov ? theme::kCinnabar : theme::kCinnabarSoft);
            drawRoundRect(rt, hz.rect, 6.0f, theme::kCinnabar, 1.2f);
            drawText(rt, L"立即开战", hz.rect, fmtSmall_.get(), theme::kTextPrimary,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    // 底部实时预计派彩与限额提示
    const int32_t previewOdds = od.oddsTenthsFor(state.selectedBetSide);
    const int64_t estPayout = OddsCalculator::computePayout(state.selectedStake, previewOdds);
    const RectDip foot = { bp.x + 12.0f, bp.bottom() - 26.0f, bp.w - 24.0f, 20.0f };
    const std::string footTxt = "预计赢取 " + fmtCoinsLocal(estPayout) + " 币  |  当前余额 " +
                                fmtCoinsLocal(state.wallet.balance());
    drawText(rt, utf8ToW(footTxt), foot, fmtTiny_.get(), theme::kTextSecondary,
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void D2DRenderer::drawDanmakuOverlay(ID2D1RenderTarget* rt, const AppUiState& state) {
    const RectDip& cs = state.layout.centerStage;
    if (cs.w < 100.0f) return;

    // 严格裁剪在中央弹幕通道区，绝不遮挡两侧英雄卡片
    const RectDip clipRc = { cs.x, state.layout.danmakuLanes[0].y - 2.0f,
                             cs.w, state.layout.danmakuLanes[kDanmakuLaneCount - 1].bottom() - state.layout.danmakuLanes[0].y + 4.0f };
    rt->PushAxisAlignedClip(toRectF(clipRc), D2D1_ANTIALIAS_MODE_ALIASED);

    for (const auto& dm : state.danmaku) {
        const size_t laneIdx = static_cast<size_t>(std::clamp(dm.lane, 0, kDanmakuLaneCount - 1));
        const RectDip& laneRc = state.layout.danmakuLanes[laneIdx];
        const std::string full = "[" + dm.speaker + "] " + dm.text;
        const std::wstring wfull = utf8ToW(full);
        const float estW = std::clamp(static_cast<float>(wfull.size()) * 10.0f + 28.0f, 132.0f, cs.w * 0.94f);
        const float px = laneRc.x + dm.xNorm * laneRc.w;
        const RectDip pill = { px, laneRc.y + 1.0f, estW, laneRc.h - 2.0f };

        RgbaColor border = theme::kGoldDim;
        if (dm.choice == BetChoice::Red) border = theme::kCinnabar;
        else if (dm.choice == BetChoice::Blue) border = theme::kIndigo;
        else if (dm.choice == BetChoice::Draw) border = theme::kAmber;

        fillRoundRect(rt, pill, 12.0f, hexColor(0x0F131C, 0.88f));
        drawRoundRect(rt, pill, 12.0f, border, 1.0f);
        drawText(rt, utf8ToW(full), { pill.x + 8.0f, pill.y, pill.w - 16.0f, pill.h },
                 fmtTiny_.get(), theme::kTextPrimary);
    }

    rt->PopAxisAlignedClip();
}

void D2DRenderer::drawInspectorDrawer(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am) {
    const int pid = state.inspectorPlayerId();
    const PlayerSnapshotView* target = nullptr;
    for (const auto& pv : state.snapshot.players) {
        if (pv.pub.id == pid) {
            target = &pv;
            break;
        }
    }
    if (!target) return;

    const RectDip rc = state.layout.computeInspectorRect(pid);
    fillRoundRect(rt, rc, 10.0f, hexColor(0x121620, 0.97f));
    drawRoundRect(rt, rc, 10.0f, theme::kGoldPrimary, 1.6f);
    drawGildedCornerOrnaments(rt, rc, 10.0f, theme::kGoldBright);

    const CharacterDef& cd = charDef(target->pub.character);
    const RgbaColor accent = (state.mode == MatchMode::TeamBattle)
                                 ? (target->pub.team == TeamId::Red ? theme::kCinnabar : theme::kIndigo)
                                 : theme::kGoldPrimary;

    // 顶部头像 + 称号 + 战绩指标
    drawCircularAvatar(rt, rc.x + 36.0f, rc.y + 36.0f, 24.0f, target->pub.character, accent, !target->pub.alive, am);
    const RectDip nameR = { rc.x + 68.0f, rc.y + 10.0f, rc.w - 82.0f, 22.0f };
    drawText(rt, utf8ToW(std::string("#") + std::to_string(target->pub.id) + " " + cd.name + " · " + cd.title),
             nameR, fmtHeading_.get(), theme::kGoldBright);

    const RectDip metaR = { rc.x + 68.0f, rc.y + 34.0f, rc.w - 82.0f, 20.0f };
    const std::string meta = "体力 " + std::to_string(target->pub.hp) + "/" + std::to_string(target->pub.maxHp) +
                             "  |  伤害 " + std::to_string(target->accumDamage) +
                             "  |  击杀 " + std::to_string(target->accumKills) +
                             (state.pinnedPlayer == pid ? "  [已钉选]" : "");
    drawText(rt, utf8ToW(meta), metaR, fmtTiny_.get(), theme::kTextSecondary);

    setBrush(rt, theme::kGoldDim);
    rt->DrawLine(D2D1::Point2F(rc.x + 12.0f, rc.y + 66.0f),
                 D2D1::Point2F(rc.right() - 12.0f, rc.y + 66.0f), sharedBrush_.get(), 1.0f);

    // 完整双技能说明（DirectWrite 自动换行，经极端长文本测试绝不越界）
    const RectDip sk1Rc = { rc.x + 12.0f, rc.y + 72.0f, rc.w - 24.0f, 52.0f };
    const std::string sk1 = std::string("【") + cd.skill1Name + "】" + cd.skill1Desc;
    drawText(rt, utf8ToW(sk1), sk1Rc, fmtSmall_.get(), theme::kTextPrimary,
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);

    const RectDip sk2Rc = { rc.x + 12.0f, rc.y + 128.0f, rc.w - 24.0f, 52.0f };
    const std::string sk2 = std::string("【") + cd.skill2Name + "】" + cd.skill2Desc;
    drawText(rt, utf8ToW(sk2), sk2Rc, fmtSmall_.get(), theme::kTextSecondary,
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);

    // 手牌与装备摘要
    setBrush(rt, theme::kBorderSubtle);
    rt->DrawLine(D2D1::Point2F(rc.x + 12.0f, rc.bottom() - 46.0f),
                 D2D1::Point2F(rc.right() - 12.0f, rc.bottom() - 46.0f), sharedBrush_.get(), 1.0f);

    std::string handStr = "手牌(" + std::to_string(target->hand.size()) + "): ";
    for (size_t i = 0; i < target->hand.size() && i < 8; ++i) {
        if (i > 0) handStr += " ";
        handStr += cardName(target->hand[i]);
    }
    if (target->hand.size() > 8) handStr += " ...";
    const RectDip handRc = { rc.x + 12.0f, rc.bottom() - 42.0f, rc.w - 24.0f, 34.0f };
    drawText(rt, utf8ToW(handStr), handRc, fmtTiny_.get(), theme::kGoldPrimary,
             DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
}

void D2DRenderer::drawSettlementModal(ID2D1RenderTarget* rt, const AppUiState& state, AssetManager& am) {
    fillRoundRect(rt, { 0.0f, 0.0f, state.layout.widthDip, state.layout.heightDip }, 0.0f, theme::kModalScrim);

    const RectDip& m = state.layout.modalRect;
    fillRoundRect(rt, m, 12.0f, theme::kPanelLacquer);
    drawRoundRect(rt, m, 12.0f, theme::kGoldPrimary, 2.0f);
    drawGildedCornerOrnaments(rt, m, 16.0f, theme::kGoldBright);

    const auto& fin = state.lastFinalization;

    // 顶部胜负横幅
    const RectDip titleRc = { m.x + 24.0f, m.y + 18.0f, m.w - 48.0f, 30.0f };
    drawText(rt, utf8ToW(fin.title.mainTitle.empty() ? state.snapshot.resultText : fin.title.mainTitle),
             titleRc, fmtTitle_.get(), theme::kGoldBright,
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    const RectDip subRc = { m.x + 24.0f, m.y + 50.0f, m.w - 48.0f, 22.0f };
    drawText(rt, utf8ToW(fin.title.subTitle), subRc, fmtBody_.get(), theme::kTextSecondary,
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // MVP 聚光卡
    const RectDip mvpCard = { m.x + 28.0f, m.y + 84.0f, m.w - 56.0f, 84.0f };
    fillRoundRect(rt, mvpCard, 8.0f, theme::kSurfaceCard);
    drawRoundRect(rt, mvpCard, 8.0f, theme::kGoldDim, 1.2f);
    drawCircularAvatar(rt, mvpCard.x + 48.0f, mvpCard.centerY(), 30.0f, fin.title.mvpChar, theme::kGoldBright, false, am);
    drawText(rt, utf8ToW("本场 MVP  ·  " + fin.title.mvpName),
             { mvpCard.x + 92.0f, mvpCard.y + 16.0f, mvpCard.w - 108.0f, 24.0f },
             fmtHeading_.get(), theme::kGoldBright);
    const std::string mvpMeta = "回合数 " + std::to_string(state.snapshot.round) +
                                "  |  总步数 " + std::to_string(state.snapshot.totalSteps) +
                                "  |  规则版本 v" + std::to_string(RULESET_VERSION);
    drawText(rt, utf8ToW(mvpMeta), { mvpCard.x + 92.0f, mvpCard.y + 44.0f, mvpCard.w - 108.0f, 22.0f },
             fmtSmall_.get(), theme::kTextSecondary);

    // 玩家押注账本结算单
    const RectDip ledger = { m.x + 28.0f, m.y + 182.0f, m.w - 56.0f, m.h - 246.0f };
    fillRoundRect(rt, ledger, 8.0f, hexColor(0x0E1119, 0.92f));
    drawRoundRect(rt, ledger, 8.0f, theme::kBorderSubtle, 1.0f);

    drawText(rt, L"本局押注与 WAL 账本结算明细", { ledger.x + 14.0f, ledger.y + 8.0f, ledger.w - 28.0f, 22.0f },
             fmtHeading_.get(), theme::kGoldPrimary);

    float rowY = ledger.y + 38.0f;
    int shown = 0;
    for (const auto& sr : fin.settleRecords) {
        if (sr.gamblerId != 0 && shown >= 7) continue;
        const RectDip rr = { ledger.x + 14.0f, rowY, ledger.w - 28.0f, 24.0f };
        if (sr.gamblerId == 0) {
            fillRoundRect(rt, rr, 4.0f, theme::kAmberSoft);
        }
        const std::string left = sr.name + "  押" + betChoiceName(sr.choice) + " " +
                                 fmtCoinsLocal(sr.betAmount) + " @" + fmtOdds(sr.lockedOddsTenths);
        std::string right;
        RgbaColor rCol = theme::kTextMuted;
        if (sr.refunded) {
            right = "作废退款 +" + fmtCoinsLocal(sr.payout);
            rCol = theme::kAmber;
        } else if (sr.won) {
            right = "派彩 +" + fmtCoinsLocal(sr.payout);
            rCol = theme::kJade;
        } else {
            right = "未中奖 0";
            rCol = theme::kCinnabar;
        }
        drawText(rt, utf8ToW(left), rr, fmtSmall_.get(), sr.gamblerId == 0 ? theme::kGoldBright : theme::kTextPrimary);
        drawText(rt, utf8ToW(right), rr, fmtSmall_.get(), rCol,
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        rowY += 26.0f;
        ++shown;
    }

    const RectDip balLine = { m.x + 28.0f, m.bottom() - 48.0f, m.w * 0.48f, 30.0f };
    drawText(rt, utf8ToW("钱包余额：" + fmtCoinsLocal(state.wallet.balance()) + " 猪猪币"),
             balLine, fmtHeading_.get(), theme::kGoldBright);

    // 底部按钮
    for (const auto& hz : state.layout.hitZones) {
        if (hz.id == HitId::ModalNextMatch) {
            fillRoundRect(rt, hz.rect, 6.0f, theme::kGoldPrimary);
            drawRoundRect(rt, hz.rect, 6.0f, theme::kGoldBright, 1.3f);
            drawText(rt, L"再来一局", hz.rect, fmtSmall_.get(), theme::kBgObsidian,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        } else if (hz.id == HitId::ModalClose) {
            fillRoundRect(rt, hz.rect, 6.0f, theme::kSurfaceCard);
            drawRoundRect(rt, hz.rect, 6.0f, theme::kBorderSubtle, 1.1f);
            drawText(rt, L"关闭 (Esc)", hz.rect, fmtSmall_.get(), theme::kTextPrimary,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}

void D2DRenderer::drawStatsModal(ID2D1RenderTarget* rt, const AppUiState& state) {
    fillRoundRect(rt, { 0.0f, 0.0f, state.layout.widthDip, state.layout.heightDip }, 0.0f, theme::kModalScrim);

    const RectDip& m = state.layout.modalRect;
    fillRoundRect(rt, m, 12.0f, theme::kPanelLacquer);
    drawRoundRect(rt, m, 12.0f, theme::kGoldPrimary, 2.0f);
    drawGildedCornerOrnaments(rt, m, 16.0f, theme::kGoldBright);

    const auto& sd = state.stats.data();
    const RectDip hdr = { m.x + 22.0f, m.y + 14.0f, m.w - 44.0f, 28.0f };
    drawText(rt, utf8ToW("5v5 斗猪猪战绩榜 (Ruleset v" + std::to_string(RULESET_VERSION) + " 独立隔离)"),
             hdr, fmtTitle_.get(), theme::kGoldBright);

    const std::string tot = "总场次 " + std::to_string(sd.totalMatches) +
                            "  |  红胜 " + std::to_string(sd.redWins) +
                            "  |  蓝胜 " + std::to_string(sd.blueWins) +
                            "  |  平局 " + std::to_string(sd.draws);
    drawText(rt, utf8ToW(tot), { m.x + 22.0f, m.y + 44.0f, m.w - 44.0f, 22.0f },
             fmtSmall_.get(), theme::kTextSecondary);

    // 12 角色数据表与胜率条
    float y = m.y + 74.0f;
    const float rowH = 29.0f;
    for (int i = 1; i < CHAR_COUNT; ++i) {
        const auto& e = sd.chars[static_cast<size_t>(i)];
        const double wr = (e.games > 0) ? (100.0 * static_cast<double>(e.wins) / static_cast<double>(e.games)) : 0.0;
        const double avgDmg = (e.games > 0) ? (static_cast<double>(e.damage) / static_cast<double>(e.games)) : 0.0;

        const RectDip rowRc = { m.x + 20.0f, y, m.w - 40.0f, rowH - 3.0f };
        if (i % 2 == 0) fillRoundRect(rt, rowRc, 4.0f, hexColor(0x1B202C, 0.55f));

        drawText(rt, utf8ToW(charName(static_cast<PigCharacter>(i))),
                 { rowRc.x + 8.0f, rowRc.y, 90.0f, rowRc.h }, fmtSmall_.get(), theme::kTextPrimary);

        const float barX = rowRc.x + 106.0f;
        const float barW = std::max(120.0f, rowRc.w - 310.0f);
        const RectDip barBg = { barX, rowRc.centerY() - 5.0f, barW, 10.0f };
        fillRoundRect(rt, barBg, 5.0f, theme::kBgObsidian);
        const float fillW = barW * static_cast<float>(std::clamp(wr / 100.0, 0.0, 1.0));
        fillRoundRect(rt, { barBg.x, barBg.y, fillW, barBg.h }, 5.0f,
                      (wr >= 52.0) ? theme::kJade : ((wr >= 45.0) ? theme::kGoldPrimary : theme::kCinnabar));

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << wr << "% (" << e.wins << "/" << e.games
            << ")  场均伤 " << avgDmg;
        drawText(rt, utf8ToW(oss.str()), { barBg.right() + 12.0f, rowRc.y, 190.0f, rowRc.h },
                 fmtTiny_.get(), theme::kTextSecondary);

        y += rowH;
    }

    for (const auto& hz : state.layout.hitZones) {
        if (hz.id == HitId::ModalClose) {
            fillRoundRect(rt, hz.rect, 6.0f, theme::kGoldPrimary);
            drawRoundRect(rt, hz.rect, 6.0f, theme::kGoldBright, 1.2f);
            drawText(rt, L"关闭 (P / Esc)", hz.rect, fmtSmall_.get(), theme::kBgObsidian,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}

void D2DRenderer::drawBannerAndToast(ID2D1RenderTarget* rt, const AppUiState& state) {
    // WAL 中间帧损坏红警横幅（永不静默吞账）
    if (!state.walWarningBanner.empty()) {
        const RectDip banner = { state.layout.arenaRect.x + 16.0f, state.layout.topBar.bottom() + 8.0f,
                                 state.layout.arenaRect.w - 32.0f, 34.0f };
        fillRoundRect(rt, banner, 6.0f, hexColor(0x521218, 0.96f));
        drawRoundRect(rt, banner, 6.0f, theme::kCinnabar, 1.5f);
        drawText(rt, utf8ToW(state.walWarningBanner), banner, fmtSmall_.get(), theme::kTextPrimary,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    // 底部轻提示 Toast（如“F5 已热重载素材”、“已导出回放”、“救济豆 +2000 已到账”）
    if (!state.toastText.empty() && state.toastAgeSec > 0.0) {
        const float alpha = static_cast<float>(std::clamp(state.toastAgeSec / 0.4, 0.0, 1.0));
        const float tw = std::min(460.0f, state.layout.arenaRect.w - 40.0f);
        const RectDip tr = { state.layout.arenaRect.centerX() - tw * 0.5f,
                             state.layout.bottomBar.y - 44.0f, tw, 32.0f };
        RgbaColor bg = theme::kPanelLacquer; bg.a = 0.94f * alpha;
        RgbaColor bd = theme::kGoldBright;   bd.a = alpha;
        RgbaColor fg = theme::kGoldBright;   fg.a = alpha;
        fillRoundRect(rt, tr, 16.0f, bg);
        drawRoundRect(rt, tr, 16.0f, bd, 1.2f);
        drawText(rt, utf8ToW(state.toastText), tr, fmtSmall_.get(), fg,
                 DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

} // namespace pig::ui
