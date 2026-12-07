// stealth.h —— 反检测 / 防风控
#pragma once
#include <string>

// 模块加载时调用一次：清环境变量、伪装线程名、处理 TracerPid
void StealthInit();

// 每帧调用（内部节流，实际每 5 秒巡检一次）
void StealthOnFrame();

// 给采集线程用的抖动睡眠，让访问周期不呈现固定规律
int StealthSleepUs(int baseUs);

// 兜底：检查并清理 TracerPid 痕迹
void ScrubTracerPid();

// 生成一份「洗过」的 /proc/self/maps 内容（测试用，也便于接入 fopen hook）
std::string StealthMapsForTest();
