#pragma once

class TeamBattleEngine;

enum GameMode { MODE_CLASSIC, MODE_TEAM_BATTLE };

struct GameRuntimeContext {
    GameMode mode = MODE_CLASSIC;
    bool devMode = false;
    TeamBattleEngine* teamBattle = nullptr;
};

extern GameRuntimeContext* g_runtime;
