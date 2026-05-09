#pragma once
#include "characters.h"

// ==================== 赔率计算器 ====================
class OddsCalculator {
public:
    // 输入红蓝队各5个角色，计算初始赔率
    void calculate(const PigCharacter red[5], const PigCharacter blue[5]);

    // 根据投注流更新赔率
    void updateOdds(int redTotalBet, int blueTotalBet);

    double redOdds()  const { return m_redOdds; }
    double blueOdds() const { return m_blueOdds; }
    double drawOdds() const { return m_drawOdds; }
    int    redPower() const { return m_redPower; }
    int    bluePower() const { return m_bluePower; }

private:
    int computePower(const PigCharacter team[5]) const;
    int countSkills(PigCharacter c) const;
    int countNegativeLocks(PigCharacter c) const;

    double m_redOdds   = 1.8;
    double m_blueOdds  = 1.8;
    double m_drawOdds  = 5.0;
    double m_redInit   = 1.8;
    double m_blueInit  = 1.8;
    int    m_redPower  = 0;
    int    m_bluePower = 0;
    int    m_totalBets = 0;
};

// ==================== 抽将器 ====================
class CharacterPicker {
public:
    // 从角色池随机抽10个不重复角色，均分红蓝队，返回初始赔率
    void pick(/*out*/ PigCharacter red[5], /*out*/ PigCharacter blue[5]);
    const OddsCalculator& odds() const { return m_odds; }

private:
    OddsCalculator m_odds;
};
