#include "betting_system.h"
#include <cstdlib>
#include <algorithm>

// ==================== OddsCalculator ====================
int OddsCalculator::countSkills(PigCharacter c) const {
    // 所有角色都有技能（除原版）
    if (c == CHAR_NONE) return 0;
    return 2;  // 每角色2个技能
}

int OddsCalculator::countNegativeLocks(PigCharacter c) const {
    // 负面锁定技：自身有负面效果的锁定技
    switch (c) {
        case CHAR_CUIPI:    return 1;  // 脆皮
        case CHAR_QIMO:     return 1;  // 崩溃
        case CHAR_YUQIU:    return 1;  // 下网
        case CHAR_EE:       return 1;  // 好饿
        case CHAR_ZAOBA:    return 1;  // 早八
        case CHAR_DAGONG:   return 1;  // 猝死
        default:            return 0;
    }
}

int OddsCalculator::computePower(const PigCharacter team[5]) const {
    int power = 0;
    for (int i = 0; i < 5; i++) {
        PigCharacter c = team[i];
        power += charBaseHp(c);                // 基础体力值
        power += countSkills(c) * 2;           // 技能数量×2
        power -= countNegativeLocks(c) * 3;    // 负面锁定技×3
    }
    return power;
}

void OddsCalculator::calculate(const PigCharacter red[5], const PigCharacter blue[5]) {
    m_redPower  = computePower(red);
    m_bluePower = computePower(blue);

    // 浮动基数 = 战力差 / 10，保留一位小数
    double diff = abs(m_redPower - m_bluePower) / 10.0;
    diff = ((int)(diff * 10 + 0.5)) / 10.0;  // 四舍五入到1位小数

    // 红胜初始赔率
    double redBase = 1.8 + (m_redPower < m_bluePower ? diff : -diff);
    if (redBase < 1.1) redBase = 1.1;

    // 蓝胜初始赔率
    double blueBase = 1.8 + (m_bluePower < m_redPower ? diff : -diff);
    if (blueBase < 1.1) blueBase = 1.1;

    // 保留一位小数
    m_redInit  = ((int)(redBase * 10 + 0.5)) / 10.0;
    m_blueInit = ((int)(blueBase * 10 + 0.5)) / 10.0;
    m_redOdds  = m_redInit;
    m_blueOdds = m_blueInit;
    m_drawOdds = 5.0;
    m_totalBets = 0;
}

void OddsCalculator::updateOdds(int redTotalBet, int blueTotalBet) {
    int total = redTotalBet + blueTotalBet;
    if (total == 0) return;
    m_totalBets = total;

    // 新赔率 = 初始赔率 × (1 + (对方投注 - 己方投注) / 总投注)
    m_redOdds  = m_redInit  * (1.0 + (double)(blueTotalBet - redTotalBet) / total);
    m_blueOdds = m_blueInit * (1.0 + (double)(redTotalBet - blueTotalBet) / total);

    if (m_redOdds  < 1.1) m_redOdds  = 1.1;
    if (m_blueOdds < 1.1) m_blueOdds = 1.1;

    // 保留一位小数
    m_redOdds  = ((int)(m_redOdds  * 10 + 0.5)) / 10.0;
    m_blueOdds = ((int)(m_blueOdds * 10 + 0.5)) / 10.0;
}

// ==================== CharacterPicker ====================
void CharacterPicker::pick(PigCharacter red[5], PigCharacter blue[5]) {
    // 1. 从角色池（13个角色，含原版）随机选10个不重复
    PigCharacter pool[13];
    for (int i = 0; i < 13; i++)
        pool[i] = (PigCharacter)(i);  // CHAR_NONE(0), CHAR_CUIPI(1) ~ CHAR_DAGONG(12)

    // Fisher-Yates 洗牌
    for (int i = 0; i < 13; i++) {
        int j = rand() % 13;
        std::swap(pool[i], pool[j]);
    }

    // 2. 取前10个
    PigCharacter chosen[10];
    for (int i = 0; i < 10; i++)
        chosen[i] = pool[i];

    // 3. 再次洗牌10个，前5红后5蓝
    for (int i = 0; i < 10; i++) {
        int j = rand() % 10;
        std::swap(chosen[i], chosen[j]);
    }

    for (int i = 0; i < 5; i++) {
        red[i]  = chosen[i];
        blue[i] = chosen[i + 5];
    }

    // 4. 计算初始赔率
    m_odds.calculate(red, blue);
}
