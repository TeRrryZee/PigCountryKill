#include "team/commentary.h"

#include <array>
#include <vector>

#include "core/cards.h"
#include "core/rng.h"

namespace pig {

namespace {

template <size_t N>
std::string pickFrom(std::mt19937_64& rng, const std::array<std::string, N>& lines) {
    return lines[static_cast<size_t>(randBounded(rng, N))];
}

template <size_t N>
std::string pickLiteral(std::mt19937_64& rng, const std::array<const char*, N>& lines) {
    return std::string(lines[static_cast<size_t>(randBounded(rng, N))]);
}

} // namespace

std::string BattleCommentary::cardDesc(CardId cardId) {
    if (cardId >= DECK_SIZE) return "";
    const char* name = cardName(cardId);
    const Suit s = cardSuit(cardId);
    const char* suitStr = "";
    switch (s) {
        case SUIT_HEART:   suitStr = "♥"; break;
        case SUIT_SPADE:   suitStr = "♠"; break;
        case SUIT_DIAMOND: suitStr = "♦"; break;
        case SUIT_CLUB:    suitStr = "♣"; break;
    }
    return std::string(suitStr) + "【" + name + "】";
}

std::string BattleCommentary::characterQuote(PigCharacter c, std::mt19937_64& rng) const {
    switch (c) {
        case CHAR_CUIPI:
            return pickLiteral<4>(rng, {"一碰就碎！", "别碰我……啊！碎了。", "好脆好脆。", "碰一下就散架了！"});
        case CHAR_TIANYU:
            return pickLiteral<4>(rng, {"舔一舔，扭一扭。", "芋头真香！", "再泡一泡？", "这颗芋头不错。"});
        case CHAR_QIMO:
            return pickLiteral<4>(rng, {"重点！这都是重点！", "一周一学期，一晚一本书。", "考完就忘。", "别问了，我没复习。"});
        case CHAR_DAOYUAN:
            return pickLiteral<4>(rng, {"收到。", "已读不回。", "请假条批了。", "组织纪律性！"});
        case CHAR_YUQIU:
            return pickLiteral<4>(rng, {"姿势一百分，落点零分。", "又菜又爱玩！", "看我扣杀——诶？", "下网了……"});
        case CHAR_QINGZHONG:
            return pickLiteral<4>(rng, {"举重若轻！", "避重就轻？不。", "拎不清了！", "轻重自知。"});
        case CHAR_JIAHAO:
            return pickLiteral<4>(rng, {"是嘉豪！不是家豪！", "你叫对了吗？", "名字都叫不对？", "嘉豪，谢谢。"});
        case CHAR_JIAXIN:
            return pickLiteral<4>(rng, {"我不是嘉豪！", "你俩能不能别整天被认错。", "叫错了，罚你！", "看清楚名字。"});
        case CHAR_KUNKUN:
            return pickLiteral<4>(rng, {"zzzZZZ……", "别吵，再睡五分钟。", "电量1%……", "啊？点名了？"});
        case CHAR_EE:
            return pickLiteral<4>(rng, {"又饿了。", "吃饱了才有力气打架！", "今日第八餐。", "干饭时间到！"});
        case CHAR_ZAOBA:
            return pickLiteral<4>(rng, {"起床气攒满了！", "怨气比鬼重。", "七点五十了！", "谁也别惹我。"});
        case CHAR_DAGONG:
            return pickLiteral<4>(rng, {"再拼一单就下班。", "没得感情的牛马。", "活全归我。", "天怎么亮了？"});
        default:
            return "";
    }
}

std::string BattleCommentary::generate(const GameEvent& ev,
                                       PigCharacter actorChar,
                                       const std::string& actorLabel,
                                       const std::string& targetLabel,
                                       std::mt19937_64& rng) const {
    const std::string card   = cardDesc(ev.cardId);
    const std::string actor  = actorLabel.empty() ? "" : ("【" + actorLabel + "】");
    const std::string target = targetLabel.empty() ? "" : ("【" + targetLabel + "】");

    switch (ev.type) {
        case EventType::Draw:
            return actor + pickLiteral<4>(rng, {
                "摸牌，补充手牌中……",
                "手牌来了！看看是什么。",
                "抽牌，运气不错。",
                "摸到了一张好牌？"
            });

        case EventType::PlayKill: {
            const std::array<std::string, 8> lines = {
                "对" + target + "打出" + card + "！吃我一刀！",
                "眼神锁定" + target + "，" + card + "呼啸而出！",
                "的" + card + "直取" + target + "要害！",
                "发动" + card + "，杀意已决！",
                "怒吼一声，" + card + "斩向" + target + "！",
                "手起牌落，" + card + "朝" + target + "飞去！",
                "抓住破绽，" + card + "直刺" + target + "！",
                "毫不留情，" + card + "劈向" + target + "！"
            };
            std::string msg = actor + pickFrom(rng, lines);
            if (actorChar != CHAR_NONE && randBounded(rng, 4) == 0) {
                msg += " 「" + characterQuote(actorChar, rng) + "」";
            }
            return msg;
        }

        case EventType::Dodge:
            return actor + pickLiteral<3>(rng, {
                "身形一晃，顺手交闪避开攻击！",
                "极限走位！这一刀落空了。",
                "潇洒出闪，毫发无伤！"
            });

        case EventType::Duel: {
            const std::array<std::string, 4> lines = {
                "向" + target + "发起决斗！来啊，互相伤害！",
                "拍案而起，" + card + "——" + target + "，一决生死！",
                "瞪着" + target + "：敢接招吗？" + card + "！",
                "热血上头，" + card + "，跟" + target + "拼了！"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::Heal: {
            const std::array<std::string, 6> lines = {
                "吃下一颗" + card + "，体力回复！",
                "舔了舔" + card + "，感觉好多了。",
                "使用" + card + "，血量+" + std::to_string(ev.amount > 0 ? ev.amount : 1) + "！",
                "摸出" + card + "，及时回血！",
                "嚼着" + card + "，体力慢慢恢复……",
                "一口吞下" + card + "，精神焕发！"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::Equip: {
            const std::array<std::string, 4> lines = {
                "装备了" + card + "，战斗力提升！",
                "穿上" + card + "，有备无患。",
                "拿起" + card + "，武装到牙齿！",
                "换上" + card + "，这波稳了。"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::AreaSpell:
            if (card.find("南蛮") != std::string::npos) {
                return actor + pickLiteral<3>(rng, {
                    "释放南蛮入侵！全场慌乱，速速出杀！",
                    "南蛮来袭！所有人——拔刀！",
                    "象兵压境，南蛮入侵！"
                });
            }
            if (card.find("万箭") != std::string::npos) {
                return actor + pickLiteral<3>(rng, {
                    "放出万箭齐发！快闪！",
                    "万箭齐发——箭雨覆盖全场！",
                    "漫天箭雨，万箭齐发！"
                });
            }
            return actor + "发动" + card + "，全场受到影响！";

        case EventType::Damage: {
            std::string msg = target + pickLiteral<6>(rng, {
                "受到了伤害，HP下降！",
                "哎哟！掉血了。",
                "被击中！体力不支……",
                "惨叫一声，血条减少。",
                "防御不及，硬吃了这一击。",
                "闷哼一声，扣血。"
            });
            if (ev.amount > 1) {
                msg += " (-" + std::to_string(ev.amount) + "HP)";
            }
            if (ev.isFriendlySplash) {
                msg += " [连环/群伤波及]";
            }
            return msg;
        }

        case EventType::LoseHp:
            return target + "体力流失 -" + std::to_string(ev.amount > 0 ? ev.amount : 1) + "！";

        case EventType::Die: {
            const std::array<std::string, 3> lines = {
                target + "阵亡！退出战场……",
                target + "倒下了！战斗不能。",
                target + "含恨离场！"
            };
            return pickFrom(rng, lines);
        }

        case EventType::Dismantle: {
            const std::array<std::string, 4> lines = {
                "对" + target + "使用" + card + "，拆掉了一张牌！",
                "嘿嘿，" + card + "——" + target + "的牌没了！",
                "过河拆桥！" + target + "损失一张牌。",
                "顺手拆掉" + target + "的关键牌。"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::Steal: {
            const std::array<std::string, 4> lines = {
                "对" + target + "使用" + card + "，顺手牵羊！",
                "嘿嘿，" + target + "的牌归我了——" + card + "。",
                "牵羊成功！从" + target + "处获得一张牌。",
                "神不知鬼不觉，" + card + "牵走一张。"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::Garden:
            return actor + pickLiteral<3>(rng, {
                "发动桃园结义！全体回复体力！",
                "桃园里种满了桃！大家都有份。",
                "义薄云天！桃园结义，全体回血！"
            });

        case EventType::DelayedPlace: {
            const std::array<std::string, 3> lines = {
                "贴出" + card + "，静待判定……",
                "阴险一笑，挂上" + card + "。",
                "延时生效——" + card + "已挂在判定区。"
            };
            return actor + pickFrom(rng, lines);
        }

        case EventType::Wuxie: {
            const std::array<std::string, 3> lines = {
                actor + "打出无懈可击！" + card + "被抵消了！",
                "无懈可击！" + actor + "及时出手，化险为夷。",
                "「无懈！」" + actor + "一声断喝，锦囊失效。"
            };
            return pickFrom(rng, lines);
        }

        case EventType::SkillTrigger: {
            std::string msg = ev.text.empty() ? (actor + "发动技能【" + ev.skillTag + "】") : ev.text;
            if (actorChar != CHAR_NONE && randBounded(rng, 2) == 0) {
                const std::string q = characterQuote(actorChar, rng);
                if (!q.empty()) msg += " 「" + q + "」";
            }
            return msg;
        }

        case EventType::FireAttack:
            return actor + "对" + target + "发动火攻，火势熊熊！";

        case EventType::ChainLink:
            return actor + "抛出铁索连环，局势瞬间紧张！";

        case EventType::WineBuff:
            return actor + "仰头饮酒，下一次【杀】威力倍增！";

        case EventType::TurnStart:
            return "── " + actor + "的回合开始 ──";

        case EventType::TurnEnd:
            return "── " + actor + "回合结束 ──";

        default:
            return ev.text;
    }
}

} // namespace pig
