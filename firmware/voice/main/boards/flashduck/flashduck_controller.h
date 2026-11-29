#pragma once

#include "config.h"

struct FlashduckGaitParams {
    int hip_offset;
    int hip_amp;
    int foot_amp;
    int phase_deg;
    int speed;
    int head_swing;
};

void InitializeFlashduckController(const HardwareConfig& hw_config);

// 局域网调参页/测试按钮使用的轻量入口。
void FlashduckStartWalk(int steps, int speed, int direction, int hip_offset, int hip_amp,
                        int foot_amp, int phase_deg, int head_swing);
void FlashduckStop();

// 网页摇杆：mode 1=连续走，2=连续转（direction: 1 前/左，-1 后/右）。
// 摇杆按下时一直走，松开时调 FlashduckStopDrive() 收住并回正。
void FlashduckSetDrive(int mode, int direction);
void FlashduckStopDrive();
bool FlashduckIsDriving();

// 网页控制台的动作按钮：按名字执行一个已知动作（walk/turn 用 NVS 保存的默认步态）。
// 返回 false 表示动作名无效，或这台机器没有对应的脖子/嘴巴舵机。
bool FlashduckRunNamedAction(const char* action, int steps, int speed, int direction, int amount);

// 叫声同步：嘴巴（style 张法）+ 脖子（mood 情绪）一起动，铺满 duration_ms。
// 低优先级：真指令入队时会提前收场；有指令在等时直接返回 false。
bool FlashduckSpeakGesture(int style, int duration_ms, int mood, uint32_t seed = 1);

// 立刻收场（被打断、或离开“说话中”状态时用）。
void FlashduckAbortSpeakGesture();
bool FlashduckIsMoving();

FlashduckGaitParams FlashduckGetGaitDefaults();
void FlashduckSaveGaitDefaults(const FlashduckGaitParams& gait);
