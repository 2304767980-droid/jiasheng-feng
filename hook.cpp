// hook.cpp —— EGL 交换钩子 + 数据/绘制线程分离
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <mutex>
#include <atomic>
#include <vector>
#include <cstring>
#include <cstdio>

#include "esp.h"
#include "render.h"
#include "ue4.h"
#include "cfg.h"
#include "mem.h"
#include "stealth.h"
#include "combat.h"

// ============================ 快照（后台线程写 / 渲染线程读） ============================

static std::mutex g_snapMutex;
static Snapshot g_snap;

void PublishSnapshot(std::vector<PlayerInfo>&& players, const FMinimalViewInfo& cam) {
    std::lock_guard<std::mutex> lk(g_snapMutex);
    g_snap.players = std::move(players);
    g_snap.camera = cam;
    g_snap.valid = true;
}

// 渲染线程用这份数据（每帧拷贝一次，避免持锁绘制）
static Snapshot g_renderSnap;

static void TakeSnapshot() {
    std::lock_guard<std::mutex> lk(g_snapMutex);
    g_renderSnap = g_snap;
}

// ============================ eglSwapBuffers 钩子 ============================

typedef EGLBoolean (*PFN_eglSwapBuffers)(EGLDisplay, EGLSurface);
typedef EGLBoolean (*PFN_eglSwapBuffersWithDamageKHR)(EGLDisplay, EGLSurface, EGLint*, EGLint);

static PFN_eglSwapBuffers g_origSwap = nullptr;
static PFN_eglSwapBuffersWithDamageKHR g_origSwapDamage = nullptr;

static std::atomic<bool> g_renderInited{false};
static std::atomic<int> g_lastW{0}, g_lastH{0};

static void RenderFrame(EGLDisplay dpy, EGLSurface surf) {
    if (!g_cfg.enable) return;

    EGLint w = g_lastW.load(std::memory_order_relaxed);
    EGLint h = g_lastH.load(std::memory_order_relaxed);
    if (w <= 0 || h <= 0) {
        EGLint qw = 0, qh = 0;
        if (eglQuerySurface(dpy, surf, EGL_WIDTH, &qw) == EGL_FALSE) return;
        if (eglQuerySurface(dpy, surf, EGL_HEIGHT, &qh) == EGL_FALSE) return;
        if (qw <= 0 || qh <= 0) return;
        w = qw;
        h = qh;
        g_lastW.store(w);
        g_lastH.store(h);
    }
    g_cfg.screenW = w;
    g_cfg.screenH = h;

    if (!g_renderInited.load(std::memory_order_acquire)) {
        // 初始化失败时限次重试，避免每帧都重建 shader
        static std::atomic<int> fails{0};
        if (fails.load() > 8) return;
        if (!g_render.Init()) {
            fails.fetch_add(1);
            return;
        }
        g_renderInited.store(true, std::memory_order_release);
        LOGI("renderer ready on thread %d, surface %dx%d", mem::ThreadId(), w, h);
    }

    TakeSnapshot();

    CombatOnFrame(g_renderSnap);   // 自动扳机 / 瞄射 / 射速（内部各自节流）

    if (!g_render.Begin(w, h)) return;
    DrawESP(g_renderSnap);
    g_render.End();

    StealthOnFrame();   // 内部节流，不会拖慢帧率
}

static EGLBoolean Hook_eglSwapBuffers(EGLDisplay dpy, EGLSurface surf) {
    if (g_origSwap) {
        RenderFrame(dpy, surf);
        return g_origSwap(dpy, surf);
    }
    return EGL_FALSE;
}

static EGLBoolean Hook_eglSwapBuffersWithDamageKHR(EGLDisplay dpy, EGLSurface surf, EGLint* rects,
                                                   EGLint n) {
    if (g_origSwapDamage) {
        RenderFrame(dpy, surf);
        return g_origSwapDamage(dpy, surf, rects, n);
    }
    return EGL_FALSE;
}

// ============================ 安装钩子 ============================

#if __has_include("dobby.h")
#include "dobby.h"
#define ESP_HAVE_DOBBY 1
#endif

bool InstallEGLHook() {
    void* egl = dlopen("libEGL.so", RTLD_NOW | RTLD_GLOBAL);
    if (!egl) {
        LOGE("dlopen libEGL.so failed");
        return false;
    }

    void* swap = dlsym(egl, "eglSwapBuffers");
    void* swapDmg = dlsym(egl, "eglSwapBuffersWithDamageKHR");
    if (!swapDmg) swapDmg = dlsym(egl, "eglSwapBuffersWithDamageEXT");

#ifdef ESP_HAVE_DOBBY
    if (swap) {
        if (DobbyHook(swap, reinterpret_cast<void*>(Hook_eglSwapBuffers),
                      reinterpret_cast<void**>(&g_origSwap)) != RS_SUCCESS) {
            LOGE("DobbyHook eglSwapBuffers failed");
            return false;
        }
        LOGI("hooked eglSwapBuffers @ %p", swap);
    }
    if (swapDmg) {
        DobbyHook(swapDmg, reinterpret_cast<void*>(Hook_eglSwapBuffersWithDamageKHR),
                  reinterpret_cast<void**>(&g_origSwapDamage));
        LOGI("hooked eglSwapBuffersWithDamageKHR @ %p", swapDmg);
    }
#else
    // 无 Dobby 时的极简 arm64 inline hook：
    //   LDR X16, #8 ; BR X16 ; <8 字节目标地址>   —— 共 16 字节
    // 仅适用于被覆盖区域不含 PC 相对指令的函数序言（eglSwapBuffers 满足）。
    auto trampoline = [&](void* target, void* hookFn) -> void* {
        size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
        void* mem = mmap(nullptr, page, PROT_READ | PROT_WRITE | PROT_EXEC,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) return nullptr;
        // 复制原始 4 条指令
        uint32_t* src = reinterpret_cast<uint32_t*>(target);
        uint32_t* dst = reinterpret_cast<uint32_t*>(mem);
        for (int i = 0; i < 4; ++i) dst[i] = src[i];
        // 跳回 target+16
        uint32_t* back = dst + 4;
        back[0] = 0x58000050;
        back[1] = 0xD61F0200;
        *reinterpret_cast<uint64_t*>(back + 2) = reinterpret_cast<uint64_t>(target) + 16;
        __builtin___clear_cache(reinterpret_cast<char*>(mem), reinterpret_cast<char*>(mem) + page);

        mprotect(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(target) & ~(page - 1)),
                 page * 2, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t patch[4] = {0x58000050, 0xD61F0200, 0, 0};
        *reinterpret_cast<uint64_t*>(&patch[2]) = reinterpret_cast<uint64_t>(hookFn);
        uint32_t* t = reinterpret_cast<uint32_t*>(target);
        for (int i = 0; i < 4; ++i) t[i] = patch[i];
        __builtin___clear_cache(reinterpret_cast<char*>(target),
                                reinterpret_cast<char*>(target) + 16);
        return mem;
    };

    if (swap) {
        g_origSwap = reinterpret_cast<PFN_eglSwapBuffers>(trampoline(swap, reinterpret_cast<void*>(Hook_eglSwapBuffers)));
        if (!g_origSwap) return false;
        LOGI("inline-hooked eglSwapBuffers @ %p", swap);
    }
#endif

    return g_origSwap != nullptr;
}
