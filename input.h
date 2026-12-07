// input.h —— Android 触摸注入（uinput 虚拟设备，纯内核态触摸，游戏无法区分真手）
#pragma once
#include <cstdint>

class InputInjector {
public:
    bool Init(int screenW, int screenH);
    void Shutdown();
    bool Ready() const { return fd_ >= 0; }

    // 单指按下 / 移动 / 抬起（坐标是屏幕像素）
    void Down(int x, int y);
    void Move(int x, int y);
    void Up();

    // 一次完整点击：按下 -> 保持 holdMs -> 抬起
    void Tap(int x, int y, int holdMs = 40);

    // 拖拽：从 (x0,y0) 平滑移到 (x1,y1)，分 steps 步完成
    void Swipe(int x0, int y0, int x1, int y1, int steps = 8, int stepDelayUs = 2500);

    // 当前手指位置
    int CurX() const { return curX_; }
    int CurY() const { return curY_; }
    bool IsDown() const { return down_; }

private:
    void Emit(int type, int code, int value);
    void Sync();

    int fd_ = -1;
    int w_ = 0, h_ = 0;
    int curX_ = 0, curY_ = 0;
    bool down_ = false;
};