// main.cpp —— 模块入口：起后台线程做引擎初始化与数据采集，主渲染走 EGL 钩子
#include <pthread.h>
#include <unistd.h>
#include <sys/system_properties.h>
#include <jni.h>
#include <atomic>
#include <chrono>
#include <cstdio>

#include "ue4.h"
#include "esp.h"
#include "hook.h"
#include "cfg.h"
#include "mem.h"
#include "stealth.h"
#include "combat.h"

static std::atomic<bool> g_started{false};
static pthread_t g_updateThread{};

// 采集节奏：默认 8ms（约 120Hz），数据足够新，又不至于把 CPU 吃满
static constexpr int kUpdateIntervalUs = 8000;

static void* UpdateLoop(void*) {
    LOGI("update thread start (tid=%d)", mem::ThreadId());

    // 等游戏把引擎拉起：libUE4.so 已映射但 GWorld 可能还没建好，反复重试
    int retry = 0;
    while (!g_ue4.Init()) {
        if (++retry % 10 == 0) LOGI("waiting for engine... (%d)", retry);
        sleep(1);
    }
    LOGI("engine linked after %d retries", retry);

    // 引擎初始化后还得等 World 真正建立
    sleep(3);

    if (g_cfg.probeOnStart) {
        LOGI("probeOnStart=1，立即执行一次偏移探测");
        g_ue4.AutoProbe(true);
    }

    uint64_t tick = 0;
    int noPlayerTicks = 0;
    bool probed = false;
    int mapRefreshTick = 0;
    while (true) {
        const auto t0 = std::chrono::steady_clock::now();

        g_ue4.Update();

        if (g_ue4.Ready()) {
            std::vector<PlayerInfo> copy = g_ue4.Players();
            PublishSnapshot(std::move(copy), g_ue4.Camera());
        }

        // 每 5 秒打一次诊断，方便看链路是否还活着
        if (++tick % 625 == 0) g_ue4.DumpState();

        // 每约 2 秒刷新一次内存映射表：游戏加载资源会新建映射，
        // 表太旧会把合法地址误判为不可读，导致透视“人突然消失”。
        if (++mapRefreshTick >= 250) {
            mapRefreshTick = 0;
            mem::BuildMapTable();
        }

        // 链路自愈：Actors 明明有一堆，却一个玩家都解不出来 —— 说明偏移过期了。
        // 持续 3 秒后自动跑一次探测，把偏移校准回来（每个进程生命周期只跑一次）。
        if (g_cfg.autoProbe && !probed && g_ue4.Ready()) {
            const bool stuck = g_ue4.Players().empty() && g_ue4.ActorCount() > 50;
            if (stuck) {
                if (++noPlayerTicks >= 375) {          // 8ms * 375 ≈ 3s
                    LOGI("链路异常：actors=%zu 但 players=0，启动 AutoProbe",
                         g_ue4.ActorCount());
                    g_ue4.AutoProbe(true);
                    probed = true;
                    noPlayerTicks = 0;
                }
            } else {
                noPlayerTicks = 0;
            }
        }

        const auto t1 = std::chrono::steady_clock::now();
        const auto costUs =
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
        const int sleepUs = kUpdateIntervalUs - static_cast<int>(costUs);
        if (sleepUs > 0) usleep(static_cast<useconds_t>(StealthSleepUs(sleepUs)));
    }
    return nullptr;
}

extern "C" jint JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)vm;
    (void)reserved;
    LOGI("JNI_OnLoad");
    return JNI_VERSION_1_6;
}

__attribute__((constructor)) static void OnLoad() {
    if (g_started.exchange(true)) return;

    LOGI("========== PvPEsp module loading (pid=%d) ==========", getpid());

    // 早读一次分辨率，作为 eglQuerySurface 之前的兜底
    char buf[PROP_VALUE_MAX]{};
    int w = 0, h = 0;
    if (__system_property_get("ro.sf.lcd_density", buf) > 0) {
        // 仅用于日志
    }
    if (__system_property_get("persist.sys.display.size", buf) > 0) {
        sscanf(buf, "%dx%d", &w, &h);
        if (w > 0 && h > 0) {
            g_cfg.screenW = w;
            g_cfg.screenH = h;
            LOGI("screen from property: %dx%d", w, h);
        }
    }

    LoadConfigFile();
    StealthInit();          // 先做反检测，再干别的
    mem::BuildMapTable();   // 建立只读段表，之后所有解引用都受它保护
    LOGI("memory map table built: %d readable ranges", mem::g_mapCount);

    CombatInit();

    if (!InstallEGLHook()) {
        LOGE("EGL hook failed — nothing will be drawn");
    }

    pthread_create(&g_updateThread, nullptr, UpdateLoop, nullptr);
    pthread_detach(g_updateThread);

    LOGI("module loaded");
}
