// cfg.h —— 全部版本相关偏移集中在这里，改版本只改这个文件 / 或改 /data/local/tmp/espc.cfg
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>

struct Offsets {
    // ---------- 全局符号（相对 libUE4.so 基址，0 表示运行时自举扫描） ----------
    uintptr_t GWorld = 0;
    uintptr_t GNames = 0;
    uintptr_t GObjects = 0;

    // ---------- FNameEntry / FNamePool（自举时用于动态求值） ----------
    int nameChunkBits = 14;   // UE4.18 移动端常用 14；UE4.23+ 改 FNamePool 时另有分支
    int maxNameChunks = 8192;

    // ---------- UObject ----------
    int off_Object_Class = 0x10;   // UClass* ClassPrivate
    int off_Object_Name = 0x18;    // FName NamePrivate (8 字节)
    int off_Object_Outer = 0x20;   // UObject* OuterPrivate
    int off_Object_Flags = 0x08;   // int32 ObjectFlags

    // ---------- UWorld ----------
    int off_World_PersistentLevel = 0x30;   // ULevel*
    int off_World_GameInstance = 0x1A8;     // UGameInstance*
    int off_World_OwningGameInstance = 0x1A8;

    // ---------- ULevel ----------
    int off_Level_Actors = 0x98;    // TArray<AActor*>
    int off_Level_ActorsNum = 0xA0; // 与上面紧邻（TArray = Data/Num/Max）

    // ---------- UGameInstance ----------
    int off_GameInstance_LocalPlayers = 0x38; // TArray<ULocalPlayer*>

    // ---------- ULocalPlayer ----------
    int off_LocalPlayer_PlayerController = 0x30; // APlayerController*

    // ---------- APlayerController ----------
    int off_PC_PlayerCameraManager = 0x2B8; // APlayerCameraManager*
    int off_PC_AcknowledgedPawn = 0x2A0;    // APawn*
    int off_PC_PlayerState = 0x2A8;         // APlayerState*

    // ---------- APlayerCameraManager ----------
    int off_CamMgr_CameraCache = 0x420;  // FCameraCacheEntry 起点
    int off_CamMgr_POV = 0x10;           // CameraCache 内 FMinimalViewInfo 偏移

    // ---------- FMinimalViewInfo ----------
    int off_POV_Location = 0x00;   // FVector
    int off_POV_Rotation = 0x0C;   // FRotator
    int off_POV_FOV = 0x18;        // float
    int off_POV_OrthoWidth = 0x1C; // float

    // ---------- AActor ----------
    int off_Actor_RootComponent = 0x130;   // USceneComponent*
    int off_Actor_Mesh = 0x280;            // USkeletalMeshComponent*（角色）
    int off_Actor_bHidden = 0x58;          // bitfield，第 5 位 bHidden
    int off_Actor_Owner = 0x118;           // AActor*

    // ---------- USkeletalMeshComponent ----------
    int off_Mesh_SpaceBases = 0x5A0;        // TArray<FTransform>，直接取骨骼局部变换
    int off_Mesh_ComponentToWorld = 0x1C0;  // FTransform
    int off_Mesh_CachedBoneCount = 0x5B0;   // int32
    int off_Mesh_BoneArray = 0x6E0;         // TArray<FMatrix>（备选路径）

    // ---------- APlayerState ----------
    int off_PS_PlayerName = 0x2E0; // FString
    int off_PS_Score = 0x2A8;

    // ---------- APawn / 角色 ----------
    int off_Pawn_PlayerState = 0x3D0;
    int off_Pawn_Health = 0x9B8;       // float，若游戏改结构则失效，用血量字段扫描兜底
    int off_Pawn_TeamID = 0x34C;       // int32
    int off_Pawn_bDead = 0x5C0;        // uint8

    // ---------- UObject 数组项步长（UE4.18 为 0x18；个别魔改版为 0x10） ----------
    int objItemStride = 0x18;
    // ---------- 反查 PlayerController 时限制的扫描上限 ----------
    int objScanLimit = 400000;

    // ---------- 手持武器 / 射速 ----------
    int off_Weapon_FireInterval = 0;      // AWeapon -> FireInterval (float)，0=不启用
    int off_Pawn_CurrentWeapon = 0x940;   // APawn -> CurrentWeapon (AWeapon*)

    // ---------- 骨骼索引（和平精英人形骨骼通用编号） ----------
    // 顺序：头 / 颈 / 胸 / 盆骨 / 左右上臂 / 左右前臂 / 左右手 / 左右大腿 / 左右小腿 / 左右脚
    int boneHead = 6;
    int boneNeck = 5;
    int boneChest = 4;
    int bonePelvis = 0;
    int boneLUpperArm = 8;
    int boneRUpperArm = 9;
    int boneLForearm = 10;
    int boneRForearm = 11;
    int boneLHand = 12;
    int boneRHand = 13;
    int boneLThigh = 55;
    int boneRThigh = 56;
    int boneLCalf = 57;
    int boneRCalf = 58;
    int boneLFoot = 59;
    int boneRFoot = 60;
};

// 全局配置实例
extern Offsets g_off;
// 功能开关
struct Config {
    bool enable = true;
    bool drawBox = true;
    bool drawSkeleton = true;
    bool drawHealth = true;
    bool drawDistance = true;
    bool drawName = true;
    bool drawWeapon = true;      // 显示敌人手持武器
    bool weaponHighlightOn = true;
    bool drawLine = false;   // 顶部射线
    bool drawBonePoints = false;
    bool drawRadar = false;  // 右下角小地图雷达
    bool radarOnly = false;  // 只画雷达，不画屏幕
    bool cornerBox = false;  // 四角式方框
    bool drawTeammate = false;
    bool drawDead = false;
    float skelThickness = 1.4f;
    float textScale = 1.6f;
    // 需要高亮的武器关键字（逗号分隔，命中任意一个就用高亮色）
    char highlightWeapon[128] = "RPK,M249,MG3,DP28,PKM";
    float weaponColor[4] = {0.75f, 0.85f, 1.0f, 1.0f};
    float weaponHiColor[4] = {1.0f, 0.3f, 0.9f, 1.0f};

    float maxDistance = 40000.f;  // 厘米
    float boxColor[4] = {1.f, 0.15f, 0.15f, 1.f};
    float skelColor[4] = {0.2f, 1.f, 0.4f, 1.f};
    float textColor[4] = {1.f, 1.f, 1.f, 1.f};
    float lineColor[4] = {1.f, 1.f, 0.2f, 1.f};
    float boxThickness = 1.5f;
    // POV.FOV 的口径：true=水平视角(UE4 默认)，false=垂直视角
    bool fovIsHorizontal = true;
    // 链路不通时自动探测偏移（进入对局后才会真正命中）
    bool autoProbe = true;
    // 强制在启动时探测一次（调试用）
    bool probeOnStart = false;
    // 反检测：线程名伪装、环境变量清理、时序抖动、maps 洗白
    bool stealth = true;


    // ---------- 战斗功能（需要 /dev/uinput，一般要 root） ----------
    bool autoFire = false;          // 准星附近有人自动按住开火
    int  autoFireRadius = 60;       // 准星命中判定半径（像素）
    int  autoFireIntervalMs = 0;    // 0=持续按住；>0 为点射间隔
    int  fireButtonX = 0;           // 开火按钮坐标，0 表示用屏幕中心
    int  fireButtonY = 0;

    bool aimAssist = false;         // 快速瞄射
    float aimFov = 220.f;           // 吸附范围（像素半径）
    float aimStrength = 0.55f;      // 拉枪力度 0~1
    float aimSensitivity = 1.6f;    // 滑动量换算系数
    int  aimMaxStep = 90;           // 单次滑动最大像素，防瞬移
    int  aimTouchX = 0;             // 用于滑动的空闲触点，0=自动取右侧
    int  aimTouchY = 0;

    bool rapidFire = false;         // 射速改写（会写内存，风险高于纯透视）
    float rapidFireValue = 0.02f;   // 目标 FireInterval（秒）

    int screenW = 0, screenH = 0;
};
extern Config g_cfg;

// 从 /data/local/tmp/espc.cfg 覆盖偏移与开关（key=value，支持 # 注释）
void LoadConfigFile(const char* path = "/data/local/tmp/espc.cfg");
