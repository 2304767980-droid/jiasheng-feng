// esp.cpp —— ESP 画面编排（框 / 骨架 / 血条 / 名字 / 距离 / 射线 / 雷达）
// 本文件中的所有坐标投影都基于传入的快照相机，不访问引擎单例，因此可在渲染线程安全调用。
#include "esp.h"
#include "render.h"
#include "cfg.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

namespace {

inline void ShadowText(float x, float y, const char* s, const float c[4], float scale) {
    const float sh[4] = {0.f, 0.f, 0.f, 0.85f};
    g_render.Text(x + 1.f, y + 1.f, s, sh, scale);
    g_render.Text(x, y, s, c, scale);
}

inline void ShadowTextC(float cx, float y, const char* s, const float c[4], float scale) {
    const float sh[4] = {0.f, 0.f, 0.f, 0.85f};
    g_render.TextCenter(cx + 1.f, y + 1.f, s, sh, scale);
    g_render.TextCenter(cx, y, s, c, scale);
}

// 3D 包围盒 -> 屏幕 2D 包围盒
bool ProjectBox(const Vec3& mn, const Vec3& mx, const FMinimalViewInfo& cam, int W, int H,
                float& outX, float& outY, float& outW, float& outH) {
    const Vec3 corners[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z},
        {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}};

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    int valid = 0;
    for (const auto& c : corners) {
        Vec2 s;
        if (!W2S(c, cam, W, H, s)) continue;
        minX = std::min(minX, s.x);
        maxX = std::max(maxX, s.x);
        minY = std::min(minY, s.y);
        maxY = std::max(maxY, s.y);
        ++valid;
    }
    if (valid < 4) return false;
    outX = minX;
    outY = minY;
    outW = maxX - minX;
    outH = maxY - minY;
    return outW > 1.f && outH > 1.f;
}

void DrawSkeleton(const BoneSet& b, const FMinimalViewInfo& cam, int W, int H, const float col[4],
                  float thickness, bool dots) {
    struct Seg {
        const Vec3& a;
        const Vec3& c;
    };
    const Seg segs[] = {
        {b.head, b.neck},       {b.neck, b.chest},        {b.chest, b.pelvis},
        {b.neck, b.lUpperArm},  {b.lUpperArm, b.lForearm}, {b.lForearm, b.lHand},
        {b.neck, b.rUpperArm},  {b.rUpperArm, b.rForearm}, {b.rForearm, b.rHand},
        {b.pelvis, b.lThigh},   {b.lThigh, b.lCalf},      {b.lCalf, b.lFoot},
        {b.pelvis, b.rThigh},   {b.rThigh, b.rCalf},      {b.rCalf, b.rFoot},
    };

    for (const auto& s : segs) {
        Vec2 p1, p2;
        if (!W2S(s.a, cam, W, H, p1)) continue;
        if (!W2S(s.c, cam, W, H, p2)) continue;
        g_render.Line(p1.x, p1.y, p2.x, p2.y, col, thickness);
    }

    if (dots) {
        const Vec3* pts[] = {&b.head, &b.neck, &b.chest, &b.pelvis,
                             &b.lHand, &b.rHand, &b.lFoot, &b.rFoot};
        for (const Vec3* p : pts) {
            Vec2 s;
            if (!W2S(*p, cam, W, H, s)) continue;
            g_render.Fill(s.x - 2.f, s.y - 2.f, 4.f, 4.f, col);
        }
    }
}

void DrawRadar(const Snapshot& snap, int W, int H) {
    const float R = std::min(W, H) * 0.13f;
    const float cx = static_cast<float>(W) - R - 40.f;
    const float cy = R + 40.f;

    const float bg[4] = {0.f, 0.f, 0.f, 0.35f};
    g_render.Fill(cx - R, cy - R, R * 2, R * 2, bg);
    const float border[4] = {0.6f, 0.6f, 0.6f, 0.8f};
    g_render.Box(cx - R, cy - R, R * 2, R * 2, border, 1.f);

    const float yaw = snap.camera.rotation.yaw * DEG2RAD;
    const float cs = std::cos(-yaw), sn = std::sin(-yaw);
    const float scale = R / 8000.f;   // 视野半径 80m

    for (const auto& p : snap.players) {
        const Vec3 d = p.origin - snap.camera.location;
        const float rx = d.x * cs - d.y * sn;   // 前
        const float ry = d.x * sn + d.y * cs;   // 右
        float px = cx + ry * scale;
        float py = cy - rx * scale;
        px = std::max(cx - R + 2.f, std::min(cx + R - 2.f, px));
        py = std::max(cy - R + 2.f, std::min(cy + R - 2.f, py));
        const float dc[4] = {1.f, 0.3f, 0.3f, 1.f};
        g_render.Fill(px - 2.5f, py - 2.5f, 5.f, 5.f, dc);
    }

    const float me[4] = {0.2f, 1.f, 0.4f, 1.f};
    g_render.Fill(cx - 3.f, cy - 3.f, 6.f, 6.f, me);
}

}  // namespace

void DrawESP(const Snapshot& snap) {
    if (!g_cfg.enable) return;

    const int W = g_cfg.screenW, H = g_cfg.screenH;
    if (!W || !H) return;

    if (g_cfg.drawRadar) DrawRadar(snap, W, H);
    if (g_cfg.radarOnly) return;
    if (!snap.valid) return;

    const FMinimalViewInfo& cam = snap.camera;   // 此处 snap.valid 已为真，引用安全

    for (const auto& p : snap.players) {
        if (p.dead && !g_cfg.drawDead) continue;

        float bx, by, bw, bh;
        const bool hasBox = ProjectBox(p.boxMin, p.boxMax, cam, W, H, bx, by, bw, bh);

        if (g_cfg.drawBox && hasBox) {
            g_render.Box(bx, by, bw, bh, g_cfg.boxColor, g_cfg.boxThickness);
            if (g_cfg.cornerBox) {
                const float cl = std::min(bw, bh) * 0.22f;
                const float t = g_cfg.boxThickness + 1.f;
                const float cc[4] = {g_cfg.boxColor[0], g_cfg.boxColor[1], g_cfg.boxColor[2], 1.f};
                g_render.Fill(bx - 1.f, by - 1.f, cl, t, cc);
                g_render.Fill(bx - 1.f, by - 1.f, t, cl, cc);
                g_render.Fill(bx + bw - cl + 1.f, by - 1.f, cl, t, cc);
                g_render.Fill(bx + bw - 1.f, by - 1.f, t, cl, cc);
                g_render.Fill(bx - 1.f, by + bh - t + 1.f, cl, t, cc);
                g_render.Fill(bx - 1.f, by + bh - cl + 1.f, t, cl, cc);
                g_render.Fill(bx + bw - cl + 1.f, by + bh - t + 1.f, cl, t, cc);
                g_render.Fill(bx + bw - 1.f, by + bh - cl + 1.f, t, cl, cc);
            }
        }

        if (g_cfg.drawSkeleton && p.bones.valid)
            DrawSkeleton(p.bones, cam, W, H, g_cfg.skelColor, g_cfg.skelThickness, g_cfg.drawBonePoints);

        if (!hasBox) continue;

        float textTop = by - 10.f * g_cfg.textScale;

        if (g_cfg.drawHealth) {
            const float barW = std::max(3.f, bw * 0.06f);
            const float bg[4] = {0.f, 0.f, 0.f, 0.6f};
            const float ratio = (p.health > 1.f && p.health <= 200.f) ? p.health / 100.f : 1.f;
            g_render.HealthBar(bx - barW - 4.f, by, barW, bh, ratio, bg, true);
        }

        if (g_cfg.drawName && !p.name.empty()) {
            ShadowTextC(bx + bw * 0.5f, textTop - 10.f * g_cfg.textScale, p.name.c_str(),
                        g_cfg.textColor, g_cfg.textScale);
            textTop -= 10.f * g_cfg.textScale;
        }

        // 手持武器：命中高亮表（RPK/M249 这类）就用醒目色 + 小方框标记
        if (g_cfg.drawWeapon && !p.weapon.empty()) {
            const float* wc = p.weaponHighlight ? g_cfg.weaponHiColor : g_cfg.weaponColor;
            const float ws = g_cfg.textScale * 0.85f;
            ShadowTextC(bx + bw * 0.5f, textTop - 9.f * g_cfg.textScale, p.weapon.c_str(), wc, ws);
            if (p.weaponHighlight) {
                const float tw = g_render.TextWidth(p.weapon.c_str(), ws);
                g_render.Box(bx + bw * 0.5f - tw * 0.5f - 3.f, textTop - 10.f * g_cfg.textScale,
                             tw + 6.f, 10.f * g_cfg.textScale, wc, 1.f);
            }
            textTop -= 9.f * g_cfg.textScale;
        }

        if (g_cfg.drawDistance) {
            char buf[32];
            snprintf(buf, sizeof(buf), "%.0fM", p.distance * 0.01f);
            ShadowTextC(bx + bw * 0.5f, by + bh + 3.f, buf, g_cfg.textColor, g_cfg.textScale);
        }

        if (g_cfg.drawLine) {
            Vec2 head;
            if (W2S(p.bones.head, cam, W, H, head))
                g_render.Line(static_cast<float>(W) * 0.5f, 0.f, head.x, head.y, g_cfg.lineColor, 1.f);
        }
    }

    char info[128];
    snprintf(info, sizeof(info), "ESP  TARGETS:%zu  FOV:%.0f", snap.players.size(), cam.fov);
    const float ic[4] = {0.4f, 1.f, 0.6f, 1.f};
    ShadowText(12.f, 12.f, info, ic, g_cfg.textScale);
}
