// ====================================================================
//  猪国杀 SDL2 MVP — macOS/Linux/Windows portable entrypoint
// ====================================================================
#include <SDL.h>
#include <SDL_ttf.h>

#include "ai_engine.h"
#include "betting_system.h"
#include "cards.h"
#include "characters.h"
#include "game_engine.h"
#include "runtime_context.h"
#include "settlement.h"
#include "team_battle.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

GameRuntimeContext* g_runtime = nullptr;

namespace {

constexpr int kInitialWidth = 1150;
constexpr int kInitialHeight = 780;
constexpr int kToolbarHeight = 58;
constexpr int kLogPanelWidth = 330;
constexpr unsigned kSmokeSeeds[] = {1u, 2u, 3u, 5u, 8u, 13u, 21u, 34u, 55u, 89u};
constexpr PigCharacter kTeamCharacters[10] = {
    CHAR_CUIPI, CHAR_TIANYU, CHAR_QIMO, CHAR_DAOYUAN, CHAR_YUQIU,
    CHAR_QINGZHONG, CHAR_JIAHAO, CHAR_JIAXIN, CHAR_KUNKUN, CHAR_EE,
};

struct SdlFonts {
    TTF_Font* small = nullptr;
    TTF_Font* normal = nullptr;
    TTF_Font* title = nullptr;
};

struct SdlBattleSummary {
    bool ready = false;
    Team winner = TEAM_RED;
    BattleTitle title;
};

struct SdlActionEffect {
    bool active = false;
    int from = 0;
    int to = 0;
    unsigned char card = 0;
    bool hasCard = false;
    ActionInfo::Type type = ActionInfo::NONE;
    std::string msg;
    Uint32 birth = 0;
    int lifeMs = 1800;
};

struct SdlApp {
    GameEngine engine;
    TeamBattleEngine teamBattle;
    OddsCalculator odds;
    SdlBattleSummary summary;
    GameRuntimeContext runtime;
    bool running = false;
    int speedMs = 800;
    int width = kInitialWidth;
    int height = kInitialHeight;
    ActionInfo lastAction;
    SdlActionEffect lastEffect;
    Uint32 lastStepAt = 0;
};

SDL_Color rgb(Uint8 r, Uint8 g, Uint8 b, Uint8 a = 255) {
    return SDL_Color{r, g, b, a};
}

void setDrawColor(SDL_Renderer* renderer, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) {
    setDrawColor(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) {
    setDrawColor(renderer, color);
    SDL_RenderDrawRect(renderer, &rect);
}

void drawText(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
              int x, int y, SDL_Color color, int maxWidth = 0) {
    if (!font || text.empty()) return;
    SDL_Surface* surface = nullptr;
    if (maxWidth > 0)
        surface = TTF_RenderUTF8_Blended_Wrapped(font, text.c_str(), color, (Uint32)maxWidth);
    else
        surface = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surface) return;

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture) {
        SDL_Rect dst{x, y, surface->w, surface->h};
        SDL_RenderCopy(renderer, texture, nullptr, &dst);
        SDL_DestroyTexture(texture);
    }
    SDL_FreeSurface(surface);
}

void drawTextCentered(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                      const SDL_Rect& box, SDL_Color color) {
    if (!font || text.empty()) return;
    int tw = 0, th = 0;
    if (TTF_SizeUTF8(font, text.c_str(), &tw, &th) != 0) return;
    drawText(renderer, font, text, box.x + (box.w - tw) / 2, box.y + (box.h - th) / 2, color);
}

void fillCircle(SDL_Renderer* renderer, int cx, int cy, int radius, SDL_Color color) {
    setDrawColor(renderer, color);
    for (int dy = -radius; dy <= radius; ++dy) {
        int dx = (int)std::sqrt((double)(radius * radius - dy * dy));
        SDL_RenderDrawLine(renderer, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

SDL_Color identityColor(Identity id) {
    switch (id) {
        case ID_MP: return rgb(233, 69, 96);
        case ID_ZP: return rgb(22, 199, 154);
        case ID_FP: return rgb(66, 135, 245);
        case ID_NJ: return rgb(233, 168, 32);
    }
    return rgb(139, 148, 158);
}

const char* fontPath() {
    static const char* candidates[] = {
        "/System/Library/Fonts/STHeiti Medium.ttc",
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/Library/Fonts/Arial Unicode.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    };
    for (const char* path : candidates) {
        SDL_RWops* rw = SDL_RWFromFile(path, "rb");
        if (rw) {
            SDL_RWclose(rw);
            return path;
        }
    }
    return nullptr;
}

SdlFonts loadFonts() {
    SdlFonts fonts;
    const char* path = fontPath();
    if (!path) return fonts;
    fonts.small = TTF_OpenFont(path, 13);
    fonts.normal = TTF_OpenFont(path, 16);
    fonts.title = TTF_OpenFont(path, 23);
    return fonts;
}

void closeFonts(SdlFonts& fonts) {
    if (fonts.small) TTF_CloseFont(fonts.small);
    if (fonts.normal) TTF_CloseFont(fonts.normal);
    if (fonts.title) TTF_CloseFont(fonts.title);
    fonts = {};
}

bool isTeamMode(const SdlApp& app) {
    return app.runtime.mode == MODE_TEAM_BATTLE;
}

bool isCurrentGameOver(const SdlApp& app) {
    return isTeamMode(app) ? app.teamBattle.isGameOver() : app.engine.isGameOver();
}

int currentPlayerId(const SdlApp& app) {
    return isTeamMode(app) ? app.teamBattle.currentPlayer() : app.engine.currentPlayer();
}

int currentPlayerCount(const SdlApp& app) {
    return isTeamMode(app) ? app.teamBattle.playerCount() : app.engine.playerCount();
}

int currentCardCount(const SdlApp& app) {
    return isTeamMode(app) ? app.teamBattle.countAllCards() : app.engine.countAllCards();
}

std::string currentModeName(const SdlApp& app) {
    return isTeamMode(app) ? "团队模式" : "经典模式";
}

std::string currentResultText(const SdlApp& app) {
    if (isTeamMode(app)) {
        return app.teamBattle.winner() == TEAM_RED ? "红队胜利" : "蓝队胜利";
    }
    return app.engine.result();
}

bool actionShouldRenderEffect(const ActionInfo& action) {
    switch (action.type) {
        case ActionInfo::NONE:
        case ActionInfo::DRAW:
        case ActionInfo::TURN_START:
        case ActionInfo::TURN_END:
            return false;
        default:
            return true;
    }
}

bool actionUsuallyHasCard(ActionInfo::Type type) {
    switch (type) {
        case ActionInfo::HEAL:
        case ActionInfo::EQUIP:
        case ActionInfo::KILL:
        case ActionInfo::DODGE:
        case ActionInfo::DUEL:
        case ActionInfo::AREA_SPELL:
        case ActionInfo::WUXIE:
        case ActionInfo::DISMANTLE:
        case ActionInfo::STEAL:
        case ActionInfo::GARDEN:
        case ActionInfo::DELAYED:
            return true;
        default:
            return false;
    }
}

void recordActionEffect(SdlApp& app, const ActionInfo& action) {
    if (!actionShouldRenderEffect(action)) return;

    SdlActionEffect effect;
    effect.active = true;
    effect.from = action.from;
    effect.to = action.to;
    effect.card = action.card;
    effect.hasCard = actionUsuallyHasCard(action.type);
    effect.type = action.type;
    effect.msg = action.msg;
    effect.birth = SDL_GetTicks();
    app.lastEffect = effect;
}

void fillTeamRosters(const SdlApp& app, PigCharacter red[5], PigCharacter blue[5]) {
    for (int i = 0; i < 5; ++i) {
        red[i] = app.teamBattle.player(i + 1).character;
        blue[i] = app.teamBattle.player(i + 6).character;
    }
}

void refreshTeamOdds(SdlApp& app) {
    PigCharacter red[5], blue[5];
    fillTeamRosters(app, red, blue);
    app.odds.calculate(red, blue);
}

void updateTeamSummary(SdlApp& app) {
    if (!isTeamMode(app) || !app.teamBattle.isGameOver() || app.summary.ready) return;

    PigCharacter red[5], blue[5];
    fillTeamRosters(app, red, blue);
    SettlementManager settlement;
    app.summary.winner = app.teamBattle.winner();
    app.summary.title = settlement.generateTitle(
        app.summary.winner, red, blue,
        app.teamBattle.roundNumber(), app.teamBattle.recentLog());
    app.summary.ready = true;
}

void resetGame(SdlApp& app, GameMode mode) {
    app.runtime.mode = mode;
    app.runtime.devMode = false;
    app.runtime.teamBattle = (mode == MODE_TEAM_BATTLE) ? &app.teamBattle : nullptr;
    g_runtime = &app.runtime;
    app.summary = {};
    if (mode == MODE_TEAM_BATTLE) {
        app.teamBattle.initBattle(kTeamCharacters);
        refreshTeamOdds(app);
    } else {
        app.engine.initRandom();
    }
    app.running = false;
    app.lastAction = {};
    app.lastEffect = {};
    app.lastStepAt = SDL_GetTicks();
}

void resetGame(SdlApp& app) {
    resetGame(app, app.runtime.mode);
}

void toggleMode(SdlApp& app) {
    resetGame(app, isTeamMode(app) ? MODE_CLASSIC : MODE_TEAM_BATTLE);
}

void stepGame(SdlApp& app) {
    if (isCurrentGameOver(app)) {
        app.running = false;
        return;
    }

    ActionInfo action = isTeamMode(app) ? app.teamBattle.step() : app.engine.step();
    if (action.type != ActionInfo::NONE || !action.msg.empty()) {
        app.lastAction = action;
        recordActionEffect(app, action);
    }
    updateTeamSummary(app);
    if (isCurrentGameOver(app)) {
        app.running = false;
    }
}

std::vector<SDL_Point> playerPositions(const SdlApp& app) {
    int gameW = std::max(480, app.width - kLogPanelWidth);
    int gameH = std::max(360, app.height - kToolbarHeight);
    int n = app.engine.playerCount();
    double cx = gameW * 0.48;
    double cy = gameH * 0.47;
    double radius = std::min(gameW * 0.34, gameH * 0.34);

    std::vector<SDL_Point> pos;
    pos.reserve(n);
    for (int i = 0; i < n; ++i) {
        double angle = -M_PI / 2.0 + 2.0 * M_PI * i / n;
        pos.push_back(SDL_Point{
            (int)(cx + radius * std::cos(angle)),
            (int)(cy + radius * std::sin(angle)),
        });
    }
    return pos;
}

void drawPlayerNode(SDL_Renderer* renderer, const SdlFonts& fonts,
                    const Player& player, const std::string& label,
                    SDL_Point center, SDL_Color ringColor, bool current) {
    int radius = current ? 45 : 39;

    fillCircle(renderer, center.x, center.y, radius + 6, current ? rgb(240, 246, 252) : rgb(48, 54, 61));
    fillCircle(renderer, center.x, center.y, radius + 2, ringColor);
    fillCircle(renderer, center.x, center.y, radius, player.alive ? rgb(33, 38, 45) : rgb(55, 40, 45));

    SDL_Rect idBox{center.x - radius, center.y - 30, radius * 2, 22};
    drawTextCentered(renderer, fonts.normal, label, idBox, rgb(240, 246, 252));

    SDL_Rect nameBox{center.x - radius, center.y - 8, radius * 2, 22};
    drawTextCentered(renderer, fonts.small, charName(player.character), nameBox, rgb(201, 209, 217));

    std::string hp = player.alive
        ? "HP " + std::to_string(player.hp) + "/" + std::to_string(player.maxHp)
        : "阵亡";
    SDL_Rect hpBox{center.x - radius, center.y + 14, radius * 2, 20};
    drawTextCentered(renderer, fonts.small, hp, hpBox, player.alive ? rgb(22, 199, 154) : rgb(233, 69, 96));

    std::string hand = "手牌 " + std::to_string((int)player.hand.size());
    SDL_Rect handBox{center.x - radius, center.y + radius + 5, radius * 2, 18};
    drawTextCentered(renderer, fonts.small, hand, handBox, rgb(139, 148, 158));
}

void drawPlayer(SDL_Renderer* renderer, const SdlFonts& fonts,
                const SdlApp& app, int playerId, SDL_Point center) {
    const Player& player = app.engine.player(playerId);
    bool current = playerId == app.engine.currentPlayer();
    drawPlayerNode(renderer, fonts, player,
                   std::to_string(playerId) + " " + identityName(player.identity),
                   center, identityColor(player.identity), current);
}

void drawCurrentHand(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    int current = currentPlayerId(app);
    if (current <= 0 || current > currentPlayerCount(app)) return;

    const Player& player = isTeamMode(app) ? app.teamBattle.player(current) : app.engine.player(current);
    int gameW = std::max(480, app.width - kLogPanelWidth);
    int y = app.height - kToolbarHeight - 92;
    drawText(renderer, fonts.normal,
             (isTeamMode(app) ? "当前团队玩家手牌" : "当前玩家手牌"),
             22, y - 26, rgb(201, 209, 217));

    int shown = std::min((int)player.hand.size(), 8);
    for (int i = 0; i < shown; ++i) {
        unsigned char card = player.hand[i];
        SDL_Rect cardRect{22 + i * 76, y, 66, 78};
        fillRect(renderer, cardRect, rgb(240, 246, 252));
        drawRect(renderer, cardRect, rgb(48, 54, 61));
        drawTextCentered(renderer, fonts.small, cardName(card), cardRect, rgb(13, 17, 23));
    }

    if ((int)player.hand.size() > shown) {
        drawText(renderer, fonts.normal, "+" + std::to_string((int)player.hand.size() - shown),
                 22 + shown * 76, y + 25, rgb(201, 209, 217));
    }
    (void)gameW;
}

void drawLogPanel(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    int x = app.width - kLogPanelWidth;
    SDL_Rect panel{x, 0, kLogPanelWidth, app.height - kToolbarHeight};
    fillRect(renderer, panel, rgb(22, 27, 34));
    drawRect(renderer, panel, rgb(48, 54, 61));

    drawText(renderer, fonts.title, "游戏日志", x + 18, 18, rgb(240, 246, 252));
    std::string status;
    if (isTeamMode(app)) {
        status = app.teamBattle.isGameOver()
            ? "结果：" + currentResultText(app)
            : "团队：第" + std::to_string(app.teamBattle.roundNumber()) +
              "轮  玩家" + std::to_string(app.teamBattle.currentPlayer());
    } else {
        status = app.engine.isGameOver()
            ? "结果：" + app.engine.result()
            : "回合：玩家" + std::to_string(app.engine.currentPlayer()) +
              "  牌堆：" + std::to_string(app.engine.cardPileSize());
    }
    drawText(renderer, fonts.normal, status, x + 18, 52, rgb(201, 209, 217), kLogPanelWidth - 36);

    if (!app.lastAction.msg.empty()) {
        drawText(renderer, fonts.small, "最近：" + app.lastAction.msg, x + 18, 82,
                 rgb(233, 168, 32), kLogPanelWidth - 36);
    }

    const auto& log = isTeamMode(app) ? app.teamBattle.recentLog() : app.engine.recentLog();
    int y = 126;
    int lineH = 22;
    int maxLines = std::max(0, (panel.h - y - 16) / lineH);
    int start = std::max(0, (int)log.size() - maxLines);
    for (int i = start; i < (int)log.size(); ++i) {
        drawText(renderer, fonts.small, log[i], x + 18, y, rgb(201, 209, 217), kLogPanelWidth - 36);
        y += lineH;
    }
}

void drawToolbar(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    int y = app.height - kToolbarHeight;
    SDL_Rect bar{0, y, app.width, kToolbarHeight};
    fillRect(renderer, bar, rgb(22, 27, 34));
    drawRect(renderer, bar, rgb(48, 54, 61));

    SDL_Rect play{18, y + 10, 128, 38};
    SDL_Rect step{158, y + 10, 96, 38};
    SDL_Rect reset{266, y + 10, 96, 38};
    SDL_Rect mode{374, y + 10, 116, 38};
    fillRect(renderer, play, app.running ? rgb(233, 69, 96) : rgb(22, 199, 154));
    fillRect(renderer, step, rgb(33, 38, 45));
    fillRect(renderer, reset, rgb(33, 38, 45));
    fillRect(renderer, mode, isTeamMode(app) ? rgb(66, 135, 245) : rgb(33, 38, 45));
    drawRect(renderer, play, rgb(72, 79, 88));
    drawRect(renderer, step, rgb(72, 79, 88));
    drawRect(renderer, reset, rgb(72, 79, 88));
    drawRect(renderer, mode, rgb(72, 79, 88));
    drawTextCentered(renderer, fonts.normal, app.running ? "暂停 Space" : "运行 Space", play, rgb(240, 246, 252));
    drawTextCentered(renderer, fonts.normal, "单步 S", step, rgb(240, 246, 252));
    drawTextCentered(renderer, fonts.normal, "重置 R", reset, rgb(240, 246, 252));
    drawTextCentered(renderer, fonts.normal, isTeamMode(app) ? "团队 T" : "经典 T", mode, rgb(240, 246, 252));

    std::string speed = "速度 " + std::to_string(app.speedMs) + "ms  ↑/↓ 调整";
    drawText(renderer, fonts.normal, speed, 512, y + 18, rgb(201, 209, 217));
    drawText(renderer, fonts.small, "T 切换模式 · 当前：" + currentModeName(app),
             app.width - 320, y + 21, rgb(139, 148, 158));
}

void drawEmptyTeamSlot(SDL_Renderer* renderer, const SdlFonts& fonts, SDL_Point center,
                       const std::string& label, SDL_Color color) {
    fillCircle(renderer, center.x, center.y, 35, rgb(22, 27, 34));
    fillCircle(renderer, center.x, center.y, 31, rgb(13, 17, 23));
    SDL_Rect box{center.x - 45, center.y - 12, 90, 24};
    drawTextCentered(renderer, fonts.small, label + " 空位", box, color);
}

void drawTeamBoard(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    int gameW = std::max(520, app.width - kLogPanelWidth);
    int topY = 160;
    int bottomY = std::max(topY + 170, app.height - kToolbarHeight - 205);
    int left = 90;
    int right = std::max(left + 420, gameW - 90);
    double gap = (right - left) / 4.0;

    drawText(renderer, fonts.title, "红队", 22, topY - 18, rgb(233, 69, 96));
    drawText(renderer, fonts.title, "蓝队", 22, bottomY - 18, rgb(66, 135, 245));
    drawText(renderer, fonts.normal,
             "第" + std::to_string(app.teamBattle.roundNumber()) +
             "轮 · 当前玩家 " + std::to_string(app.teamBattle.currentPlayer()),
             22, 86, rgb(201, 209, 217));
    drawText(renderer, fonts.small,
             "红队战力 " + std::to_string(app.odds.redPower()) +
             " · 赔率 x" + std::to_string(app.odds.redOdds()).substr(0, 3),
             90, topY - 46, rgb(233, 69, 96));
    drawText(renderer, fonts.small,
             "蓝队战力 " + std::to_string(app.odds.bluePower()) +
             " · 赔率 x" + std::to_string(app.odds.blueOdds()).substr(0, 3),
             90, bottomY - 46, rgb(66, 135, 245));

    const auto& red = app.teamBattle.redSlots();
    const auto& blue = app.teamBattle.blueSlots();
    int current = app.teamBattle.currentPlayer();
    for (int i = 0; i < 5; ++i) {
        SDL_Point redPos{(int)(left + gap * i), topY};
        SDL_Point bluePos{(int)(left + gap * i), bottomY};
        int redId = red[i];
        int blueId = blue[i];

        if (redId > 0) {
            drawPlayerNode(renderer, fonts, app.teamBattle.player(redId),
                           "红" + std::to_string(i + 1) + " P" + std::to_string(redId),
                           redPos, rgb(233, 69, 96), redId == current);
        } else {
            drawEmptyTeamSlot(renderer, fonts, redPos, "红" + std::to_string(i + 1), rgb(233, 69, 96));
        }

        if (blueId > 0) {
            drawPlayerNode(renderer, fonts, app.teamBattle.player(blueId),
                           "蓝" + std::to_string(i + 1) + " P" + std::to_string(blueId),
                           bluePos, rgb(66, 135, 245), blueId == current);
        } else {
            drawEmptyTeamSlot(renderer, fonts, bluePos, "蓝" + std::to_string(i + 1), rgb(66, 135, 245));
        }
    }
}

SDL_Point teamSlotPosition(const SdlApp& app, Team team, int slotIndex) {
    int gameW = std::max(520, app.width - kLogPanelWidth);
    int topY = 160;
    int bottomY = std::max(topY + 170, app.height - kToolbarHeight - 205);
    int left = 90;
    int right = std::max(left + 420, gameW - 90);
    double gap = (right - left) / 4.0;
    return SDL_Point{(int)(left + gap * slotIndex), team == TEAM_RED ? topY : bottomY};
}

SDL_Point playerCenter(const SdlApp& app, int playerId) {
    if (isTeamMode(app)) {
        const auto& red = app.teamBattle.redSlots();
        const auto& blue = app.teamBattle.blueSlots();
        for (int i = 0; i < 5; ++i) {
            if (red[i] == playerId) return teamSlotPosition(app, TEAM_RED, i);
            if (blue[i] == playerId) return teamSlotPosition(app, TEAM_BLUE, i);
        }
        if (playerId >= 1 && playerId <= 5) return teamSlotPosition(app, TEAM_RED, playerId - 1);
        if (playerId >= 6 && playerId <= 10) return teamSlotPosition(app, TEAM_BLUE, playerId - 6);
    } else if (playerId >= 1 && playerId <= app.engine.playerCount()) {
        auto positions = playerPositions(app);
        return positions[playerId - 1];
    }

    int gameW = std::max(480, app.width - kLogPanelWidth);
    int gameH = std::max(360, app.height - kToolbarHeight);
    return SDL_Point{gameW / 2, gameH / 2};
}

void drawArrow(SDL_Renderer* renderer, SDL_Point from, SDL_Point to, SDL_Color color) {
    double dx = (double)(to.x - from.x);
    double dy = (double)(to.y - from.y);
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0) return;

    double ux = dx / len;
    double uy = dy / len;
    SDL_Point start{(int)(from.x + ux * 48.0), (int)(from.y + uy * 48.0)};
    SDL_Point end{(int)(to.x - ux * 48.0), (int)(to.y - uy * 48.0)};

    setDrawColor(renderer, color);
    for (int off = -2; off <= 2; ++off) {
        SDL_RenderDrawLine(renderer, start.x, start.y + off, end.x, end.y + off);
    }

    double angle = std::atan2((double)(end.y - start.y), (double)(end.x - start.x));
    double left = angle + M_PI * 0.82;
    double right = angle - M_PI * 0.82;
    SDL_Point head1{(int)(end.x + std::cos(left) * 20.0), (int)(end.y + std::sin(left) * 20.0)};
    SDL_Point head2{(int)(end.x + std::cos(right) * 20.0), (int)(end.y + std::sin(right) * 20.0)};
    for (int off = -1; off <= 1; ++off) {
        SDL_RenderDrawLine(renderer, end.x, end.y + off, head1.x, head1.y + off);
        SDL_RenderDrawLine(renderer, end.x, end.y + off, head2.x, head2.y + off);
    }
}

std::string effectTitle(const SdlActionEffect& effect) {
    if (effect.hasCard) return std::string("【") + cardName(effect.card) + "】";
    switch (effect.type) {
        case ActionInfo::DAMAGE: return "伤害效果";
        case ActionInfo::DIE: return "阵亡";
        default: return "卡牌效果";
    }
}

void drawActionEffect(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    const SdlActionEffect& effect = app.lastEffect;
    if (!effect.active) return;

    Uint32 now = SDL_GetTicks();
    Uint32 age = now - effect.birth;
    if (age > (Uint32)effect.lifeMs) return;

    double t = (double)age / effect.lifeMs;
    Uint8 alpha = (Uint8)std::max(60, (int)(230 - t * 120));
    SDL_Color arrowColor = rgb(233, 168, 32, alpha);

    bool targeted = effect.from > 0 && effect.to > 0 && effect.from != effect.to;
    SDL_Point labelPos;
    if (targeted) {
        SDL_Point from = playerCenter(app, effect.from);
        SDL_Point to = playerCenter(app, effect.to);
        drawArrow(renderer, from, to, arrowColor);
        labelPos = SDL_Point{(from.x + to.x) / 2, (from.y + to.y) / 2 - 24};
    } else {
        int gameW = std::max(480, app.width - kLogPanelWidth);
        int gameH = std::max(360, app.height - kToolbarHeight);
        labelPos = SDL_Point{gameW / 2, gameH / 2 - 60};
    }

    std::string title = effectTitle(effect);
    std::string route;
    if (targeted) {
        route = "玩家" + std::to_string(effect.from) + " → 玩家" + std::to_string(effect.to);
    } else if (effect.from > 0) {
        route = "玩家" + std::to_string(effect.from) + " 发动";
    } else {
        route = "全场效果";
    }

    SDL_Rect box{labelPos.x - 145, labelPos.y - 26, 290, 78};
    fillRect(renderer, box, rgb(22, 27, 34, alpha));
    drawRect(renderer, box, rgb(233, 168, 32, alpha));
    drawTextCentered(renderer, fonts.normal, title, SDL_Rect{box.x + 8, box.y + 8, box.w - 16, 24}, rgb(240, 246, 252));
    drawTextCentered(renderer, fonts.small, route, SDL_Rect{box.x + 8, box.y + 33, box.w - 16, 20}, rgb(233, 168, 32));
    if (!effect.msg.empty()) {
        drawText(renderer, fonts.small, effect.msg, box.x + 12, box.y + 56, rgb(201, 209, 217), box.w - 24);
    }
}

void drawTeamSummary(SDL_Renderer* renderer, const SdlFonts& fonts,
                     const SdlApp& app, const SDL_Rect& overlay) {
    if (!isTeamMode(app) || !app.summary.ready) {
        drawTextCentered(renderer, fonts.title, "游戏结束：" + currentResultText(app), overlay, rgb(240, 246, 252));
        return;
    }

    drawText(renderer, fonts.title, "游戏结束：" + currentResultText(app),
             overlay.x + 24, overlay.y + 18, rgb(240, 246, 252), overlay.w - 48);
    drawText(renderer, fonts.normal, app.summary.title.mainTitle,
             overlay.x + 24, overlay.y + 56, rgb(233, 168, 32), overlay.w - 48);
    drawText(renderer, fonts.small, app.summary.title.subTitle,
             overlay.x + 24, overlay.y + 86, rgb(201, 209, 217), overlay.w - 48);
    drawText(renderer, fonts.small, "MVP：" + app.summary.title.mvpName,
             overlay.x + 24, overlay.y + 116, rgb(139, 148, 158), overlay.w - 48);
}

void drawFrame(SDL_Renderer* renderer, const SdlFonts& fonts, const SdlApp& app) {
    fillRect(renderer, SDL_Rect{0, 0, app.width, app.height}, rgb(13, 17, 23));

    drawText(renderer, fonts.title, "猪国杀 SDL2 · " + currentModeName(app), 22, 18, rgb(240, 246, 252));
    drawText(renderer, fonts.normal, "Space 运行/暂停 · S 单步 · R 重置 · T 切换 · ↑/↓ 调速 · Esc 退出",
             22, 50, rgb(139, 148, 158));

    if (isTeamMode(app)) {
        drawTeamBoard(renderer, fonts, app);
    } else {
        auto positions = playerPositions(app);
        for (int i = 0; i < (int)positions.size(); ++i) {
            drawPlayer(renderer, fonts, app, i + 1, positions[i]);
        }
    }

    drawActionEffect(renderer, fonts, app);
    drawCurrentHand(renderer, fonts, app);
    drawLogPanel(renderer, fonts, app);
    drawToolbar(renderer, fonts, app);

    if (isCurrentGameOver(app)) {
        int overlayH = isTeamMode(app) ? 160 : 100;
        SDL_Rect overlay{90, app.height / 2 - overlayH / 2, std::max(360, app.width - kLogPanelWidth - 180), overlayH};
        fillRect(renderer, overlay, rgb(33, 38, 45, 238));
        drawRect(renderer, overlay, rgb(233, 168, 32));
        drawTeamSummary(renderer, fonts, app, overlay);
    }
}

void handleKey(SdlApp& app, SDL_Keycode key) {
    switch (key) {
        case SDLK_SPACE:
            if (!isCurrentGameOver(app)) app.running = !app.running;
            break;
        case SDLK_s:
            stepGame(app);
            break;
        case SDLK_r:
            resetGame(app);
            break;
        case SDLK_t:
            toggleMode(app);
            break;
        case SDLK_UP:
            app.speedMs = std::max(50, app.speedMs - 100);
            break;
        case SDLK_DOWN:
            app.speedMs = std::min(2000, app.speedMs + 100);
            break;
        default:
            break;
    }
}

void handleClick(SdlApp& app, int x, int y) {
    int toolbarY = app.height - kToolbarHeight;
    if (y < toolbarY) return;
    if (x >= 18 && x <= 146) {
        if (!isCurrentGameOver(app)) app.running = !app.running;
    } else if (x >= 158 && x <= 254) {
        stepGame(app);
    } else if (x >= 266 && x <= 362) {
        resetGame(app);
    } else if (x >= 374 && x <= 490) {
        toggleMode(app);
    }
}

void logSmokeFailure(unsigned seed, GameMode mode, int step, const SdlApp& app) {
    SDL_Log("Smoke failed: mode=%s seed=%u step=%d players=%d cards=%d expected=%d gameOver=%d",
            mode == MODE_TEAM_BATTLE ? "team" : "classic",
            seed, step,
            currentPlayerCount(app), currentCardCount(app), DECK_SIZE,
            isCurrentGameOver(app) ? 1 : 0);
    const auto& log = isTeamMode(app) ? app.teamBattle.recentLog() : app.engine.recentLog();
    int start = std::max(0, (int)log.size() - 8);
    for (int i = start; i < (int)log.size(); ++i) {
        SDL_Log("Smoke recent: %s", log[i].c_str());
    }
}

bool runSmokeScenario(unsigned seed, GameMode mode) {
    SdlApp app;
    std::srand(seed);
    resetGame(app, mode);
    int maxSteps = (mode == MODE_TEAM_BATTLE) ? 140 : 80;
    for (int i = 0; i < maxSteps && !isCurrentGameOver(app); ++i) {
        stepGame(app);
        bool cardsOk = isTeamMode(app)
            ? app.teamBattle.countAllCards() == DECK_SIZE
            : app.engine.countAllCards() == DECK_SIZE;
        if (!cardsOk) {
            logSmokeFailure(seed, mode, i + 1, app);
            return false;
        }
    }

    bool playerCountOk = mode == MODE_TEAM_BATTLE
        ? app.teamBattle.playerCount() == 10
        : (app.engine.playerCount() >= 5 && app.engine.playerCount() <= 10);
    bool cardsOk = isTeamMode(app)
        ? app.teamBattle.countAllCards() == DECK_SIZE
        : app.engine.countAllCards() == DECK_SIZE;
    bool ok = playerCountOk && cardsOk;
    if (!ok) {
        logSmokeFailure(seed, mode, maxSteps, app);
    }
    return ok;
}

int runSmokeTest() {
    if (SDL_Init(SDL_INIT_TIMER) != 0) {
        SDL_Log("SDL timer init failed: %s", SDL_GetError());
        return 1;
    }

    bool ok = true;
    for (unsigned seed : kSmokeSeeds) {
        if (!runSmokeScenario(seed, MODE_CLASSIC) ||
            !runSmokeScenario(seed, MODE_TEAM_BATTLE)) {
            ok = false;
            break;
        }
    }

    SDL_Quit();
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    std::srand((unsigned)std::time(nullptr));

    if (argc > 1 && std::string(argv[1]) == "--smoke-test") {
        return runSmokeTest();
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    if (TTF_Init() != 0) {
        SDL_Log("TTF_Init failed: %s", TTF_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "猪国杀 SDL2 MVP",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        kInitialWidth, kInitialHeight,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    SdlFonts fonts = loadFonts();
    if (!fonts.normal) {
        SDL_Log("No usable font found for Chinese text.");
    }

    SdlApp app;
    resetGame(app);

    bool quit = false;
    while (!quit) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                quit = true;
            } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                app.width = event.window.data1;
                app.height = event.window.data2;
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_ESCAPE) quit = true;
                else handleKey(app, event.key.keysym.sym);
            } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
                handleClick(app, event.button.x, event.button.y);
            }
        }

        Uint32 now = SDL_GetTicks();
        if (app.running && now - app.lastStepAt >= (Uint32)app.speedMs) {
            stepGame(app);
            app.lastStepAt = now;
        }

        drawFrame(renderer, fonts, app);
        SDL_RenderPresent(renderer);
    }

    closeFonts(fonts);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
