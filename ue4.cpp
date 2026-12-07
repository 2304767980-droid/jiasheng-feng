// ue4.cpp —— 引擎自举与遍历实现
#include "ue4.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

UE4 g_ue4;

// ============================ 名称系统 ============================

std::string UE4::GetName(int32_t index) const {
    if (!gNames_ || index < 0 || index > 0x400000) return "";
    const int bits = g_off.nameChunkBits;
    const int chunkSize = 1 << bits;
    const int chunkIdx = index >> bits;
    const int inChunk = index & (chunkSize - 1);
    if (chunkIdx < 0 || chunkIdx >= 8192) return "";
    uintptr_t chunk = mem::R<uintptr_t>(gNames_ + static_cast<uintptr_t>(chunkIdx) * 8);
    if (!mem::IsValid(chunk)) return "";
    uintptr_t entry = mem::R<uintptr_t>(chunk + static_cast<uintptr_t>(inChunk) * 8);
    if (!mem::IsValid(entry)) return "";
    const uint16_t header = mem::R<uint16_t>(entry);
    const bool wide = (header & 1) != 0;
    int len = header >> 1;
    if (len <= 0 || len > 512) return "";
    std::string out;
    out.reserve(len);
    if (wide) {
        for (int i = 0; i < len; ++i) {
            uint16_t c = mem::R<uint16_t>(entry + 2 + i * 2);
            if (!c) break;
            out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
        }
    } else {
        char buf[520]{};
        mem::ReadRaw(entry + 2, buf, len < 520 ? len : 519);
        out.assign(buf, strnlen(buf, len));
    }
    return out;
}

int32_t UE4::GetObjectIndex(uintptr_t obj) const {
    if (!mem::IsValid(obj)) return 0;
    return mem::R<int32_t>(obj + 0x0C);  // InternalIndex
}

std::string UE4::GetObjectName(uintptr_t obj) const {
    if (!mem::IsValid(obj)) return "";
    const int32_t idx = mem::R<int32_t>(obj + g_off.off_Object_Name);
    return GetName(idx);
}

std::string UE4::GetClassName(uintptr_t obj) const {
    if (!mem::IsValid(obj)) return "";
    const uintptr_t cls = mem::R<uintptr_t>(obj + g_off.off_Object_Class);
    if (!mem::IsValid(cls)) return "";
    return GetObjectName(cls);
}

// ============================ 自举：GNames ============================
// 思路：把数据段每个 8 字节对齐位置当作 TNameEntryArray 起点，
//      校验 Chunks[0][0] 是一个合法 FNameEntry 且内容为 "None"（UE4 名称表第 0 项恒为 None）。
bool UE4::LocateGNames() {
    const int bits = g_off.nameChunkBits;
    (void)bits;
    for (uintptr_t p = dataStart_; p + 16 < dataEnd_; p += 8) {
        const uintptr_t chunk0 = mem::R<uintptr_t>(p);
        if (!mem::IsValid(chunk0)) continue;
        const uintptr_t e0 = mem::R<uintptr_t>(chunk0);
        if (!mem::IsValid(e0)) continue;
        const uint16_t h = mem::R<uint16_t>(e0);
        if (h & 1) continue;                 // 不是宽字符串
        const int len = h >> 1;
        if (len < 3 || len > 16) continue;
        char s[24]{};
        mem::ReadRaw(e0 + 2, s, len < 23 ? len : 23);
        if (strncmp(s, "None", 4) != 0) continue;

        // 二次校验：Chunks[0][1] 应该是 *Property 之类的核心类型名
        const uintptr_t e1 = mem::R<uintptr_t>(chunk0 + 8);
        if (!mem::IsValid(e1)) continue;
        const uint16_t h1 = mem::R<uint16_t>(e1);
        const int len1 = h1 >> 1;
        if ((h1 & 1) || len1 < 3 || len1 > 40) continue;
        char s1[48]{};
        mem::ReadRaw(e1 + 2, s1, len1 < 47 ? len1 : 47);
        if (strstr(s1, "Property") == nullptr && strcmp(s1, "Byte") != 0 && strcmp(s1, "Int") != 0)
            continue;

        gNames_ = p;
        g_off.GNames = p - modBase_;
        LOGI("GNames found @ 0x%lx (offset 0x%lx) : [0]=%s [1]=%s", p, g_off.GNames, s, s1);
        return true;
    }
    LOGE("GNames locate failed");
    return false;
}

// ============================ 自举：GObjects ============================
bool UE4::LocateGObjects() {
    for (uintptr_t p = dataStart_; p + 32 < dataEnd_; p += 8) {
        const uintptr_t objectsArr = mem::R<uintptr_t>(p);      // FUObjectItem**
        if (!mem::IsValid(objectsArr)) continue;
        const uintptr_t chunk0 = mem::R<uintptr_t>(objectsArr); // FUObjectItem*
        if (!mem::IsValid(chunk0)) continue;
        const uintptr_t obj0 = mem::R<uintptr_t>(chunk0);       // UObject*
        if (!mem::IsValid(obj0)) continue;

        const int32_t numElements = mem::R<int32_t>(p + 0x0C);
        if (numElements < 1000 || numElements > 20000000) continue;

        const std::string cls0 = GetClassName(obj0);
        const std::string name0 = GetObjectName(obj0);
        if (name0.empty()) continue;
        // GObjects[0] 在 UE4 中是名为 Object 的 CDO，其类名为 Class
        if (cls0 != "Class" && cls0 != "Object" && cls0 != "Package" && cls0 != "ScriptStruct")
            continue;

        gObjects_ = p;
        g_off.GObjects = p - modBase_;
        LOGI("GObjects found @ 0x%lx (offset 0x%lx) Num=%d item0=%s/%s", p, g_off.GObjects,
             numElements, name0.c_str(), cls0.c_str());
        return true;
    }
    LOGE("GObjects locate failed");
    return false;
}

// ============================ 自举：GWorld ============================
struct ObjArrayWalker {
    uintptr_t objectsArr = 0;
    int numElements = 0;

    bool Start(uintptr_t gObjectsAddr) {
        objectsArr = mem::R<uintptr_t>(gObjectsAddr);
        numElements = mem::R<int32_t>(gObjectsAddr + 0x0C);
        return mem::IsValid(objectsArr) && numElements > 0;
    }

    uintptr_t At(int i, uintptr_t chunkCache[][2], int& cacheLen) const {
        if (i < 0 || i >= numElements) return 0;
        // 静态缓存 chunk 指针，避免每次重复两次解引用
        const int ci = i >> 16;
        uintptr_t chunk = 0;
        for (int k = 0; k < cacheLen; ++k)
            if (chunkCache[k][0] == static_cast<uintptr_t>(ci)) { chunk = chunkCache[k][1]; break; }
        if (!chunk) {
            chunk = mem::R<uintptr_t>(objectsArr + static_cast<uintptr_t>(ci) * 8);
            if (!mem::IsValid(chunk)) return 0;
            if (cacheLen < 64) {
                chunkCache[cacheLen][0] = ci;
                chunkCache[cacheLen][1] = chunk;
                ++cacheLen;
            }
        }
        const uintptr_t item = chunk + static_cast<uintptr_t>(i & 0xFFFF) * g_off.objItemStride;
        return mem::R<uintptr_t>(item);  // FUObjectItem.Object（首字段恒为 UObject*）
    }
};

bool UE4::LocateGWorldByObjects() {
    ObjArrayWalker w;
    if (!w.Start(gObjects_)) return false;

    uintptr_t cache[64][2]{};
    int cacheLen = 0;
    uintptr_t candidateWorld = 0;

    const int limit = std::min(w.numElements, g_off.objScanLimit);
    for (int i = 1; i < limit; ++i) {
        const uintptr_t obj = w.At(i, cache, cacheLen);
        if (!mem::IsValid(obj)) continue;
        if (GetClassName(obj) != "World") continue;

        // 校验 PersistentLevel 字段指向一个 Level 对象
        const uintptr_t level = mem::R<uintptr_t>(obj + g_off.off_World_PersistentLevel);
        if (!mem::IsValid(level)) continue;
        if (GetClassName(level) != "Level") continue;

        candidateWorld = obj;
        // 优先选带 GameInstance 的那个
        const uintptr_t gi = mem::R<uintptr_t>(obj + g_off.off_World_OwningGameInstance);
        if (mem::IsValid(gi) && GetClassName(gi) == "GameInstance") break;
    }

    if (!candidateWorld) return false;
    world_ = candidateWorld;
    LOGI("GWorld(World object) @ 0x%lx", world_);
    return true;
}

bool UE4::LocateGWorld() {
    // 路线 1：配置文件 / 符号给出的静态地址
    if (g_off.GWorld) {
        const uintptr_t slot = mem::R<uintptr_t>(modBase_ + g_off.GWorld);
        if (mem::IsValid(slot) && GetClassName(slot) == "World") {
            world_ = slot;
            LOGI("GWorld via static offset 0x%lx -> %lx", g_off.GWorld, world_);
            return true;
        }
    }
    // 路线 2：用 GObjects 反查（版本更新后唯一可靠的做法）
    if (LocateGWorldByObjects()) return true;
    // 路线 3：dlsym 碰运气（未 strip 的版本）
    void* sym = dlsym(RTLD_DEFAULT, "GWorld");
    if (sym) {
        const uintptr_t slot = *reinterpret_cast<uintptr_t*>(sym);
        if (mem::IsValid(slot)) {
            world_ = slot;
            LOGI("GWorld via dlsym -> %lx", world_);
            return true;
        }
    }
    LOGE("GWorld locate failed");
    return false;
}

// ============================ 初始化 ============================

bool UE4::Init() {
    LoadConfigFile();

    mem::ModuleInfo mi = mem::GetModule("libUE4.so");
    if (!mi.base) mi = mem::GetModule("libUE4.so.1");
    if (!mi.base) {
        LOGE("libUE4.so not found in maps");
        return false;
    }
    modBase_ = mi.base;
    modEnd_ = mi.end;
    LOGI("libUE4.so base=0x%lx size=0x%zx", modBase_, mi.size);

    if (!mem::GetDataSegments(modBase_, dataStart_, dataEnd_)) {
        LOGE("cannot locate data segment");
        return false;
    }
    LOGI("data seg 0x%lx - 0x%lx", dataStart_, dataEnd_);

    // 若配置里给了 GNames/GObjects，直接信任；否则扫描
    const bool haveNames = g_off.GNames && mem::IsValid(mem::R<uintptr_t>(modBase_ + g_off.GNames));
    if (haveNames) {
        gNames_ = modBase_ + g_off.GNames;
        LOGI("GNames via config 0x%lx", gNames_);
    } else if (!LocateGNames()) {
        return false;
    }

    const bool haveObjects = g_off.GObjects && mem::IsValid(mem::R<uintptr_t>(modBase_ + g_off.GObjects));
    if (haveObjects) {
        gObjects_ = modBase_ + g_off.GObjects;
        LOGI("GObjects via config 0x%lx", gObjects_);
    } else if (!LocateGObjects()) {
        return false;
    }

    if (!LocateGWorld()) return false;

    ready_ = true;
    LOGI("=== UE4 init OK ===");
    return true;
}

// ============================ 本地玩家链路 ============================

bool UE4::FindLocalPlayer() {
    // 路线 1：World -> GameInstance -> LocalPlayers[0] -> PlayerController
    const uintptr_t gi = mem::R<uintptr_t>(world_ + g_off.off_World_OwningGameInstance);
    if (mem::IsValid(gi) && GetClassName(gi) == "GameInstance") {
        gameInstance_ = gi;
        const mem::TArray lps = mem::ReadTArray(gi, g_off.off_GameInstance_LocalPlayers);
        if (lps.num > 0 && mem::IsValid(lps.data)) {
            const uintptr_t lp = mem::R<uintptr_t>(lps.data);
            if (mem::IsValid(lp)) {
                localPlayer_ = lp;
                const uintptr_t pc = mem::R<uintptr_t>(lp + g_off.off_LocalPlayer_PlayerController);
                if (mem::IsValid(pc) && GetClassName(pc).find("PlayerController") != std::string::npos)
                    localPC_ = pc;
            }
        }
    }

    // 路线 2：直接扫 GObjects 找 PlayerController（对魔改版本更稳）
    if (!localPC_) {
        ObjArrayWalker w;
        if (w.Start(gObjects_)) {
            uintptr_t cache[64][2]{};
            int cacheLen = 0;
            const int limit = std::min(w.numElements, g_off.objScanLimit);
            for (int i = 1; i < limit; ++i) {
                const uintptr_t obj = w.At(i, cache, cacheLen);
                if (!mem::IsValid(obj)) continue;
                if (GetClassName(obj) != "PlayerController") continue;
                // 只认本地的（PlayerController 一定挂在 ULocalPlayer 的 Outer 链上）
                localPC_ = obj;
                break;
            }
        }
    }

    if (!localPC_) return false;
    camMgr_ = mem::R<uintptr_t>(localPC_ + g_off.off_PC_PlayerCameraManager);
    localPawn_ = mem::R<uintptr_t>(localPC_ + g_off.off_PC_AcknowledgedPawn);
    return mem::IsValid(camMgr_);
}

// ============================ 相机 ============================

static bool ReadPOV(uintptr_t camMgr, FMinimalViewInfo& pov) {
    if (!mem::IsValid(camMgr)) return false;
    const uintptr_t base = camMgr + g_off.off_CamMgr_CameraCache + g_off.off_CamMgr_POV;
    pov.location.x = mem::R<float>(base + g_off.off_POV_Location + 0);
    pov.location.y = mem::R<float>(base + g_off.off_POV_Location + 4);
    pov.location.z = mem::R<float>(base + g_off.off_POV_Location + 8);
    pov.rotation.pitch = mem::R<float>(base + g_off.off_POV_Rotation + 0);
    pov.rotation.yaw = mem::R<float>(base + g_off.off_POV_Rotation + 4);
    pov.rotation.roll = mem::R<float>(base + g_off.off_POV_Rotation + 8);
    pov.fov = mem::R<float>(base + g_off.off_POV_FOV);

    if (pov.fov <= 1.f || pov.fov > 179.f) return false;
    if (!std::isfinite(pov.location.x) || !std::isfinite(pov.location.z)) return false;
    if (pov.location.Length() < 100.f) return false;   // 00000000 之类的垃圾值
    return true;
}

// ============================ 武器名处理 ============================

// UE4 里的武器对象名长这样：ShootWeapon_RPK_C / BP_RPK_Weapon_C_0 / Weapon_M249_C
// 剥掉前后缀，只留中间的武器代号，才能直接显示给人看。
static std::string CleanWeaponName(const std::string& raw) {
    if (raw.empty()) return "";

    std::string s = raw;

    // 去掉 CDO / 实例编号后缀：_C、_C_0、_0、_12
    auto stripTail = [&](const char* suffix) {
        const size_t n = strlen(suffix);
        while (s.size() >= n && s.compare(s.size() - n, n, suffix) == 0) s.resize(s.size() - n);
    };
    // 反复剥离，处理 _C_0 这种叠加
    for (int guard = 0; guard < 4; ++guard) {
        const size_t before = s.size();
        stripTail("_C");
        // 纯数字后缀
        size_t i = s.size();
        size_t digits = 0;
        while (i > 0 && isdigit(static_cast<unsigned char>(s[i - 1]))) { --i; ++digits; }
        if (digits > 0) {
            s.resize(i);
            if (!s.empty() && s.back() == '_') s.pop_back();
        }
        if (s.size() == before) break;
    }

    // 去掉常见前缀
    static const char* kPrefixes[] = {"ShootWeapon_", "Weapon_", "BP_", "B_", "W_", "Item_",
                                      "SK_", "SKM_", "SM_", "Default__"};
    bool stripped = true;
    while (stripped) {
        stripped = false;
        for (const char* pre : kPrefixes) {
            const size_t n = strlen(pre);
            if (s.size() > n && s.compare(0, n, pre) == 0) {
                s = s.substr(n);
                stripped = true;
                break;
            }
        }
    }

    // 去掉常见中缀/后缀装饰
    static const char* kNoise[] = {"_Weapon", "Weapon", "_Gun", "_Rifle", "_MachineGun"};
    for (const char* nz : kNoise) {
        const size_t n = strlen(nz);
        size_t pos;
        while ((pos = s.find(nz)) != std::string::npos) s.erase(pos, n);
    }

    // 下划线换空格（有的蓝图层级还会带路径，取最后一段）
    const size_t slash = s.rfind('/');
    if (slash != std::string::npos) s = s.substr(slash + 1);
    for (auto& c : s)
        if (c == '_') c = ' ';

    // 压缩连续空格
    std::string out;
    out.reserve(s.size());
    bool lastSpace = true;
    for (char c : s) {
        if (c == ' ') {
            if (!lastSpace) out.push_back(c);
            lastSpace = true;
        } else {
            out.push_back(c);
            lastSpace = false;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// 大小写不敏感的子串匹配：highlightWeapon 是逗号分隔的关键字表
static bool MatchHighlight(const std::string& weapon) {
    if (weapon.empty() || !g_cfg.weaponHighlightOn) return false;
    std::string lower;
    lower.reserve(weapon.size());
    for (char c : weapon) lower.push_back(static_cast<char>(tolower(static_cast<unsigned char>(c))));

    const char* p = g_cfg.highlightWeapon;
    while (*p) {
        while (*p == ',' || *p == ' ') ++p;
        if (!*p) break;
        const char* start = p;
        while (*p && *p != ',') ++p;
        std::string key(start, static_cast<size_t>(p - start));
        while (!key.empty() && key.back() == ' ') key.pop_back();
        if (key.empty()) continue;
        for (auto& c : key) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        if (lower.find(key) != std::string::npos) return true;
    }
    return false;
}

// ============================ 骨骼 ============================

bool UE4::ReadBones(uintptr_t meshAddr, BoneSet& out) const {
    if (!mem::IsValid(meshAddr)) return false;

    // ComponentToWorld
    FTransform c2w;
    mem::ReadRaw(meshAddr + g_off.off_Mesh_ComponentToWorld, &c2w, sizeof(FTransform));
    if (!std::isfinite(c2w.translation.x) || c2w.translation.Length() < 100.f) return false;

    const mem::TArray bases = mem::ReadTArray(meshAddr, g_off.off_Mesh_SpaceBases);
    if (!mem::IsValid(bases.data) || bases.num < 20) return false;

    auto bone = [&](int idx, Vec3& dst) -> bool {
        if (idx < 0 || idx >= bases.num) return false;
        FTransform local;
        mem::ReadRaw(bases.data + static_cast<uintptr_t>(idx) * sizeof(FTransform), &local, sizeof(FTransform));
        const FTransform world = local.Mul(c2w);
        if (!std::isfinite(world.translation.x)) return false;
        dst = world.translation;
        return true;
    };

    bool ok = true;
    ok &= bone(g_off.boneHead, out.head);
    ok &= bone(g_off.boneNeck, out.neck);
    ok &= bone(g_off.boneChest, out.chest);
    ok &= bone(g_off.bonePelvis, out.pelvis);
    ok &= bone(g_off.boneLUpperArm, out.lUpperArm);
    ok &= bone(g_off.boneRUpperArm, out.rUpperArm);
    ok &= bone(g_off.boneLForearm, out.lForearm);
    ok &= bone(g_off.boneRForearm, out.rForearm);
    ok &= bone(g_off.boneLHand, out.lHand);
    ok &= bone(g_off.boneRHand, out.rHand);
    ok &= bone(g_off.boneLThigh, out.lThigh);
    ok &= bone(g_off.boneRThigh, out.rThigh);
    ok &= bone(g_off.boneLCalf, out.lCalf);
    ok &= bone(g_off.boneRCalf, out.rCalf);
    ok &= bone(g_off.boneLFoot, out.lFoot);
    ok &= bone(g_off.boneRFoot, out.rFoot);

    out.valid = ok;
    return ok;
}

// ============================ Actor 收集 ============================

bool UE4::IsPlayerActor(uintptr_t actor) const {
    const std::string cls = GetClassName(actor);
    // 和平精英的人形实体类名（含玩家、机器人、观战单位）
    return cls == "PlayerPawn" || cls == "Character" || cls == "Pawn" ||
           cls == "PlayerCharacter" || cls.find("PlayerPawn") != std::string::npos;
}

void UE4::CollectActors() {
    actors_.clear();
    if (!mem::IsValid(world_)) return;
    const uintptr_t level = mem::R<uintptr_t>(world_ + g_off.off_World_PersistentLevel);
    if (!mem::IsValid(level)) return;
    const mem::TArray arr = mem::ReadTArray(level, g_off.off_Level_Actors);
    if (!mem::IsValid(arr.data) || arr.num <= 0) return;
    const int n = std::min(arr.num, 8192);
    actors_.reserve(n);
    for (int i = 0; i < n; ++i) {
        const uintptr_t a = mem::R<uintptr_t>(arr.data + static_cast<uintptr_t>(i) * 8);
        if (mem::IsValid(a)) actors_.push_back(a);
    }
}

// ============================ 每帧更新 ============================

void UE4::Update() {
    if (!ready_) return;

    // World 可能因切图而失效，做一次存活校验
    if (!mem::IsValid(world_) || GetClassName(world_) != "World") {
        world_ = 0;
        if (!LocateGWorld()) { ready_ = false; return; }
    }

    if (!mem::IsValid(localPC_) || !mem::IsValid(camMgr_)) {
        if (!FindLocalPlayer()) return;
    }

    FMinimalViewInfo pov;
    if (ReadPOV(camMgr_, pov)) camera_ = pov;
    else return;

    // 本地 pawn 可能重生
    if (!mem::IsValid(localPawn_))
        localPawn_ = mem::R<uintptr_t>(localPC_ + g_off.off_PC_AcknowledgedPawn);

    Vec3 selfPos = camera_.location;
    if (mem::IsValid(localPawn_)) {
        const uintptr_t root = mem::R<uintptr_t>(localPawn_ + g_off.off_Actor_RootComponent);
        if (mem::IsValid(root)) {
            Vec3 p;
            mem::ReadRaw(root + 0x1C0, &p, sizeof(Vec3));  // USceneComponent::RelativeLocation 兜底
            if (std::isfinite(p.x) && p.Length() > 100.f) selfPos = p;
        }
    }

    players_.clear();
    CollectActors();

    for (uintptr_t actor : actors_) {
        if (actor == localPawn_) continue;
        if (!IsPlayerActor(actor)) continue;

        const uintptr_t mesh = mem::R<uintptr_t>(actor + g_off.off_Actor_Mesh);
        if (!mem::IsValid(mesh)) continue;

        BoneSet bones;
        if (!ReadBones(mesh, bones)) continue;

        PlayerInfo pi;
        pi.actor = actor;
        pi.bones = bones;
        pi.origin = bones.pelvis;
        pi.distance = camera_.location.Dist(bones.head);  // UE4 世界单位即厘米

        // 血量
        if (g_off.off_Pawn_Health) {
            const float hp = mem::R<float>(actor + g_off.off_Pawn_Health);
            if (std::isfinite(hp) && hp >= -1.f && hp <= 1000.f) pi.health = hp;
        }

        // 队伍
        if (g_off.off_Pawn_TeamID) {
            const int32_t t = mem::R<int32_t>(actor + g_off.off_Pawn_TeamID);
            if (t >= 0 && t < 64) pi.teamId = t;
        }

        // 死亡标记
        if (g_off.off_Pawn_bDead)
            pi.dead = mem::R<uint8_t>(actor + g_off.off_Pawn_bDead) != 0;

        // 手持武器
        if (g_cfg.drawWeapon && g_off.off_Pawn_CurrentWeapon) {
            const uintptr_t wpn = mem::R<uintptr_t>(actor + g_off.off_Pawn_CurrentWeapon);
            if (mem::IsValid(wpn)) {
                std::string wn = GetObjectName(wpn);
                if (wn.empty()) wn = GetClassName(wpn);
                pi.weapon = CleanWeaponName(wn);
                pi.weaponHighlight = MatchHighlight(pi.weapon);
            }
        }

        // 名字：优先 APlayerState::PlayerName
        const uintptr_t ps = mem::R<uintptr_t>(actor + g_off.off_Pawn_PlayerState);
        if (mem::IsValid(ps)) {
            pi.state = ps;
            const uintptr_t nameSlot = mem::R<uintptr_t>(ps + g_off.off_PS_PlayerName);
            if (mem::IsValid(nameSlot)) pi.name = mem::ReadFString(ps + g_off.off_PS_PlayerName);
            if (pi.name.empty()) pi.name = "BOT";
        } else {
            pi.name = "BOT";
        }

        // 包围盒：用骨骼点 + 头身厚度推算
        Vec3 mn = bones.head, mx = bones.head;
        auto expand = [&](const Vec3& v) {
            mn.x = std::min(mn.x, v.x); mn.y = std::min(mn.y, v.y); mn.z = std::min(mn.z, v.z);
            mx.x = std::max(mx.x, v.x); mx.y = std::max(mx.y, v.y); mx.z = std::max(mx.z, v.z);
        };
        expand(bones.lFoot); expand(bones.rFoot); expand(bones.lHand); expand(bones.rHand);
        expand(bones.pelvis); expand(bones.chest);
        const Vec3 c = (mn + mx) * 0.5f;
        const Vec3 ext = (mx - mn) * 0.5f;
        const float halfW = std::max(ext.x, 22.f);
        const float halfD = std::max(ext.y, 22.f);
        pi.boxMin = {c.x - halfW, c.y - halfD, mn.z};
        pi.boxMax = {c.x + halfW, c.y + halfD, mx.z};

        players_.push_back(std::move(pi));
    }

    if (g_cfg.maxDistance < 90000.f) {
        players_.erase(std::remove_if(players_.begin(), players_.end(),
                                      [](const PlayerInfo& p) { return p.distance > g_cfg.maxDistance; }),
                       players_.end());
    }
    std::sort(players_.begin(), players_.end(),
              [](const PlayerInfo& a, const PlayerInfo& b) { return a.distance < b.distance; });
}

// ============================ 投影 ============================

bool W2S(const Vec3& world, const FMinimalViewInfo& cam, int W, int H, Vec2& out) {
    if (!W || !H) return false;

    // 世界 -> 相机空间（先平移，再按相机欧拉角取逆旋转）
    const Vec3 delta = world - cam.location;
    const Vec3 c = RotateByInverse(cam.rotation, delta);
    if (c.x < 1.f) return false;   // UE4 相机朝 +X，X<=0 表示在身后

    const float aspect = static_cast<float>(W) / static_cast<float>(H);

    // UE4 的 FMinimalViewInfo.FOV 通常为水平视角（16:9 下约 90）。
    // 若画出来人物框整体偏胖/偏瘦，把 cfg 里的 fovIsHorizontal 置 0 走垂直分支。
    float tanHalf;
    if (g_cfg.fovIsHorizontal)
        tanHalf = std::tan(cam.fov * DEG2RAD * 0.5f);
    else
        tanHalf = std::tan(cam.fov * DEG2RAD * 0.5f) * aspect;
    if (!(tanHalf > 1e-4f)) return false;

    const float ndcX = c.y / (c.x * tanHalf);
    const float ndcY = c.z * aspect / (c.x * tanHalf);
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY)) return false;

    out.x = (static_cast<float>(W) * 0.5f) * (1.f + ndcX);
    out.y = (static_cast<float>(H) * 0.5f) * (1.f - ndcY);

    if (out.x < -W || out.x > W * 2.f) return false;
    if (out.y < -H || out.y > H * 2.f) return false;
    return true;
}

bool UE4::WorldToScreen(const Vec3& world, Vec2& out) const {
    return W2S(world, camera_, g_cfg.screenW, g_cfg.screenH, out);
}

void UE4::DumpState() const {
    LOGI("---- UE4 STATE ----");
    LOGI("gworld=%lx gnames=%lx gobjects=%lx", world_, gNames_, gObjects_);
    LOGI("pc=%lx pawn=%lx cam=%lx", localPC_, localPawn_, camMgr_);
    LOGI("cam pos=(%.1f %.1f %.1f) rot=(%.1f %.1f) fov=%.1f",
         camera_.location.x, camera_.location.y, camera_.location.z,
         camera_.rotation.pitch, camera_.rotation.yaw, camera_.fov);
    LOGI("actors=%zu players=%zu", actors_.size(), players_.size());
    for (size_t i = 0; i < players_.size() && i < 8; ++i) {
        const auto& p = players_[i];
        LOGI("  [%zu] %s dist=%.0fcm hp=%.0f team=%d bones=%d", i, p.name.c_str(), p.distance,
             p.health, p.teamId, p.bones.valid ? 1 : 0);
    }
}

// ============================================================
//                      偏移自探测
// 思路：不猜偏移，而是「按语义找字段」——
//   结构体里哪个字段指向的对象类名是 Level，那个字段就是 PersistentLevel。
// 这样任意 UE4 版本 / 任意服都不需要硬编码。
// ============================================================

// 在对象 [start,end] 范围内按 8 字节步进，返回第一个让 pred 为真的字段偏移
int UE4::ProbeField(uintptr_t obj, int start, int end,
                    const std::function<bool(uintptr_t)>& pred) const {
    if (!mem::IsValid(obj)) return -1;
    for (int off = start; off <= end; off += 8) {
        const uintptr_t v = mem::R<uintptr_t>(obj + off);
        if (!mem::IsValid(v)) continue;
        if (pred(v)) return off;
    }
    return -1;
}

// Level 上的 TArray 很多，Actors 的特征是：num 大，且每个元素都是能解析出类名的对象
int UE4::ProbeActorArray(uintptr_t level) const {
    int best = -1, bestNum = 0;
    for (int off = 0; off <= 0x400; off += 8) {
        const mem::TArray a = mem::ReadTArray(level, off);
        if (!mem::IsValid(a.data) || a.num < 1 || a.num > 300000) continue;
        const int probe = std::min(a.num, 3);
        int ok = 0;
        for (int i = 0; i < probe; ++i) {
            const uintptr_t e = mem::R<uintptr_t>(a.data + static_cast<uintptr_t>(i) * 8);
            if (mem::IsValid(e) && !GetClassName(e).empty()) ++ok;
        }
        if (ok < probe) continue;
        if (a.num > bestNum) { bestNum = a.num; best = off; }
    }
    return best;
}

// 骨骼数组特征：元素是 FTransform，四元数必须是归一化的
int UE4::ProbeTransformArray(uintptr_t mesh) const {
    for (int off = 0; off <= 0x1000; off += 8) {
        const mem::TArray a = mem::ReadTArray(mesh, off);
        if (!mem::IsValid(a.data) || a.num < 30 || a.num > 4000) continue;
        int ok = 0;
        for (int i = 0; i < 4; ++i) {
            FTransform t{};
            if (mem::ReadRaw(a.data + static_cast<uintptr_t>(i) * sizeof(FTransform), &t,
                             sizeof(FTransform)) != sizeof(FTransform))
                break;
            const float q2 = t.rotation.x * t.rotation.x + t.rotation.y * t.rotation.y +
                             t.rotation.z * t.rotation.z + t.rotation.w * t.rotation.w;
            if (std::fabs(q2 - 1.f) < 0.02f) ++ok;
        }
        if (ok >= 4) return off;
    }
    return -1;
}

// ComponentToWorld 单独看不好确认，用已知的 SpaceBases 反算骨骼世界坐标来交叉验证：
// 真正的 c2w 能让所有骨骼落在一个「人体尺寸」的包围盒里。
int UE4::ProbeComponentToWorld(uintptr_t mesh) const {
    // 先用当前配置的 SpaceBases 偏移
    mem::TArray bases = mem::ReadTArray(mesh, g_off.off_Mesh_SpaceBases);
    if (!mem::IsValid(bases.data) || bases.num < 30) {
        const int alt = ProbeTransformArray(mesh);
        if (alt < 0) return -1;
        bases = mem::ReadTArray(mesh, alt);
        if (!mem::IsValid(bases.data) || bases.num < 30) return -1;
    }

    for (int off = 0; off <= 0x900; off += 0x10) {   // FTransform 16 字节对齐
        FTransform c2w{};
        if (mem::ReadRaw(mesh + off, &c2w, sizeof(FTransform)) != sizeof(FTransform)) continue;

        const float q2 = c2w.rotation.x * c2w.rotation.x + c2w.rotation.y * c2w.rotation.y +
                         c2w.rotation.z * c2w.rotation.z + c2w.rotation.w * c2w.rotation.w;
        if (std::fabs(q2 - 1.f) > 0.02f) continue;

        const float len = c2w.translation.Length();
        if (len < 100.f || len > 5.0e6f) continue;

        // 交叉验证：把所有骨骼变换到世界，跨度必须是人体尺寸
        Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
        bool ok = true;
        for (int i = 0; i < 8 && i < bases.num; ++i) {
            FTransform loc{};
            if (mem::ReadRaw(bases.data + static_cast<uintptr_t>(i) * sizeof(FTransform), &loc,
                             sizeof(FTransform)) != sizeof(FTransform)) { ok = false; break; }
            const Vec3 w = loc.Mul(c2w).translation;
            if (!std::isfinite(w.x) || !std::isfinite(w.y) || !std::isfinite(w.z)) { ok = false; break; }
            mn.x = std::min(mn.x, w.x); mn.y = std::min(mn.y, w.y); mn.z = std::min(mn.z, w.z);
            mx.x = std::max(mx.x, w.x); mx.y = std::max(mx.y, w.y); mx.z = std::max(mx.z, w.z);
        }
        if (!ok) continue;

        const Vec3 ext = mx - mn;
        // 人体骨架跨度：不超过 5 米，且至少有 10 厘米
        if (ext.x > 500.f || ext.y > 500.f || ext.z > 500.f) continue;
        if (ext.Length() < 1.f) continue;
        return off;
    }
    return -1;
}

void UE4::DumpBoneCandidates(uintptr_t mesh) const {
    if (!mem::IsValid(mesh)) return;
    const mem::TArray bases = mem::ReadTArray(mesh, g_off.off_Mesh_SpaceBases);
    if (!mem::IsValid(bases.data) || bases.num < 10) {
        LOGI("  [骨骼校准] SpaceBases 无效，先把 off_Mesh_SpaceBases 校准好");
        return;
    }
    FTransform c2w{};
    if (mem::ReadRaw(mesh + g_off.off_Mesh_ComponentToWorld, &c2w, sizeof(FTransform)) !=
        sizeof(FTransform)) {
        LOGI("  [骨骼校准] ComponentToWorld 读取失败");
        return;
    }

    struct Entry { int idx; float z; float x; float y; };
    std::vector<Entry> list;
    list.reserve(static_cast<size_t>(bases.num));
    for (int i = 0; i < bases.num; ++i) {
        FTransform loc{};
        if (mem::ReadRaw(bases.data + static_cast<uintptr_t>(i) * sizeof(FTransform), &loc,
                         sizeof(FTransform)) != sizeof(FTransform)) continue;
        const Vec3 w = loc.Mul(c2w).translation;
        if (!std::isfinite(w.z)) continue;
        list.push_back({i, w.z, w.x, w.y});
    }
    if (list.empty()) return;

    std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) { return a.z > b.z; });

    LOGI("  [骨骼校准] 共 %d 根骨骼，按世界 Z 从高到低：", bases.num);
    const int show = std::min<int>(10, static_cast<int>(list.size()));
    for (int i = 0; i < show; ++i)
        LOGI("    Z#%-2d  bone[%3d]  z=%8.1f  (%.0f, %.0f)", i, list[i].idx, list[i].z,
             list[i].x, list[i].y);
    LOGI("    ... 中间 %d 根省略 ...", static_cast<int>(list.size()) - show * 2 > 0
                                           ? static_cast<int>(list.size()) - show * 2 : 0);
    for (int i = std::max(0, static_cast<int>(list.size()) - show);
         i < static_cast<int>(list.size()); ++i)
        LOGI("    Z#%-2d  bone[%3d]  z=%8.1f  (%.0f, %.0f)",
             static_cast<int>(list.size()) - i, list[i].idx, list[i].z, list[i].x, list[i].y);

    const float topZ = list.front().z;
    const float botZ = list.back().z;
    const float height = topZ - botZ;
    LOGI("  [骨骼校准] 身高跨度 = %.1f cm", height);
    if (height > 50.f) {
        // 按人体比例给建议：头顶 / 骨盆(约 45%) / 脚底
        auto nearest = [&](float targetZ) {
            int best = -1;
            float bestD = 1e9f;
            for (const auto& e : list) {
                const float d = std::fabs(e.z - targetZ);
                if (d < bestD) { bestD = d; best = e.idx; }
            }
            return best;
        };
        LOGI("    建议 boneHead   = %d  (最高点)", list.front().idx);
        LOGI("    建议 bonePelvis = %d  (约 45%% 身高处)", nearest(botZ + height * 0.45f));
        LOGI("    建议 boneLFoot/RFoot = 最低点附近，看上面 Z# 最大的两项");
        LOGI("    确认后写进 espc.cfg 的 boneHead / bonePelvis 等字段");
    }
}

static void SaveProbeFile(const Offsets& o) {
    FILE* fp = fopen("/data/local/tmp/espc.probe", "w");
    if (!fp) return;
    fprintf(fp, "# AutoProbe 结果 —— 直接复制到 espc.cfg 覆盖对应行\n");
    fprintf(fp, "off_World_PersistentLevel=0x%X\n", o.off_World_PersistentLevel);
    fprintf(fp, "off_World_OwningGameInstance=0x%X\n", o.off_World_OwningGameInstance);
    fprintf(fp, "off_Level_Actors=0x%X\n", o.off_Level_Actors);
    fprintf(fp, "off_GameInstance_LocalPlayers=0x%X\n", o.off_GameInstance_LocalPlayers);
    fprintf(fp, "off_LocalPlayer_PlayerController=0x%X\n", o.off_LocalPlayer_PlayerController);
    fprintf(fp, "off_PC_PlayerCameraManager=0x%X\n", o.off_PC_PlayerCameraManager);
    fprintf(fp, "off_PC_AcknowledgedPawn=0x%X\n", o.off_PC_AcknowledgedPawn);
    fprintf(fp, "off_PC_PlayerState=0x%X\n", o.off_PC_PlayerState);
    fprintf(fp, "off_CamMgr_CameraCache=0x%X\n", o.off_CamMgr_CameraCache);
    fprintf(fp, "off_Actor_Mesh=0x%X\n", o.off_Actor_Mesh);
    fprintf(fp, "off_Mesh_SpaceBases=0x%X\n", o.off_Mesh_SpaceBases);
    fprintf(fp, "off_Mesh_ComponentToWorld=0x%X\n", o.off_Mesh_ComponentToWorld);
    fprintf(fp, "off_Pawn_PlayerState=0x%X\n", o.off_Pawn_PlayerState);
    fprintf(fp, "off_PS_PlayerName=0x%X\n", o.off_PS_PlayerName);
    fclose(fp);
    LOGI("探测结果已写入 /data/local/tmp/espc.probe");
}

void UE4::AutoProbe(bool apply) {
    LOGI("========== AutoProbe 开始（按语义找字段，不依赖硬编码偏移） ==========");

    if (!mem::IsValid(world_) || GetClassName(world_) != "World") {
        if (!LocateGWorld()) {
            LOGE("AutoProbe 中止：UWorld 定位失败");
            return;
        }
    }

    Offsets o = g_off;   // 以现有配置为底，只覆盖探测成功的项
    bool allOk = true;

    // ---- 1. World -> PersistentLevel ----
    int off = ProbeField(world_, 0x00, 0x300, [this](uintptr_t v) {
        return GetClassName(v) == "Level";
    });
    if (off < 0) { LOGE("  [!] PersistentLevel 探测失败"); return; }
    o.off_World_PersistentLevel = off;
    const uintptr_t level = mem::R<uintptr_t>(world_ + off);
    LOGI("  off_World_PersistentLevel   = 0x%X  (Level=%lx)", off, static_cast<unsigned long>(level));

    // ---- 2. World -> GameInstance ----
    off = ProbeField(world_, 0x00, 0x600, [this](uintptr_t v) {
        return GetClassName(v) == "GameInstance";
    });
    uintptr_t gi = 0;
    if (off >= 0) {
        o.off_World_OwningGameInstance = off;
        gi = mem::R<uintptr_t>(world_ + off);
        LOGI("  off_World_OwningGameInstance= 0x%X  (GI=%lx)", off, static_cast<unsigned long>(gi));
    } else {
        LOGI("  [!] GameInstance 探测失败，改用对象池直接找 PlayerController");
        allOk = false;
    }

    // ---- 3. Level -> Actors ----
    off = ProbeActorArray(level);
    if (off < 0) { LOGE("  [!] Actors 数组探测失败"); return; }
    o.off_Level_Actors = off;
    const mem::TArray actors = mem::ReadTArray(level, off);
    LOGI("  off_Level_Actors            = 0x%X  (num=%d)", off, actors.num);

    // ---- 4. 找本地 PlayerController ----
    uintptr_t pc = 0;
    if (gi) {
        int lpOff = -1;
        for (int o2 = 0x00; o2 <= 0x200; o2 += 8) {
            const mem::TArray a = mem::ReadTArray(gi, o2);
            if (!mem::IsValid(a.data) || a.num < 1 || a.num > 8) continue;
            const uintptr_t e = mem::R<uintptr_t>(a.data);
            if (!mem::IsValid(e)) continue;
            if (GetClassName(e).find("LocalPlayer") != std::string::npos) { lpOff = o2; break; }
        }
        if (lpOff >= 0) {
            o.off_GameInstance_LocalPlayers = lpOff;
            const mem::TArray lps = mem::ReadTArray(gi, lpOff);
            LOGI("  off_GameInstance_LocalPlayers= 0x%X (num=%d)", lpOff, lps.num);
            if (mem::IsValid(lps.data) && lps.num > 0) {
                const uintptr_t lp = mem::R<uintptr_t>(lps.data);
                const int pcOff = ProbeField(lp, 0x00, 0x200, [this](uintptr_t v) {
                    return GetClassName(v).find("PlayerController") != std::string::npos;
                });
                if (pcOff >= 0) {
                    o.off_LocalPlayer_PlayerController = pcOff;
                    pc = mem::R<uintptr_t>(lp + pcOff);
                    LOGI("  off_LocalPlayer_PlayerController=0x%X (PC=%lx)", pcOff,
                         static_cast<unsigned long>(pc));
                }
            }
        }
    }
    if (!mem::IsValid(pc)) {
        // 兜底：对象池里找 PlayerController
        ObjArrayWalker w;
        if (w.Start(gObjects_)) {
            uintptr_t cache[64][2]{};
            int cacheLen = 0;
            const int limit = std::min(w.numElements, g_off.objScanLimit);
            for (int i = 1; i < limit && !mem::IsValid(pc); ++i) {
                const uintptr_t obj = w.At(i, cache, cacheLen);
                if (!mem::IsValid(obj)) continue;
                const std::string c = GetClassName(obj);
                if (c == "PlayerController" || c.find("PlayerController") != std::string::npos) {
                    pc = obj;
                    LOGI("  [fallback] PlayerController = %lx", static_cast<unsigned long>(pc));
                }
            }
        }
    }
    if (!mem::IsValid(pc)) { LOGE("  [!] PlayerController 找不到，中止"); return; }

    // ---- 5. PC -> CameraManager ----
    off = ProbeField(pc, 0x00, 0x800, [this](uintptr_t v) {
        return GetClassName(v).find("PlayerCameraManager") != std::string::npos;
    });
    if (off < 0) { LOGE("  [!] CameraManager 探测失败"); allOk = false; }
    else {
        o.off_PC_PlayerCameraManager = off;
        const uintptr_t cam = mem::R<uintptr_t>(pc + off);
        LOGI("  off_PC_PlayerCameraManager = 0x%X (cam=%lx)", off, static_cast<unsigned long>(cam));

        // ---- 5b. CameraManager -> CameraCache（POV 里一定有合理 FOV 和坐标） ----
        // CameraCache 有个麻烦：多个 (cache, pov) 组合指向同一个地址，都「对」。
        // 例：0x3F0+0x40、0x420+0x10、0x430+0x00 读到的 POV 完全一样。
        // 标准 UE4 布局是 FCameraCacheEntry{ TimeStamp; Pad[0xC]; POV } —— POV 固定在 +0x10。
        // 所以先按 +0x10 起步搜，命中就是标准解；搜不到再退回 0 起的兜底轮。
        auto tryCache = [&](int pov) -> int {
            for (int c = 0x100; c <= 0x900; c += 0x10) {
                const uintptr_t base = cam + c + pov;
                const float fov = mem::R<float>(base + o.off_POV_FOV);
                if (!(fov > 30.f && fov < 160.f)) continue;
                const Vec3 loc(mem::R<float>(base + 0), mem::R<float>(base + 4),
                               mem::R<float>(base + 8));
                if (!std::isfinite(loc.x) || loc.Length() < 100.f || loc.Length() > 1.0e7f) continue;
                return c;
            }
            return -1;
        };

        int cacheOff = -1;
        for (int pov = 0x10; pov <= 0x40 && cacheOff < 0; pov += 0x8) {
            const int c = tryCache(pov);
            if (c > 0) { cacheOff = c; o.off_CamMgr_POV = pov; }
        }
        if (cacheOff < 0) {   // 兜底：POV 可能就在 +0x00
            for (int pov = 0; pov < 0x10 && cacheOff < 0; pov += 0x8) {
                const int c = tryCache(pov);
                if (c > 0) { cacheOff = c; o.off_CamMgr_POV = pov; }
            }
        }
        if (cacheOff >= 0) {
            o.off_CamMgr_CameraCache = cacheOff;
            LOGI("  off_CamMgr_CameraCache     = 0x%X (POV=0x%X)", cacheOff, o.off_CamMgr_POV);
        } else {
            LOGI("  [!] CameraCache 探测失败");
            allOk = false;
        }
    }

    // ---- 6. PC -> Pawn ----
    off = ProbeField(pc, 0x00, 0x600, [this](uintptr_t v) {
        const std::string c = GetClassName(v);
        return c.find("Pawn") != std::string::npos || c == "Character";
    });
    if (off >= 0) {
        o.off_PC_AcknowledgedPawn = off;
        LOGI("  off_PC_AcknowledgedPawn    = 0x%X", off);
    } else {
        LOGI("  [!] Pawn 探测失败（对局外常见）");
    }

    // ---- 7. 用 Actors 里的角色探 Mesh / SpaceBases / ComponentToWorld ----
    uintptr_t sampleActor = 0;
    const int n = std::min(actors.num, 512);
    for (int i = 0; i < n && !mem::IsValid(sampleActor); ++i) {
        const uintptr_t a = mem::R<uintptr_t>(actors.data + static_cast<uintptr_t>(i) * 8);
        if (!mem::IsValid(a)) continue;
        const std::string c = GetClassName(a);
        if (c.find("Pawn") != std::string::npos || c == "Character" ||
            c.find("Character") != std::string::npos)
            sampleActor = a;
    }

    if (mem::IsValid(sampleActor)) {
        LOGI("  样本 Actor 类名 = %s", GetClassName(sampleActor).c_str());

        off = ProbeField(sampleActor, 0x00, 0x600, [this](uintptr_t v) {
            return GetClassName(v).find("SkeletalMeshComponent") != std::string::npos;
        });
        if (off >= 0) {
            o.off_Actor_Mesh = off;
            const uintptr_t mesh = mem::R<uintptr_t>(sampleActor + off);
            LOGI("  off_Actor_Mesh             = 0x%X (mesh=%lx)", off,
                 static_cast<unsigned long>(mesh));

            const int sb = ProbeTransformArray(mesh);
            if (sb >= 0) {
                o.off_Mesh_SpaceBases = sb;
                LOGI("  off_Mesh_SpaceBases        = 0x%X", sb);

                const int c2w = ProbeComponentToWorld(mesh);
                if (c2w >= 0) {
                    o.off_Mesh_ComponentToWorld = c2w;
                    LOGI("  off_Mesh_ComponentToWorld  = 0x%X", c2w);
                } else {
                    LOGI("  [!] ComponentToWorld 探测失败");
                    allOk = false;
                }
                DumpBoneCandidates(mesh);
            } else {
                LOGI("  [!] SpaceBases 探测失败");
                allOk = false;
            }
        } else {
            LOGI("  [!] SkeletalMeshComponent 探测失败");
            allOk = false;
        }

        // ---- 8. Pawn -> PlayerState -> PlayerName ----
        off = ProbeField(sampleActor, 0x00, 0x800, [this](uintptr_t v) {
            return GetClassName(v).find("PlayerState") != std::string::npos;
        });
        if (off >= 0) {
            o.off_Pawn_PlayerState = off;
            const uintptr_t ps = mem::R<uintptr_t>(sampleActor + off);
            LOGI("  off_Pawn_PlayerState       = 0x%X", off);

            // PlayerName 是 FString：指针有效 + 字符数是 2..32 + 首字符可打印
            for (int no = 0x100; no <= 0x400; no += 8) {
                const uintptr_t data = mem::R<uintptr_t>(ps + no);
                const int32_t num = mem::R<int32_t>(ps + no + 8);
                const int32_t max = mem::R<int32_t>(ps + no + 12);
                if (!mem::IsValid(data) || num < 2 || num > 32 || max < num) continue;
                const uint16_t c0 = mem::R<uint16_t>(data);
                if (c0 < 0x20 || c0 > 0x7E) continue;
                o.off_PS_PlayerName = no;
                LOGI("  off_PS_PlayerName          = 0x%X", no);
                break;
            }
        } else {
            LOGI("  [!] PlayerState 探测失败");
        }

        // ---- 9. 手持武器 ----
        // Pawn 上带 Weapon 字样的字段很多（背包、库存也会命中），
        // 所以额外要求：该对象的对象名清理后非空，才认作当前武器。
        int wOff = -1;
        for (int wo = 0x400; wo <= 0x1400; wo += 8) {
            const uintptr_t v = mem::R<uintptr_t>(sampleActor + wo);
            if (!mem::IsValid(v)) continue;
            const std::string c = GetClassName(v);
            if (c.find("Weapon") == std::string::npos && c.find("Gun") == std::string::npos)
                continue;
            const std::string on = GetObjectName(v);
            if (on.empty()) continue;
            const std::string cleaned = CleanWeaponName(on);
            if (cleaned.size() < 2 || cleaned.size() > 24) continue;
            wOff = wo;
            LOGI("  off_Pawn_CurrentWeapon     = 0x%X  -> '%s' (raw '%s')", wo, cleaned.c_str(),
                 on.c_str());
            break;
        }
        if (wOff >= 0) o.off_Pawn_CurrentWeapon = wOff;
        else LOGI("  [!] 手持武器探测失败（大厅/空手时正常）");
    } else {
        LOGI("  [!] Actors 里没有角色样本（需进入对局后再探测）");
        allOk = false;
    }

    LOGI("========== AutoProbe 结束：%s ==========", allOk ? "全部命中" : "部分失败（见上）");

    if (apply) {
        g_off = o;
        SaveProbeFile(o);
        LOGI("探测结果已应用到当前运行配置");
    } else {
        SaveProbeFile(o);
    }
}
