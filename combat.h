// combat.h —— 自动开火 / 快速瞄射 / 射速改写
#pragma once
#include "esp.h"

void CombatInit();
void CombatOnFrame(const Snapshot& snap);

// 目标选取（独立出来便于验证：离准星最近、且在视场内、活的）
const PlayerInfo* CombatPickTarget(const Snapshot& snap, int W, int H, int fovRadius, float& outDist);
void CombatShutdown();