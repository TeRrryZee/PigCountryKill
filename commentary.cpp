#include "commentary.h"
#include "characters.h"
#include <cstdlib>

// 随机选一句台词
static const char* pick(int n, const char* lines[]) { return lines[rand() % n]; }

// 获取角色梗台词
[[maybe_unused]] static const char* charFlavor(PigCharacter c, int context) {
    (void)context;
    // context: 0=攻击 1=受伤 2=回复 3=死亡 4=得意
    switch (c) {
        case CHAR_CUIPI:
            return pick(4, (const char*[]){"一碰就碎！","别碰我……啊！碎了。","好脆好脆。","碰一下就散架了！"});
        case CHAR_TIANYU:
            return pick(4, (const char*[]){"舔一舔，扭一扭。","芋头真香！","再泡一泡？","这颗芋头不错。"});
        case CHAR_QIMO:
            return pick(4, (const char*[]){"重点！这都是重点！","一周一学期，一晚一本书。","考完就忘。","别问了，我没复习。"});
        case CHAR_DAOYUAN:
            return pick(4, (const char*[]){"收到。","已读不回。","请假条批了。","组织纪律性！"});
        case CHAR_YUQIU:
            return pick(4, (const char*[]){"姿势一百分，落点零分。","又菜又爱玩！","看我扣杀——诶？","下网了……"});
        case CHAR_QINGZHONG:
            return pick(4, (const char*[]){"举重若轻！","避重就轻？不。","拎不清了！","轻重自知。"});
        case CHAR_JIAHAO:
            return pick(4, (const char*[]){"是嘉豪！不是家豪！","你叫对了吗？","名字都叫不对？","嘉豪，谢谢。"});
        case CHAR_JIAXIN:
            return pick(4, (const char*[]){"我不是嘉豪！","你俩能不能别整天被认错。","叫错了，罚你！","看清楚名字。"});
        case CHAR_KUNKUN:
            return pick(4, (const char*[]){"zzzZZZ……","别吵，再睡五分钟。","电量1%……","啊？点名了？"});
        case CHAR_EE:
            return pick(4, (const char*[]){"又饿了。","吃饱了才有力气打架！","今日第八餐。","干饭时间到！"});
        case CHAR_ZAOBA:
            return pick(4, (const char*[]){"起床气攒满了！","怨气比鬼重。","七点五十了！","谁也别惹我。"});
        case CHAR_DAGONG:
            return pick(4, (const char*[]){"再拼一单就下班。","没得感情的牛马。","活全归我。","天怎么亮了？"});
        default:
            return "";
    }
}

std::string BattleCommentary::cardDesc(unsigned char cardId) {
    if (cardId == 0) return "";
    const char* name = cardName(cardId);
    Suit s = cardSuit(cardId);
    const char* suitStr;
    switch (s) {
        case SUIT_HEART:   suitStr = "♥"; break;
        case SUIT_SPADE:   suitStr = "♠"; break;
        case SUIT_DIAMOND: suitStr = "♦"; break;
        case SUIT_CLUB:    suitStr = "♣"; break;
        default:           suitStr = ""; break;
    }
    return std::string(suitStr) + "【" + name + "】";
}

std::string BattleCommentary::generate(const char* actorName, const char* targetName,
                                       unsigned char cardId, const ActionInfo& ai) {
    std::string card = cardDesc(cardId);
    std::string actor = std::string("【") + actorName + "】";
    std::string target = targetName ? std::string("【") + targetName + "】" : "";

    switch (ai.type) {
        case ActionInfo::DRAW:
            return actor + pick(4, (const char*[]){
                "摸牌，补充手牌中……",
                "手牌来了！看看是什么。",
                "抽牌，运气不错。",
                "摸到了一张好牌？"});

        case ActionInfo::KILL: {
            return actor + pick(8, (const char*[]){
                (std::string("对") + target + "打出" + card + "！吃我一刀！").c_str(),
                (std::string("眼神锁定") + target + "，" + card + "呼啸而出！").c_str(),
                (std::string("的") + card + "直取" + target + "要害！").c_str(),
                (std::string("发动") + card + "，杀意已决！").c_str(),
                (std::string("怒吼一声，") + card + "斩向" + target + "！").c_str(),
                (std::string("手起牌落，") + card + "朝" + target + "飞去！").c_str(),
                (std::string("抓住破绽，") + card + "直刺" + target + "！").c_str(),
                (std::string("毫不留情，") + card + "劈向" + target + "！").c_str(),
            });}

        case ActionInfo::DUEL:
            return actor + pick(4, (const char*[]){
                (std::string("向") + target + "发起决斗！来啊，互相伤害！").c_str(),
                (std::string("拍案而起，") + card + "——" + target + "，一决生死！").c_str(),
                (std::string("瞪着") + target + "：敢接招吗？" + card + "！").c_str(),
                (std::string("热血上头，") + card + "，跟" + target + "拼了！").c_str(),
            });

        case ActionInfo::HEAL:
            return actor + pick(6, (const char*[]){
                (std::string("吃下一颗") + card + "，体力回复！").c_str(),
                (std::string("舔了舔") + card + "，感觉好多了。").c_str(),
                (std::string("使用") + card + "，血量+1！").c_str(),
                (std::string("摸出") + card + "，及时回血！").c_str(),
                (std::string("嚼着") + card + "，体力慢慢恢复……").c_str(),
                (std::string("一口吞下") + card + "，精神焕发！").c_str(),
            });

        case ActionInfo::EQUIP:
            return actor + pick(4, (const char*[]){
                (std::string("装备了") + card + "，战斗力提升！").c_str(),
                (std::string("穿上") + card + "，有备无患。").c_str(),
                (std::string("拿起") + card + "，武装到牙齿！").c_str(),
                (std::string("换上") + card + "，这波稳了。").c_str(),
            });

        case ActionInfo::AREA_SPELL:
            if (card.find("南蛮") != std::string::npos)
                return actor + pick(3, (const char*[]){"释放南蛮入侵！全场慌乱，速速出杀！","南蛮来袭！所有人——拔刀！","象兵压境，南蛮入侵！"});
            if (card.find("万箭") != std::string::npos)
                return actor + pick(3, (const char*[]){"放出万箭齐发！快闪！","万箭齐发——箭雨覆盖全场！","漫天箭雨，万箭齐发！"});
            return actor + "发动" + card + "，全场受到影响！";

        case ActionInfo::DAMAGE:
            return target + pick(6, (const char*[]){
                "受到了伤害，HP下降！",
                "哎哟！掉血了。",
                "被击中！体力不支……",
                "惨叫一声，血条减少。",
                "防御不及，硬吃了这一击。",
                "闷哼一声，扣血。"});

        case ActionInfo::DIE:
            return pick(3, (const char*[]){
                (target + "阵亡！退出战场……").c_str(),
                (target + "倒下了！战斗不能。").c_str(),
                (target + "含恨离场！").c_str()});

        case ActionInfo::DISMANTLE:
            return actor + pick(4, (const char*[]){
                (std::string("对") + target + "使用" + card + "，拆掉了一张牌！").c_str(),
                (std::string("嘿嘿，") + card + "——" + target + "的牌没了！").c_str(),
                (std::string("过河拆桥！") + target + "损失一张牌。").c_str(),
                (std::string("顺手拆掉") + target + "的关键牌。").c_str(),
            });

        case ActionInfo::STEAL:
            return actor + pick(4, (const char*[]){
                (std::string("对") + target + "使用" + card + "，顺手牵羊！").c_str(),
                (std::string("嘿嘿，") + target + "的牌归我了——" + card + "。").c_str(),
                (std::string("牵羊成功！从") + target + "处获得一张牌。").c_str(),
                (std::string("神不知鬼不觉，") + card + "牵走一张。").c_str(),
            });

        case ActionInfo::GARDEN:
            return actor + pick(3, (const char*[]){
                "发动桃园结义！全体回复体力！",
                "桃园里种满了桃！大家都有份。",
                "义薄云天！桃园结义，全体+1。"});

        case ActionInfo::DELAYED:
            return actor + pick(3, (const char*[]){
                (std::string("贴出") + card + "，静待判定……").c_str(),
                (std::string("阴险一笑，挂上") + card + "。").c_str(),
                (std::string("延时生效——") + card + "已挂在判定区。").c_str(),
            });

        case ActionInfo::TURN_START:
            return "── " + actor + "的回合开始 ──";

        case ActionInfo::TURN_END:
            return "── " + actor + "回合结束 ──";

        case ActionInfo::WUXIE:
            return pick(3, (const char*[]){
                (std::string("✨ ") + actor + "打出无懈可击！" + card + "被抵消了！").c_str(),
                (std::string("无懈可击！") + actor + "及时出手，化险为夷。").c_str(),
                (std::string("「无懈！」") + actor + "一声断喝，锦囊失效。").c_str(),
            });

        default:
            return ai.msg;
    }
}

std::string BattleCommentary::event(const char* actorName, const std::string& eventType) {
    std::string actor = std::string("【") + actorName + "】";
    return actor + eventType;
}
