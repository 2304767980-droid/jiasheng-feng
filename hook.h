// hook.h
#pragma once
#include <vector>
#include "esp.h"

// 安装 eglSwapBuffers 钩子；返回是否成功接管
bool InstallEGLHook();

// 后台线程把最新一帧数据交给渲染线程
void PublishSnapshot(std::vector<PlayerInfo>&& players, const FMinimalViewInfo& cam);
