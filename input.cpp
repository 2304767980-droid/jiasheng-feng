// input.cpp —— uinput 虚拟触摸设备
//
// 为什么用 uinput 而不是 InputManager 注入：
// InputManager.injectInputEvent 需要 INJECT_EVENTS 权限（系统签名），普通进程拿不到。
// uinput 走的是内核输入子系统，产生的触摸事件和真实手指在事件层完全一致，
// 游戏侧读 /dev/input/eventX 看到的就是正常触摸流。
//
// 前提：/dev/uinput 可写（root 或已授权）。

#include "input.h"
#include "mem.h"
#include "cfg.h"

#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <linux/uinput.h>
#include <linux/input.h>
#include <sys/time.h>

#ifndef UI_DEV_SETUP
#error "需要 linux/uinput.h（NDK r21+ 自带）"
#endif

static void usleepSafe(int us) {
    if (us > 0) usleep(static_cast<useconds_t>(us));
}

bool InputInjector::Init(int screenW, int screenH) {
    if (fd_ >= 0) return true;
    if (screenW <= 0 || screenH <= 0) return false;

    w_ = screenW;
    h_ = screenH;

    fd_ = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (fd_ < 0) {
        LOGE("[input] 打不开 /dev/uinput (%s)，自动开火/自瞄功能不可用", strerror(errno));
        return false;
    }

    // 声明支持的事件类型：多点触控 B 协议
    if (ioctl(fd_, UI_SET_EVBIT, EV_KEY) < 0) goto fail;
    if (ioctl(fd_, UI_SET_KEYBIT, BTN_TOUCH) < 0) goto fail;
    if (ioctl(fd_, UI_SET_EVBIT, EV_ABS) < 0) goto fail;

    // 主指针（必须声明，否则某些设备不认）
    ioctl(fd_, UI_SET_ABSBIT, ABS_X);
    ioctl(fd_, UI_SET_ABSBIT, ABS_Y);
    ioctl(fd_, UI_SET_ABSBIT, ABS_PRESSURE);

    // 多点触控槽位
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_SLOT);
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_TRACKING_ID);
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_POSITION_X);
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_POSITION_Y);
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_PRESSURE);
    ioctl(fd_, UI_SET_ABSBIT, ABS_MT_TOUCH_MAJOR);

    {
        struct uinput_abs_setup abs{};
        auto setupAbs = [&](int code, int min, int max) {
            memset(&abs, 0, sizeof(abs));
            abs.code = static_cast<uint16_t>(code);
            abs.absinfo.minimum = min;
            abs.absinfo.maximum = max;
            ioctl(fd_, UI_ABS_SETUP, &abs);
        };
        setupAbs(ABS_X, 0, w_ - 1);
        setupAbs(ABS_Y, 0, h_ - 1);
        setupAbs(ABS_MT_POSITION_X, 0, w_ - 1);
        setupAbs(ABS_MT_POSITION_Y, 0, h_ - 1);
        setupAbs(ABS_PRESSURE, 0, 255);
        setupAbs(ABS_MT_PRESSURE, 0, 255);
        setupAbs(ABS_MT_TOUCH_MAJOR, 0, 15);
        setupAbs(ABS_MT_SLOT, 0, 9);
        setupAbs(ABS_MT_TRACKING_ID, 0, 65535);
    }

    {
        struct uinput_setup us{};
        us.id.bustype = BUS_VIRTUAL;
        us.id.vendor = 0x1234;
        us.id.product = 0x5678;
        us.id.version = 1;
        snprintf(us.name, UINPUT_MAX_NAME_SIZE, "qcom-touchscreen");
        if (ioctl(fd_, UI_DEV_SETUP, &us) < 0) goto fail;
    }
    if (ioctl(fd_, UI_DEV_CREATE) < 0) goto fail;

    usleepSafe(120000);   // 等 udev 完成设备注册
    LOGI("[input] uinput 触摸设备就绪 %dx%d", w_, h_);
    return true;

fail:
    LOGE("[input] uinput 初始化失败: %s", strerror(errno));
    close(fd_);
    fd_ = -1;
    return false;
}

void InputInjector::Shutdown() {
    if (fd_ >= 0) {
        ioctl(fd_, UI_DEV_DESTROY);
        close(fd_);
        fd_ = -1;
    }
}

void InputInjector::Emit(int type, int code, int value) {
    if (fd_ < 0) return;
    struct input_event ev{};
    gettimeofday(&ev.time, nullptr);
    ev.type = static_cast<uint16_t>(type);
    ev.code = static_cast<uint16_t>(code);
    ev.value = value;
    if (write(fd_, &ev, sizeof(ev)) < 0) { /* 忽略写失败，设备可能已消失 */ }
}

void InputInjector::Sync() { Emit(EV_SYN, SYN_REPORT, 0); }

void InputInjector::Down(int x, int y) {
    if (fd_ < 0) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= w_) x = w_ - 1;
    if (y >= h_) y = h_ - 1;

    curX_ = x;
    curY_ = y;
    down_ = true;
    static int trackingId = 1;

    Emit(EV_ABS, ABS_MT_SLOT, 0);
    Emit(EV_ABS, ABS_MT_TRACKING_ID, trackingId++);
    Emit(EV_ABS, ABS_MT_POSITION_X, x);
    Emit(EV_ABS, ABS_MT_POSITION_Y, y);
    Emit(EV_ABS, ABS_MT_PRESSURE, 120);
    Emit(EV_ABS, ABS_MT_TOUCH_MAJOR, 6);
    // 同步主指针，兼容只读 ABS_X/Y 的老式处理
    Emit(EV_ABS, ABS_X, x);
    Emit(EV_ABS, ABS_Y, y);
    Emit(EV_ABS, ABS_PRESSURE, 120);
    Emit(EV_KEY, BTN_TOUCH, 1);
    Sync();
}

void InputInjector::Move(int x, int y) {
    if (fd_ < 0 || !down_) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= w_) x = w_ - 1;
    if (y >= h_) y = h_ - 1;

    curX_ = x;
    curY_ = y;
    Emit(EV_ABS, ABS_MT_SLOT, 0);
    Emit(EV_ABS, ABS_MT_POSITION_X, x);
    Emit(EV_ABS, ABS_MT_POSITION_Y, y);
    Emit(EV_ABS, ABS_X, x);
    Emit(EV_ABS, ABS_Y, y);
    Sync();
}

void InputInjector::Up() {
    if (fd_ < 0 || !down_) return;
    down_ = false;
    Emit(EV_ABS, ABS_MT_SLOT, 0);
    Emit(EV_ABS, ABS_MT_TRACKING_ID, -1);   // -1 = 抬起
    Emit(EV_KEY, BTN_TOUCH, 0);
    Emit(EV_ABS, ABS_PRESSURE, 0);
    Sync();
}

void InputInjector::Tap(int x, int y, int holdMs) {
    Down(x, y);
    usleepSafe(holdMs * 1000);
    Up();
}

void InputInjector::Swipe(int x0, int y0, int x1, int y1, int steps, int stepDelayUs) {
    if (steps < 1) steps = 1;
    Down(x0, y0);
    for (int i = 1; i <= steps; ++i) {
        const int x = x0 + (x1 - x0) * i / steps;
        const int y = y0 + (y1 - y0) * i / steps;
        Move(x, y);
        usleepSafe(stepDelayUs);
    }
    Up();
}