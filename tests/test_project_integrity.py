import os
import re
import subprocess
import tempfile
import textwrap
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class ProjectIntegrityTests(unittest.TestCase):
    def test_cards_header_compiles_and_deck_sizes_match_arrays(self):
        source = textwrap.dedent(
            """
            #include "cards.h"

            static_assert(DECK_SIZE == sizeof(CARD_DEFS) / sizeof(CARD_DEFS[0]),
                          "DECK_SIZE must match CARD_DEFS length");

            int main() {
                return cardName(0)[0] == '\\0';
            }
            """
        )

        compiler = os.environ.get("CXX", "c++")
        with tempfile.NamedTemporaryFile("w", suffix=".cpp", encoding="utf-8", delete=False) as f:
            f.write(source)
            path = f.name
        try:
            result = subprocess.run(
                [compiler, "-std=c++17", "-fsyntax-only", "-I", str(ROOT), path],
                cwd=ROOT,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
        finally:
            os.unlink(path)

        self.assertEqual(
            result.returncode,
            0,
            msg=f"cards.h must compile cleanly.\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )

    def test_card_definitions_live_in_single_translation_unit(self):
        header = (ROOT / "cards.h").read_text(encoding="utf-8")
        cards_cpp = ROOT / "cards.cpp"

        self.assertTrue(cards_cpp.exists(), "cards.cpp should own the concrete deck table")
        source = cards_cpp.read_text(encoding="utf-8")

        self.assertIn("extern const CardDef CARD_DEFS[DECK_SIZE]", header)
        self.assertNotIn("const CardDef CARD_DEFS[]", header)
        self.assertNotIn("CARD_DEFS_CLASSIC", header)
        self.assertNotIn("DECK_SIZE_CLASSIC", header)
        self.assertNotIn("parseDeckFile", header)
        self.assertNotIn("#include <fstream>", header)
        self.assertNotIn("#include <sstream>", header)
        self.assertNotIn("#include <vector>", header)
        self.assertNotIn("cardDef(", header)
        self.assertNotIn("cardNameByType", header)
        self.assertNotIn("isRedSuit", header)
        self.assertNotIn("isBlackSuit", header)

        self.assertIn("const CardDef CARD_DEFS[DECK_SIZE] = {", source)
        self.assertIn("static_assert(DECK_SIZE == sizeof(CARD_DEFS) / sizeof(CARD_DEFS[0])", source)

        for script_name in ("build_msvc.bat", "build_mingw.bat", "build_sdl_macos.sh"):
            script = (ROOT / script_name).read_text(encoding="utf-8")
            self.assertIn("cards.cpp", script, f"{script_name} should compile the deck table")

    def test_game_engine_has_no_custom_deck_parser_shells(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        self.assertNotIn("loadCustomDeck", header)
        self.assertNotIn("loadCustomDeck", source)
        self.assertNotIn("discardToPile", source)
        self.assertNotIn("#include <fstream>", source)
        self.assertNotIn("#include <sstream>", source)
        self.assertIn("构建162张牌堆并洗牌", header)

    def test_betting_round_drops_dead_private_state_and_declarations(self):
        header = (ROOT / "betting_round.h").read_text(encoding="utf-8")
        source = (ROOT / "betting_round.cpp").read_text(encoding="utf-8")

        self.assertNotIn("m_allDanmaku", header)
        self.assertNotIn("m_allDanmaku", source)
        self.assertNotIn("shuffleGamblerOrder", header)
        self.assertNotIn("shuffleGamblerOrder", source)
        self.assertNotIn("m_nextNormalId", header)

    def test_sdl_entrypoint_has_no_unused_layout_placeholders(self):
        source = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertNotIn("(void)gameW", source)

    def test_random_seed_is_owned_by_entrypoints_only(self):
        game_engine_header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        game_engine_source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")
        betting_source = (ROOT / "betting_round.cpp").read_text(encoding="utf-8")
        windows_entry = (ROOT / "main.cpp").read_text(encoding="utf-8")
        sdl_entry = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertNotIn("#include <ctime>", game_engine_header)
        self.assertNotIn("srand", game_engine_source)
        self.assertNotIn("time(0)", game_engine_source)
        self.assertNotIn("srand", betting_source)
        self.assertNotIn("#include <ctime>", betting_source)
        self.assertIn("srand((unsigned)time(nullptr));", windows_entry)
        self.assertIn("std::srand((unsigned)std::time(nullptr));", sdl_entry)

    def test_play_kill_delegates_shared_targeted_resolution(self):
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")
        play_kill = self._extract_function_body(source, "ActionInfo GameEngine::playKill(")
        targeted = self._extract_function_body(source, "ActionInfo GameEngine::playKillTargeted(")

        self.assertIn("return playKillTargeted(pid, cardId, tar);", play_kill)
        for duplicated_rule in (
            "青釭剑",
            "朱雀羽扇",
            "寒冰剑",
            "藤甲",
            "仁王盾",
            "麒麟弓",
            "雌雄双股剑",
            "takeDamage(pid, tar",
        ):
            self.assertNotIn(duplicated_rule, play_kill)
            self.assertIn(duplicated_rule, targeted)

    def test_msvc_build_includes_every_mingw_source(self):
        mingw = (ROOT / "build_mingw.bat").read_text(encoding="utf-8")
        msvc = (ROOT / "build_msvc.bat").read_text(encoding="utf-8")

        mingw_sources = set(re.findall(r"\b[\w_]+\.cpp\b", mingw))
        msvc_sources = set(re.findall(r"\b[\w_]+\.cpp\b", msvc))

        missing = sorted(mingw_sources - msvc_sources)
        self.assertEqual(missing, [], f"MSVC build is missing sources: {missing}")

        if "-lcomctl32" in mingw:
            self.assertIn("comctl32.lib", msvc)

    def test_commentary_is_standard_cpp_and_exposes_only_used_api(self):
        compiler = os.environ.get("CXX", "c++")
        result = subprocess.run(
            [
                compiler,
                "-std=c++17",
                "-pedantic-errors",
                "-fsyntax-only",
                "-I",
                str(ROOT),
                "commentary.cpp",
            ],
            cwd=ROOT,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )

        self.assertEqual(
            result.returncode,
            0,
            msg=f"commentary.cpp must use standard C++17.\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}",
        )

        header = (ROOT / "commentary.h").read_text(encoding="utf-8")
        source = (ROOT / "commentary.cpp").read_text(encoding="utf-8")

        self.assertNotIn("pickTemplate", header)
        self.assertNotIn("BattleCommentary::event", source)
        self.assertNotIn("(const char*[])", source)

    def test_windows_renderer_drops_unused_hdc_wrapper_entrypoints(self):
        header = (ROOT / "ui_render.h").read_text(encoding="utf-8")
        source = (ROOT / "ui_render.cpp").read_text(encoding="utf-8")
        window = (ROOT / "ui_window.cpp").read_text(encoding="utf-8")

        self.assertIn("drawFrameGdi(g, fullW, gameH)", window)
        self.assertIn("drawToolbarGdi(g, fullW, g_app->toolbarH)", window)
        self.assertNotIn("void drawFrame(HDC hdc", header)
        self.assertNotIn("void drawToolbar(HDC hdc", header)
        self.assertNotRegex(source, r"void\s+drawFrame\s*\(\s*HDC\b")
        self.assertNotRegex(source, r"void\s+drawToolbar\s*\(\s*HDC\b")

    def test_debug_logging_is_compile_time_opt_in(self):
        header = (ROOT / "debug_log.h").read_text(encoding="utf-8")

        self.assertIn("PIGCOUNTRYKILL_ENABLE_DEBUG_LOG", header)
        self.assertNotIn("#if 1", header)
        self.assertIn("#define DBG(msg) ((void)0)", header)

    def test_retired_aibrain_module_is_not_part_of_runtime_or_builds(self):
        forbidden_tokens = [
            "ai_engine",
            "AIBrain",
            "AIDecision",
            "m_brain",
            "m_aiPlan",
            "setAIBrain",
            "clearAiPlan",
            "executeCardDecision",
        ]
        files = [
            ROOT / "build_msvc.bat",
            ROOT / "build_mingw.bat",
            ROOT / "build_sdl_macos.sh",
            ROOT / "game_engine.h",
            ROOT / "game_engine.cpp",
            ROOT / "team_battle.h",
            ROOT / "team_battle.cpp",
            ROOT / "main_sdl.cpp",
        ]

        self.assertFalse((ROOT / "ai_engine.h").exists())
        self.assertFalse((ROOT / "ai_engine.cpp").exists())

        for path in files:
            text = path.read_text(encoding="utf-8")
            for token in forbidden_tokens:
                self.assertNotIn(token, text, f"{path.name} should not reference retired AI token {token}")

    def test_game_engine_centralizes_team_mode_target_rules(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        self.assertIn("bool isTeamBattleMode() const", header)
        self.assertIn("bool sameTeam(int a, int b) const", header)
        self.assertIn("bool isHostileTarget(int actor, int target) const", header)
        self.assertIn("return g_runtime && g_runtime->mode == MODE_TEAM_BATTLE", source)
        self.assertEqual(source.count("g_runtime->mode == MODE_TEAM_BATTLE"), 1)
        self.assertNotIn("g_app->mode == MODE_TEAM_BATTLE", source)
        self.assertNotIn("g_app->mode != MODE_TEAM_BATTLE", source)
        self.assertIn("if (isHostileTarget(pid, i) && distance(pid, i) <= wpRange)", source)

    def test_game_engine_target_selection_uses_rule_language_not_old_ai_terms(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        self.assertIn("int  findHostileTarget(int pid);", header)
        self.assertIn("return findHostileTarget(actor);", source)
        self.assertNotIn("findTarget", header)
        self.assertNotIn("GameEngine::findTarget", source)
        self.assertNotIn("旧 AI", header)
        self.assertNotIn("旧 AI", source)
        self.assertNotIn("AI指定目标", source)
        self.assertNotIn("内奸AI", source)
        self.assertNotIn("ruleAI", source)
        self.assertNotIn("handled by AI", source)

    def test_game_engine_drops_unused_turn_reset_shells(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        for token in ("m_turnFirstStep", "resetTurnFlags", "resetRoundFlags"):
            self.assertNotIn(token, header)
            self.assertNotIn(token, source)

    def test_game_engine_drops_empty_future_hook_placeholders(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        for token in ("onPlayPhase", "onHeal"):
            self.assertNotIn(token, header)
            self.assertNotIn(token, source)
        self.assertNotIn("Future use", source)
        self.assertNotIn("reserved for future", source)

    def test_rule_card_play_resolves_hostile_targets_before_effects(self):
        header = (ROOT / "game_engine.h").read_text(encoding="utf-8")
        source = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        self.assertIn("resolveHostileTarget(int actor, int preferredTarget)", header)
        self.assertIn("int GameEngine::resolveHostileTarget", source)

        match = re.search(
            r"ActionInfo GameEngine::playOneCard\(.*?\n}\n\n//",
            source,
            re.S,
        )
        self.assertIsNotNone(match, "playOneCard body not found")
        body = match.group(0)

        self.assertGreaterEqual(body.count("isHostileTarget(pid, tar"), 6)
        self.assertNotIn("m_players[target-1]", body)
        self.assertNotIn("fight(pid, target)", body)
        self.assertNotIn("dismantle(pid, target)", body)
        self.assertNotIn("stealCard(pid, target)", body)
        self.assertNotIn("placeDelayed(target", body)

    def test_game_engine_uses_portable_runtime_context(self):
        runtime_header = ROOT / "runtime_context.h"
        self.assertTrue(runtime_header.exists(), "runtime_context.h should define cross-platform runtime state")

        runtime = runtime_header.read_text(encoding="utf-8")
        engine = (ROOT / "game_engine.cpp").read_text(encoding="utf-8")

        self.assertIn("struct GameRuntimeContext", runtime)
        self.assertIn("extern GameRuntimeContext* g_runtime", runtime)
        self.assertNotIn('#include "app_state.h"', engine)
        self.assertIn('#include "runtime_context.h"', engine)
        self.assertIn("g_runtime", engine)

    def test_sdl_macos_mvp_entrypoint_and_build_script_exist(self):
        main_sdl = ROOT / "main_sdl.cpp"
        build_script = ROOT / "build_sdl_macos.sh"

        self.assertTrue(main_sdl.exists(), "main_sdl.cpp should provide the macOS SDL entrypoint")
        self.assertTrue(build_script.exists(), "build_sdl_macos.sh should build the SDL target without CMake")

        source = main_sdl.read_text(encoding="utf-8")
        script = build_script.read_text(encoding="utf-8")

        self.assertNotIn("<windows.h>", source)
        self.assertIn("<SDL.h>", source)
        self.assertIn("<SDL_ttf.h>", source)
        self.assertNotIn('#include "ai_engine.h"', source)
        self.assertIn("SDL_Init", source)
        self.assertIn("TTF_Init", source)
        self.assertIn("GameEngine", source)
        self.assertIn("clang++", script)
        self.assertIn("sdl2", script)
        self.assertIn("sdl2_ttf", script)

    def test_sdl_entrypoint_has_headless_smoke_test(self):
        source = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertIn("--smoke-test", source)
        self.assertIn("runSmokeTest", source)
        self.assertIn("kSmokeSeeds", source)
        self.assertIn("countAllCards() == DECK_SIZE", source)

    def test_sdl_entrypoint_supports_team_battle_mode(self):
        source = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertIn('#include "team_battle.h"', source)
        self.assertIn("TeamBattleEngine teamBattle", source)
        self.assertIn("toggleMode", source)
        self.assertIn("drawTeamBoard", source)
        self.assertIn("MODE_TEAM_BATTLE", source)
        self.assertIn("runSmokeScenario(seed, MODE_TEAM_BATTLE)", source)

    def test_sdl_team_mode_renders_odds_and_settlement_summary(self):
        source = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertIn('#include "betting_system.h"', source)
        self.assertIn('#include "settlement.h"', source)
        self.assertIn("SdlBattleSummary", source)
        self.assertIn("OddsCalculator odds", source)
        self.assertIn("refreshTeamOdds", source)
        self.assertIn("updateTeamSummary", source)
        self.assertIn("drawTeamSummary", source)
        self.assertIn("generateTitle", source)

    def test_sdl_renders_card_interaction_effects(self):
        source = (ROOT / "main_sdl.cpp").read_text(encoding="utf-8")

        self.assertIn("SdlActionEffect", source)
        self.assertIn("lastEffect", source)
        self.assertIn("recordActionEffect", source)
        self.assertIn("playerCenter", source)
        self.assertIn("drawArrow", source)
        self.assertIn("drawActionEffect", source)
        self.assertIn("cardName(effect.card)", source)

    def test_team_battle_exposes_card_count_for_smoke_tests(self):
        source = textwrap.dedent(
            """
            #include "team_battle.h"
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            int main() {
                TeamBattleEngine team;
                GameRuntimeContext runtime;
                runtime.mode = MODE_TEAM_BATTLE;
                runtime.teamBattle = &team;
                g_runtime = &runtime;

                PigCharacter chars[10] = {
                    CHAR_CUIPI, CHAR_TIANYU, CHAR_QIMO, CHAR_DAOYUAN, CHAR_YUQIU,
                    CHAR_QINGZHONG, CHAR_JIAHAO, CHAR_JIAXIN, CHAR_KUNKUN, CHAR_EE
                };
                team.initBattle(chars);

                if (team.playerCount() != 10) return 2;
                if (team.countAllCards() != DECK_SIZE) return 3;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Team battle smoke tests need access to card conservation.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_delayed_cards_are_not_lost_when_judgement_zone_is_replaced(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.setPlayerCount(1);

                unsigned char first = firstCardOfType('L');
                unsigned char second = firstCardOfType('U');
                if (first == 0xFF || second == 0xFF) return 2;

                engine.placeDelayed(1, first);
                engine.placeDelayed(1, second);

                if (engine.player(1).delayed != second) return 3;
                if (engine.discardPileSize() != 1) return 4;
                if (engine.discardPile().front() != first) return 5;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Replacing delayed cards must preserve total cards.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_lightning_transfer_preserves_existing_delayed_card(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            static unsigned char safeLightningJudge() {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    unsigned char card = (unsigned char)i;
                    bool hits = cardSuit(card) == SUIT_SPADE && cardRank(card) >= 2 && cardRank(card) <= 9;
                    if (!hits) return card;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.setPlayerCount(2);
                engine.playerRef(1).id = 1;
                engine.playerRef(2).id = 2;

                unsigned char lightning = firstCardOfType('T');
                unsigned char existing = firstCardOfType('L');
                unsigned char judge = safeLightningJudge();
                if (lightning == 0xFF || existing == 0xFF || judge == 0xFF) return 2;

                engine.playerRef(1).delayed = lightning;
                engine.playerRef(2).delayed = existing;
                engine.cardPile().clear();
                engine.discardPile().clear();
                engine.cardPile().push_back(judge);

                engine.checkDelayed(1);

                if (engine.player(2).delayed != lightning) return 3;
                if (engine.discardPileSize() != 2) return 4;
                if (engine.discardPile().back() != existing) return 5;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Lightning transfer must not overwrite delayed cards silently.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_game_reset_clears_discard_pile(self):
        source = textwrap.dedent(
            """
            #include "game_engine.h"
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            int main() {
                GameEngine engine;
                engine.initFixed(5);
                engine.discardPile().push_back(0);
                engine.initFixed(5);

                if (engine.discardPileSize() != 0) return 2;
                if (engine.countAllCards() != DECK_SIZE) return 3;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Game reset must clear discard pile state.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_rule_card_play_with_no_valid_target_preserves_card_count(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.initFixed(5);
                for (int i = 2; i <= engine.playerCount(); ++i) {
                    engine.playerRef(i).alive = false;
                }

                unsigned char duel = firstCardOfType('F');
                if (duel == 0xFF) return 2;

                engine.playerRef(1).hand.clear();
                engine.playerRef(1).hand.push_back(duel);
                int expected = engine.countAllCards();

                engine.playOneCard(1);

                if (engine.countAllCards() != expected) return 3;
                if (engine.player(1).hand.empty()) return 4;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Rule card play with no target must not lose its card.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_cancelled_kill_preserves_card_count(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.initFixed(5);
                engine.playerRef(1).identity = ID_MP;
                engine.playerRef(2).identity = ID_FP;
                engine.playerRef(2).character = CHAR_KUNKUN;
                engine.playerRef(2).flipped = true;

                unsigned char kill = firstCardOfType('K');
                if (kill == 0xFF) return 2;

                engine.playerRef(1).hand.push_back(kill);
                int expected = engine.countAllCards();
                engine.playerRef(1).hand.pop_back();

                engine.playKillTargeted(1, kill, 2);

                if (engine.countAllCards() != expected) return 3;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Cancelled kill cards must not disappear.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_rule_delayed_card_is_not_also_discarded(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.initFixed(5);
                engine.playerRef(1).identity = ID_MP;
                engine.playerRef(2).identity = ID_FP;

                unsigned char delayed = firstCardOfType('L');
                if (delayed == 0xFF) return 2;

                engine.playerRef(1).hand.clear();
                engine.playerRef(1).hand.push_back(delayed);
                int expected = engine.countAllCards();

                engine.playOneCard(1);

                if (engine.player(2).delayed != delayed) return 3;
                if (engine.countAllCards() != expected) return 4;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Rule delayed cards must live in judgement zone only.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_legacy_delayed_card_is_not_also_discarded(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.initFixed(5);
                engine.playerRef(1).identity = ID_MP;
                engine.playerRef(2).identity = ID_FP;

                unsigned char delayed = firstCardOfType('L');
                if (delayed == 0xFF) return 2;

                engine.playerRef(1).hand.push_front(delayed);
                int expected = engine.countAllCards();

                engine.playOneCard(1);

                if (engine.countAllCards() != expected) return 3;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Legacy delayed cards must live in judgement zone only.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def test_dead_player_delayed_card_is_discarded(self):
        source = textwrap.dedent(
            """
            #define private public
            #include "game_engine.h"
            #undef private
            #include "runtime_context.h"

            GameRuntimeContext* g_runtime = nullptr;

            static unsigned char firstCardOfType(char type) {
                for (int i = 0; i < DECK_SIZE; ++i) {
                    if (cardType((unsigned char)i) == type) return (unsigned char)i;
                }
                return 0xFF;
            }

            int main() {
                GameEngine engine;
                engine.initFixed(5);

                unsigned char delayed = firstCardOfType('L');
                if (delayed == 0xFF) return 2;

                engine.playerRef(2).delayed = delayed;
                int expected = engine.countAllCards();

                engine.playerDie(1, 2);

                if (engine.player(2).delayed != 0xFF) return 3;
                if (engine.countAllCards() != expected) return 4;
                return 0;
            }
            """
        )

        result = self._compile_and_run_engine_probe(source)
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Delayed cards must be discarded when their owner dies.\\nSTDOUT:\\n{result.stdout}\\nSTDERR:\\n{result.stderr}",
        )

    def _extract_function_body(self, source, signature):
        start = source.index(signature)
        brace = source.index("{", start)
        depth = 0
        for idx in range(brace, len(source)):
            ch = source[idx]
            if ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return source[brace + 1:idx]
        raise AssertionError(f"Could not find end of function {signature}")

    def _compile_and_run_engine_probe(self, source):
        compiler = os.environ.get("CXX", "c++")
        with tempfile.TemporaryDirectory() as tmpdir:
            probe = Path(tmpdir) / "probe.cpp"
            binary = Path(tmpdir) / "probe"
            probe.write_text(source, encoding="utf-8")
            compile_result = subprocess.run(
                [
                    compiler,
                    "-std=c++17",
                    "-I",
                    str(ROOT),
                    str(probe),
                    "cards.cpp",
                    "game_engine.cpp",
                    "characters.cpp",
                    "team_battle.cpp",
                    "betting_system.cpp",
                    "betting_round.cpp",
                    "commentary.cpp",
                    "settlement.cpp",
                    "-o",
                    str(binary),
                ],
                cwd=ROOT,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            if compile_result.returncode != 0:
                return compile_result
            return subprocess.run(
                [str(binary)],
                cwd=ROOT,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )


if __name__ == "__main__":
    unittest.main()
