// ue4.h —— UE4 对象模型封装（外挂侧视角）
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <functional>
#include "cfg.h"
#include "mem.h"
#include "vec.h"

// ============================ 引擎结构 ============================

// UE4.18 FNameEntry：Header 低 1 位 bIsWide，高 15 位 Len
struct FNameEntry {
    uint16_t header;
    uint8_t ansi[1022];
};

struct FName {
    int32_t index = 0;
    int32_t number = 0;
};

// UE4.18 TNameEntryArray（GNames）
struct TNameEntryArray {
    uintptr_t chunks[8192];
    int32_t numElements;
    int32_t numChunks;
};

// UE4.18 FUObjectItem
struct FUObjectItem {
    uintptr_t object;
    int32_t flags;
    int32_t clusterIndex;
    int32_t serialNumber;
    int32_t pad;
};

struct TUObjectArray {
    uintptr_t objects;   // FUObjectItem** chunked
    int32_t maxElements;
    int32_t numElements;
    int32_t maxChunks;
    int32_t numChunks;
};

// UE4 FTransform：Rotation(0x00) / Translation(0x10) / Scale3D(0x20)，共 0x30
struct FTransform {
    Quat rotation;
    Vec3 translation;
    uint8_t pad1[4];
    Vec3 scale3d;
    uint8_t pad2[4];

    // UE4 语义：world = this(L=骨骼局部) * other(P=父级ComponentToWorld)
    //   world.Rotation    = L.R * P.R          (Hamilton 乘积，qL * qP)
    //   world.Translation = P.R.Rotate(L.T * P.S) + P.T
    //   world.Scale       = L.S * P.S
    FTransform Mul(const FTransform& P) const {
        const Quat& L = rotation;
        const Quat& Q = P.rotation;

        FTransform r;
        r.rotation.w = L.w * Q.w - (L.x * Q.x + L.y * Q.y + L.z * Q.z);
        r.rotation.x = L.w * Q.x + L.x * Q.w + L.y * Q.z - L.z * Q.y;
        r.rotation.y = L.w * Q.y + L.y * Q.w + L.z * Q.x - L.x * Q.z;
        r.rotation.z = L.w * Q.z + L.z * Q.w + L.x * Q.y - L.y * Q.x;

        const Vec3 scaledT(translation.x * P.scale3d.x,
                           translation.y * P.scale3d.y,
                           translation.z * P.scale3d.z);
        const Vec3 rotated = Q.RotateVector(scaledT);
        r.translation = rotated + P.translation;

        r.scale3d = Vec3(scale3d.x * P.scale3d.x,
                         scale3d.y * P.scale3d.y,
                         scale3d.z * P.scale3d.z);
        return r;
    }
};

// FMinimalViewInfo
struct FMinimalViewInfo {
    Vec3 location;
    Rot rotation;
    float fov = 90.f;
    float orthoWidth = 0.f;
};

// ============================ 对外数据 ============================

struct BoneSet {
    Vec3 head, neck, chest, pelvis;
    Vec3 lUpperArm, rUpperArm, lForearm, rForearm, lHand, rHand;
    Vec3 lThigh, rThigh, lCalf, rCalf, lFoot, rFoot;
    bool valid = false;
};

struct PlayerInfo {
    uintptr_t actor = 0;
    uintptr_t state = 0;
    Vec3 origin;
    BoneSet bones;
    float health = 0.f;
    float distance = 0.f;
    int teamId = -1;
    int boneCount = 0;
    bool dead = false;
    bool teammate = false;
    std::string name;
    std::string weapon;      // 手持武器名（已清理成可读形式）
    bool weaponHighlight = false;
    Vec3 boxMin, boxMax;
};

// ============================ 引擎接口 ============================

class UE4 {
public:
    bool Init();                 // 一次初始化：定位全局符号 + 走通链路
    void Update();               // 每帧刷新相机与玩家列表
    bool Ready() const { return ready_; }

    const std::vector<PlayerInfo>& Players() const { return players_; }
    const FMinimalViewInfo& Camera() const { return camera_; }
    uintptr_t LocalPawn() const { return localPawn_; }
    uintptr_t LocalController() const { return localPC_; }
    size_t ActorCount() const { return actors_.size(); }

    // 世界坐标 -> 屏幕坐标
    bool WorldToScreen(const Vec3& world, Vec2& out) const;
    Vec3 CameraLocation() const { return camera_.location; }

    // 诊断信息（打印到 logcat）
    void DumpState() const;

    // ===== 偏移自探测 =====
    // 从已定位的 UWorld 出发，在对象内部按「字段指向的对象的类名」反推各偏移，
    // 完全不依赖硬编码。适用于任意 UE4 版本 / 任意服。
    // apply=true 时把探测结果直接写回 g_off，并落盘到 /data/local/tmp/espc.probe
    void AutoProbe(bool apply);

    // 骨骼编号校准辅助：把样本角色的所有骨骼按世界坐标 Z 排序打印，
    // 用来确认哪几号是头（最高）、脚（最低）、骨盆（中间）。
    void DumpBoneCandidates(uintptr_t mesh) const;

private:
    // --- 自举 ---
    bool LocateGNames();
    bool LocateGObjects();
    bool LocateGWorld();
    bool LocateGWorldByObjects();

    // --- 名称 ---
    std::string GetName(int32_t index) const;
    std::string GetObjectName(uintptr_t obj) const;
    std::string GetClassName(uintptr_t obj) const;
    int32_t GetObjectIndex(uintptr_t obj) const;

    // --- 遍历 ---
    bool FindLocalPlayer();
    void CollectActors();
    // 探测辅助
    int ProbeField(uintptr_t obj, int start, int end,
                   const std::function<bool(uintptr_t)>& pred) const;
    int ProbeActorArray(uintptr_t level) const;
    int ProbeTransformArray(uintptr_t mesh) const;
    int ProbeComponentToWorld(uintptr_t mesh) const;
    bool IsPlayerActor(uintptr_t actor) const;
    bool ReadBones(uintptr_t meshAddr, BoneSet& out) const;

    // --- 状态 ---
    bool ready_ = false;
    uintptr_t modBase_ = 0;
    uintptr_t modEnd_ = 0;
    uintptr_t dataStart_ = 0;
    uintptr_t dataEnd_ = 0;

    uintptr_t gWorld_ = 0;
    uintptr_t gNames_ = 0;
    uintptr_t gObjects_ = 0;

    uintptr_t world_ = 0;
    uintptr_t gameInstance_ = 0;
    uintptr_t localPlayer_ = 0;
    uintptr_t localPC_ = 0;
    uintptr_t localPawn_ = 0;
    uintptr_t camMgr_ = 0;

    FMinimalViewInfo camera_;
    std::vector<PlayerInfo> players_;
    std::vector<uintptr_t> actors_;
};

extern UE4 g_ue4;

// 无状态的投影函数：只依赖相机参数与屏幕尺寸，可在任意线程调用
bool W2S(const Vec3& world, const FMinimalViewInfo& cam, int screenW, int screenH, Vec2& out);
