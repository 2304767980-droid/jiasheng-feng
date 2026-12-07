// cfg.cpp —— /data/local/tmp/espc.cfg 解析
// 格式：key=value，# 或 // 开头为注释
// 支持 16 进制（0x 前缀）与 10 进制
#include "cfg.h"
#include "mem.h"
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <cmath>

Offsets g_off;
Config g_cfg;

namespace {

struct UIntField {
    const char* name;
    uintptr_t Offsets::*p;
};
struct IntField {
    const char* name;
    int Offsets::*p;
};
struct BoolField {
    const char* name;
    bool Config::*p;
};
struct FloatField {
    const char* name;
    float Config::*p;
};
struct IntCfgField {
    const char* name;
    int Config::*p;
};

const UIntField kUInts[] = {
    {"GWorld", &Offsets::GWorld},
    {"GNames", &Offsets::GNames},
    {"GObjects", &Offsets::GObjects},
};

const IntField kInts[] = {
    {"nameChunkBits", &Offsets::nameChunkBits},
    {"maxNameChunks", &Offsets::maxNameChunks},
    {"off_Object_Class", &Offsets::off_Object_Class},
    {"off_Object_Name", &Offsets::off_Object_Name},
    {"off_Object_Outer", &Offsets::off_Object_Outer},
    {"off_Object_Flags", &Offsets::off_Object_Flags},
    {"off_World_PersistentLevel", &Offsets::off_World_PersistentLevel},
    {"off_World_GameInstance", &Offsets::off_World_GameInstance},
    {"off_World_OwningGameInstance", &Offsets::off_World_OwningGameInstance},
    {"off_Level_Actors", &Offsets::off_Level_Actors},
    {"off_Level_ActorsNum", &Offsets::off_Level_ActorsNum},
    {"off_GameInstance_LocalPlayers", &Offsets::off_GameInstance_LocalPlayers},
    {"off_LocalPlayer_PlayerController", &Offsets::off_LocalPlayer_PlayerController},
    {"off_PC_PlayerCameraManager", &Offsets::off_PC_PlayerCameraManager},
    {"off_PC_AcknowledgedPawn", &Offsets::off_PC_AcknowledgedPawn},
    {"off_PC_PlayerState", &Offsets::off_PC_PlayerState},
    {"off_CamMgr_CameraCache", &Offsets::off_CamMgr_CameraCache},
    {"off_CamMgr_POV", &Offsets::off_CamMgr_POV},
    {"off_POV_Location", &Offsets::off_POV_Location},
    {"off_POV_Rotation", &Offsets::off_POV_Rotation},
    {"off_POV_FOV", &Offsets::off_POV_FOV},
    {"off_Actor_RootComponent", &Offsets::off_Actor_RootComponent},
    {"off_Actor_Mesh", &Offsets::off_Actor_Mesh},
    {"off_Actor_bHidden", &Offsets::off_Actor_bHidden},
    {"off_Mesh_SpaceBases", &Offsets::off_Mesh_SpaceBases},
    {"off_Mesh_ComponentToWorld", &Offsets::off_Mesh_ComponentToWorld},
    {"off_Mesh_CachedBoneCount", &Offsets::off_Mesh_CachedBoneCount},
    {"off_Mesh_BoneArray", &Offsets::off_Mesh_BoneArray},
    {"off_Pawn_CurrentWeapon", &Offsets::off_Pawn_CurrentWeapon},
    {"off_Weapon_FireInterval", &Offsets::off_Weapon_FireInterval},
    {"off_PS_PlayerName", &Offsets::off_PS_PlayerName},
    {"off_Pawn_PlayerState", &Offsets::off_Pawn_PlayerState},
    {"off_Pawn_Health", &Offsets::off_Pawn_Health},
    {"off_Pawn_TeamID", &Offsets::off_Pawn_TeamID},
    {"off_Pawn_bDead", &Offsets::off_Pawn_bDead},
    {"objItemStride", &Offsets::objItemStride},
    {"objScanLimit", &Offsets::objScanLimit},
    {"boneHead", &Offsets::boneHead},
    {"boneNeck", &Offsets::boneNeck},
    {"boneChest", &Offsets::boneChest},
    {"bonePelvis", &Offsets::bonePelvis},
    {"boneLUpperArm", &Offsets::boneLUpperArm},
    {"boneRUpperArm", &Offsets::boneRUpperArm},
    {"boneLForearm", &Offsets::boneLForearm},
    {"boneRForearm", &Offsets::boneRForearm},
    {"boneLHand", &Offsets::boneLHand},
    {"boneRHand", &Offsets::boneRHand},
    {"boneLThigh", &Offsets::boneLThigh},
    {"boneRThigh", &Offsets::boneRThigh},
    {"boneLCalf", &Offsets::boneLCalf},
    {"boneRCalf", &Offsets::boneRCalf},
    {"boneLFoot", &Offsets::boneLFoot},
    {"boneRFoot", &Offsets::boneRFoot},
};

const BoolField kBools[] = {
    {"enable", &Config::enable},
    {"drawBox", &Config::drawBox},
    {"drawSkeleton", &Config::drawSkeleton},
    {"drawHealth", &Config::drawHealth},
    {"drawDistance", &Config::drawDistance},
    {"drawName", &Config::drawName},
    {"drawWeapon", &Config::drawWeapon},
    {"weaponHighlightOn", &Config::weaponHighlightOn},
    {"drawLine", &Config::drawLine},
    {"drawBonePoints", &Config::drawBonePoints},
    {"drawRadar", &Config::drawRadar},
    {"radarOnly", &Config::radarOnly},
    {"cornerBox", &Config::cornerBox},
    {"drawTeammate", &Config::drawTeammate},
    {"drawDead", &Config::drawDead},
    {"fovIsHorizontal", &Config::fovIsHorizontal},
    {"autoProbe", &Config::autoProbe},
    {"probeOnStart", &Config::probeOnStart},
    {"stealth", &Config::stealth},
    {"autoFire", &Config::autoFire},
    {"aimAssist", &Config::aimAssist},
    {"rapidFire", &Config::rapidFire},
};

const IntCfgField kCfgInts[] = {
    {"autoFireRadius", &Config::autoFireRadius},
    {"autoFireIntervalMs", &Config::autoFireIntervalMs},
    {"fireButtonX", &Config::fireButtonX},
    {"fireButtonY", &Config::fireButtonY},
    {"aimMaxStep", &Config::aimMaxStep},
    {"aimTouchX", &Config::aimTouchX},
    {"aimTouchY", &Config::aimTouchY},
};

const FloatField kFloats[] = {
    {"maxDistance", &Config::maxDistance},
    {"boxThickness", &Config::boxThickness},
    {"skelThickness", &Config::skelThickness},
    {"textScale", &Config::textScale},
    {"aimFov", &Config::aimFov},
    {"aimStrength", &Config::aimStrength},
    {"aimSensitivity", &Config::aimSensitivity},
    {"rapidFireValue", &Config::rapidFireValue},
};

inline char* Trim(char* s) {
    while (*s && isspace(static_cast<unsigned char>(*s))) ++s;
    char* end = s + strlen(s);
    while (end > s && isspace(static_cast<unsigned char>(end[-1]))) --end;
    *end = 0;
    return s;
}

inline bool ParseBool(const char* v) {
    return !(v[0] == '0' || v[0] == 'f' || v[0] == 'F' || v[0] == 'n' || v[0] == 'N');
}

// 解析 "r,g,b,a"
inline bool ParseColor(const char* v, float out[4]) {
    float c[4]{};
    int n = sscanf(v, "%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3]);
    if (n < 3) return false;
    if (n == 3) c[3] = 1.f;
    for (int i = 0; i < 4; ++i) out[i] = c[i];
    return true;
}

}  // namespace

void LoadConfigFile(const char* path) {
    FILE* fp = fopen(path, "r");
    if (!fp) {
        // 文件不存在时用内置默认值，不报错
        return;
    }

    char line[512];
    int applied = 0;
    while (fgets(line, sizeof(line), fp)) {
        char* p = Trim(line);
        if (!*p || *p == '#' || (p[0] == '/' && p[1] == '/')) continue;

        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* key = Trim(p);
        char* val = Trim(eq + 1);
        if (!*key || !*val) continue;

        bool hit = false;

        for (const auto& f : kUInts) {
            if (strcmp(key, f.name) == 0) {
                g_off.*(f.p) = static_cast<uintptr_t>(strtoull(val, nullptr, 0));
                hit = true;
                break;
            }
        }
        if (!hit) {
            for (const auto& f : kInts) {
                if (strcmp(key, f.name) == 0) {
                    g_off.*(f.p) = static_cast<int>(strtol(val, nullptr, 0));
                    hit = true;
                    break;
                }
            }
        }
        if (!hit) {
            for (const auto& f : kBools) {
                if (strcmp(key, f.name) == 0) {
                    g_cfg.*(f.p) = ParseBool(val);
                    hit = true;
                    break;
                }
            }
        }
        if (!hit) {
            for (const auto& f : kCfgInts) {
                if (strcmp(key, f.name) == 0) {
                    g_cfg.*(f.p) = static_cast<int>(strtol(val, nullptr, 0));
                    hit = true;
                    break;
                }
            }
        }
        if (!hit) {
            for (const auto& f : kFloats) {
                if (strcmp(key, f.name) == 0) {
                    g_cfg.*(f.p) = strtof(val, nullptr);
                    hit = true;
                    break;
                }
            }
        }
        if (!hit && strcmp(key, "boxColor") == 0) {
            ParseColor(val, g_cfg.boxColor);
            hit = true;
        }
        if (!hit && strcmp(key, "skelColor") == 0) {
            ParseColor(val, g_cfg.skelColor);
            hit = true;
        }
        if (!hit && strcmp(key, "textColor") == 0) {
            ParseColor(val, g_cfg.textColor);
            hit = true;
        }
        if (!hit && strcmp(key, "lineColor") == 0) {
            ParseColor(val, g_cfg.lineColor);
            hit = true;
        }
        if (!hit && strcmp(key, "weaponColor") == 0) {
            ParseColor(val, g_cfg.weaponColor);
            hit = true;
        }
        if (!hit && strcmp(key, "weaponHiColor") == 0) {
            ParseColor(val, g_cfg.weaponHiColor);
            hit = true;
        }
        if (!hit && strcmp(key, "highlightWeapon") == 0) {
            strncpy(g_cfg.highlightWeapon, val, sizeof(g_cfg.highlightWeapon) - 1);
            g_cfg.highlightWeapon[sizeof(g_cfg.highlightWeapon) - 1] = 0;
            hit = true;
        }
        if (hit) ++applied;
    }
    fclose(fp);
    LOGI("config loaded: %d keys from %s", applied, path);
}
