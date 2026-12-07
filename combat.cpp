// combat.cpp —— 自动扳机 / 快速瞄射 / 射速改写
#include "combat.h"
#include "input.h"
#include "ue4.h"
#include "cfg.h"
#include "mem.h"

#include <cmath>
#include <cstring>
#include <algorithm>
#include <unistd.h>
#include <ctime>

static InputInjector g_input;
static bool g_inputTried = false;

// 自动扳机状态机
struct TriggerState {
    bool firing = false;
    int lastFireMs = 0;
    int lastTarget = 0;      // 上次锁定的actor，防止来回跳
} g_trig;

// 瞄射状态
struct AimState {
    bool active = false;
    int holdStartMs = 0;
    int aimX = 0, aimY = 0;
} g_aim;

static uint64_t NowMs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

void CombatInit() {
    if (!g_cfg.autoFire && !g_cfg.aimAssist && !g_cfg.rapidFire) {
        LOGI("[combat] 全部战斗功能已关闭");
        return;
    }
    if (g_cfg.autoFire || g_cfg.aimAssist) {
        if (!g_inputTried) {
            g_inputTried = true;
            g_cfg.screenW = g_cfg.screenW > 0 ? g_cfg.screenW : 1080;
            g_cfg.screenH = g_cfg.screenH > 0 ? g_cfg.screenH : 2340;
            g_input.Init(g_cfg.screenW, g_cfg.screenH);
        }
    }
    LOGI("[combat] 自动开火=%d 瞄射=%d 射速=%d", g_cfg.autoFire, g_cfg.aimAssist,
         g_cfg.rapidFire);
}

void CombatShutdown() { g_input.Shutdown(); }

// ============================ 目标选取 ============================

// 在屏幕空间里挑一个「离准星最近、且在 aimFov 半径内」的目标
// 返回 nullptr 表示没有可用目标
const PlayerInfo* CombatPickTarget(const Snapshot& snap, int W, int H, int fovRadius,
                                   float& outDist) {
    if (!snap.valid || snap.players.empty()) return nullptr;

    const int cx = W / 2;
    const int cy = H / 2;
    const PlayerInfo* best = nullptr;
    float bestScore = 1e9f;

    for (const auto& p : snap.players) {
        if (p.dead) continue;
        if (!p.bones.valid) continue;

        // 优先瞄头，头拿不到就瞄胸
        Vec2 scr;
        if (!W2S(p.bones.head, snap.camera, W, H, scr)) {
            if (!W2S(p.bones.chest, snap.camera, W, H, scr)) continue;
        }

        const float dx = scr.x - cx;
        const float dy = scr.y - cy;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > fovRadius) continue;

        // 评分：屏幕距离为主，世界距离为辅（近的先打）
        const float score = d + p.distance * 0.0008f;
        if (score < bestScore) {
            bestScore = score;
            best = &p;
            outDist = d;
        }
    }
    return best;
}

// ============================ 自动扳机 ============================

static void UpdateAutoFire(const Snapshot& snap) {
    if (!g_cfg.autoFire) return;
    if (!g_input.Ready()) return;

    const int W = g_cfg.screenW, H = g_cfg.screenH;
    const uint64_t now = NowMs();

    float dist = 1e9f;
    const PlayerInfo* tgt = CombatPickTarget(snap, W, H, g_cfg.autoFireRadius, dist);

    // 开火按钮位置：配置给了就用配置，没给就退回准星位置
    int fireX = g_cfg.fireButtonX;
    int fireY = g_cfg.fireButtonY;
    if (fireX <= 0 || fireY <= 0) {
        fireX = W / 2;
        fireY = H / 2;
    }

    if (!tgt) {
        if (g_trig.firing) {
            g_input.Up();
            g_trig.firing = false;
        }
        g_trig.lastTarget = 0;
        return;
    }

    // 同一目标保持按住，切换目标时松开一下，模拟人手行为
    const int targetId = static_cast<int>(reinterpret_cast<uintptr_t>(tgt->actor) & 0xFFFF);
    if (g_trig.firing && targetId != g_trig.lastTarget) {
        g_input.Up();
        g_trig.firing = false;
    }

    const int interval = g_cfg.autoFireIntervalMs;
    if (!g_trig.firing) {
        g_input.Down(fireX, fireY);
        g_trig.firing = true;
        g_trig.lastFireMs = static_cast<int>(now);
        g_trig.lastTarget = targetId;
    } else if (interval > 0 && static_cast<int>(now) - g_trig.lastFireMs >= interval) {
        // 点射模式：抬起再按下
        g_input.Up();
        usleep(800);
        g_input.Down(fireX, fireY);
        g_trig.lastFireMs = static_cast<int>(now);
        g_trig.lastTarget = targetId;
    }
}

// ============================ 瞄射 ============================

// 把准星往目标身上拉一点（不是完全锁定，保留人手感，减小特征）
static void UpdateAimAssist(const Snapshot& snap) {
    if (!g_cfg.aimAssist) return;
    if (!g_input.Ready()) return;

    const int W = g_cfg.screenW, H = g_cfg.screenH;
    const int cx = W / 2;
    const int cy = H / 2;

    float dist = 1e9f;
    const PlayerInfo* tgt = CombatPickTarget(snap, W, H, g_cfg.aimFov, dist);
    if (!tgt) {
        g_aim.active = false;
        return;
    }

    Vec2 scr;
    if (!W2S(tgt->bones.head, snap.camera, W, H, scr)) return;

    // 只拉一部分：strength 越大越接近锁死
    const float strength = std::max(0.0f, std::min(1.0f, g_cfg.aimStrength));
    const float tx = scr.x + (cx - scr.x) * strength;
    const float ty = scr.y + (cy - scr.y) * strength;

    // 手指在某处（通常是屏幕右侧空白区），做相对滑动
    const int fromX = g_cfg.aimTouchX > 0 ? g_cfg.aimTouchX : W * 3 / 4;
    const int fromY = g_cfg.aimTouchY > 0 ? g_cfg.aimTouchY : H / 2;

    // 滑动量 = 目标相对屏幕中心的偏移的反向
    const float deltaX = (cx - tx) * g_cfg.aimSensitivity;
    const float deltaY = (cy - ty) * g_cfg.aimSensitivity;

    if (std::fabs(deltaX) < 1.0f && std::fabs(deltaY) < 1.0f) return;

    // 限制单帧位移，避免瞬移被检测
    const float maxStep = static_cast<float>(g_cfg.aimMaxStep);
    const float len = std::sqrt(deltaX * deltaX + deltaY * deltaY);
    float sx = deltaX, sy = deltaY;
    if (len > maxStep) {
        sx = deltaX / len * maxStep;
        sy = deltaY / len * maxStep;
    }

    const int toX = fromX + static_cast<int>(sx);
    const int toY = fromY + static_cast<int>(sy);

    g_input.Swipe(fromX, fromY, toX, toY, 4, 1200);
}

// ============================ 射速改写 ============================

// 直接在武器的 FireInterval 字段上写小值。
// 这是唯一会「写」游戏内存的功能，也是风险最高的一个：
// 纯透视只读不写，内存完整性校验抓不到；一旦写值，就可能被 CRC / 快照比对发现。
static void ApplyRapidFire(const Snapshot& snap) {
    if (!g_cfg.rapidFire) return;
    if (g_off.off_Weapon_FireInterval <= 0) return;

    static uint64_t lastApply = 0;
    const uint64_t now = NowMs();
    if (now - lastApply < 500) return;   // 500ms 一次，别高频改
    lastApply = now;

    for (const auto& p : snap.players) {
        if (!mem::IsValid(p.actor)) continue;
        const uintptr_t wpn = mem::R<uintptr_t>(p.actor + g_off.off_Pawn_CurrentWeapon);
        if (!mem::IsValid(wpn)) continue;
        const uintptr_t slot = wpn + g_off.off_Weapon_FireInterval;
        const float cur = mem::R<float>(slot);
        if (!std::isfinite(cur) || cur < 0.001f || cur > 5.0f) continue;   // 不像射速字段就跳过
        if (cur <= g_cfg.rapidFireValue + 0.0001f) continue;               // 已经是目标值
        mem::W<float>(slot, g_cfg.rapidFireValue);
    }
}

// ============================ 帧入口 ============================

void CombatOnFrame(const Snapshot& snap) {
    if (!snap.valid) return;

    // 每帧都跑，但内部都有节流
    UpdateAutoFire(snap);
    UpdateAimAssist(snap);
    ApplyRapidFire(snap);
}