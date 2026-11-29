#include "flashduck_controller.h"

#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "application.h"
#include "board.h"
#include "flashduck_movements.h"
#include "mcp_server.h"
#include "power_manager.h"
#include "settings.h"
#include "wifi_manager.h"

#define TAG "FlashduckController"

class FlashduckController {
private:
    Flashduck duck_;
    TaskHandle_t action_task_handle_ = nullptr;
    QueueHandle_t action_queue_ = nullptr;
    bool has_head_ = false;
    bool is_action_in_progress_ = false;
    // 网页摇杆连续行走：0=停，1=连续走，2=连续转。ActionTask 在动作队列空闲时
    // 每次执行一步，直到被停止或被语音/网页指令打断。
    volatile int drive_mode_ = 0;
    volatile int drive_direction_ = 1;
    uint32_t next_idle_ms_ = 0;
    FlashduckGaitParams gait_defaults_{FLASHDUCK_WALK_HIP_OFFSET, FLASHDUCK_WALK_HIP_AMP,
                                       FLASHDUCK_WALK_FOOT_AMP, FLASHDUCK_WALK_PHASE_DEG,
                                       FLASHDUCK_WALK_SPEED, FLASHDUCK_WALK_HEAD_SWING};

    struct ActionParams {
        int action_type;
        int steps;
        int speed;
        int direction;
        int amount;
        int head_swing;
        int hip_offset;
        int hip_amp;
        int foot_amp;
        int phase_deg;
        uint32_t seed;
        int mood;
    };

    enum ActionType {
        ACTION_WALK = 1,
        ACTION_TURN = 2,
        ACTION_JUMP = 3,
        ACTION_SWING = 4,
        ACTION_MOONWALK = 5,
        ACTION_BEND = 6,
        ACTION_SHAKE_LEG = 7,
        ACTION_UPDOWN = 8,
        ACTION_WHIRLWIND_LEG = 9,
        ACTION_SIT = 10,
        ACTION_SHOWCASE = 11,
        ACTION_HOME = 12,
        ACTION_HEAD_TURN = 20,
        ACTION_HEAD_SHAKE = 21,
        ACTION_LOOK_AROUND = 22,
        ACTION_MOUTH_OPEN = 23,
        ACTION_MOUTH_CLOSE = 24,
        ACTION_MOUTH_MOVE = 25,
        ACTION_TALK = 26,
        ACTION_LAUGH = 27,
        ACTION_SING = 28,
        ACTION_YAWN = 29,
        ACTION_THINK = 30,
        ACTION_HAPPY = 31,
        ACTION_SLEEPY = 32,
        // 鸭子专属动作
        ACTION_QUACK = 40,
        ACTION_CHATTER = 41,
        ACTION_CURIOUS = 42,
        ACTION_PREEN = 43,
        ACTION_HAPPY_WADDLE = 44,
        ACTION_STRETCH = 45,
        ACTION_DANCE = 46,
        ACTION_PECK = 47,
        ACTION_SPEAK_GESTURE = 48,
        ACTION_STOP = 99,
    };

    static void ActionTask(void* arg) {
        auto* self = static_cast<FlashduckController*>(arg);
        ActionParams params;
        self->duck_.AttachServos();

        while (true) {
            if (xQueueReceive(self->action_queue_, &params, pdMS_TO_TICKS(200)) != pdTRUE) {
                if (self->drive_mode_ != 0) {
                    self->RunDriveStep();
                    continue;
                }
                self->MaybeIdleGesture();
                continue;
            }

            ESP_LOGI(TAG, "执行动作: %d", params.action_type);
            PowerManager::PauseBatteryUpdate();
            self->is_action_in_progress_ = true;
            self->duck_.ClearStopRequest();

            switch (params.action_type) {
                case ACTION_WALK:
                    self->duck_.Walk(params.steps, params.speed, params.direction, params.head_swing,
                                     params.hip_offset, params.hip_amp, params.foot_amp,
                                     params.phase_deg);
                    break;
                case ACTION_TURN:
                    self->duck_.Turn(params.steps, params.speed, params.direction, params.head_swing,
                                     params.hip_offset, params.hip_amp, params.foot_amp,
                                     params.phase_deg);
                    break;
                case ACTION_JUMP:
                    self->duck_.Jump(params.steps, params.speed);
                    break;
                case ACTION_SWING:
                    self->duck_.Swing(params.steps, params.speed, params.amount);
                    break;
                case ACTION_MOONWALK:
                    self->duck_.Moonwalker(params.steps, params.speed, params.amount,
                                           params.direction);
                    break;
                case ACTION_BEND:
                    self->duck_.Bend(params.steps, params.speed, params.direction);
                    break;
                case ACTION_SHAKE_LEG:
                    self->duck_.ShakeLeg(params.steps, params.speed, params.direction);
                    break;
                case ACTION_UPDOWN:
                    self->duck_.UpDown(params.steps, params.speed, params.amount);
                    break;
                case ACTION_WHIRLWIND_LEG:
                    self->duck_.WhirlwindLeg(params.steps, params.speed, params.amount);
                    break;
                case ACTION_SIT:
                    self->duck_.Sit();
                    break;
                case ACTION_SHOWCASE:
                    self->duck_.Showcase();
                    break;
                case ACTION_HOME:
                    self->duck_.Home(true);
                    break;
                case ACTION_HEAD_TURN:
                    if (self->has_head_) {
                        self->duck_.HeadTurn(params.direction, params.speed);
                    }
                    break;
                case ACTION_HEAD_SHAKE:
                    if (self->has_head_) {
                        self->duck_.HeadShake(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_LOOK_AROUND:
                    if (self->has_head_) {
                        self->duck_.HeadLookAround(params.speed);
                    }
                    break;
                case ACTION_MOUTH_OPEN:
                    if (self->has_head_) {
                        self->duck_.MouthOpen(params.speed);
                    }
                    break;
                case ACTION_MOUTH_CLOSE:
                    if (self->has_head_) {
                        self->duck_.MouthClose(params.speed);
                    }
                    break;
                case ACTION_MOUTH_MOVE:
                    if (self->has_head_) {
                        self->duck_.MouthMove(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_TALK:
                    if (self->has_head_) {
                        self->duck_.Talk(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_LAUGH:
                    if (self->has_head_) {
                        self->duck_.Laugh(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_SING:
                    if (self->has_head_) {
                        self->duck_.Sing(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_YAWN:
                    if (self->has_head_) {
                        self->duck_.Yawn(params.speed);
                    }
                    break;
                case ACTION_THINK:
                    if (self->has_head_) {
                        self->duck_.Think(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_HAPPY:
                    if (self->has_head_) {
                        self->duck_.Happy(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_SLEEPY:
                    if (self->has_head_) {
                        self->duck_.Sleepy(params.steps, params.speed, params.amount);
                    }
                    break;
                case ACTION_QUACK: {
                    if (!self->has_head_) break;
                    const int cycles = std::clamp(params.steps, 1, 3);
                    const int amplitude = std::clamp(params.amount, 5, 12);
                    const int period = std::clamp(params.speed, 250, 600);
                    self->duck_.IdleLook(0, cycles, amplitude, 300, period, period);
                    break;
                }
                case ACTION_CHATTER: {
                    if (!self->has_head_) break;
                    const int cycles = std::clamp(params.steps + 2, 3, 7);
                    const int amplitude = std::clamp(params.amount, 3, 6);
                    const int period = std::clamp(params.speed, 160, 320);
                    self->duck_.IdleLook(0, cycles, amplitude, 200, period, period);
                    break;
                }
                case ACTION_CURIOUS: {
                    if (!self->has_head_) break;
                    const int delta = params.direction >= 0 ? -12 : 12;
                    const int period = std::clamp(params.speed, 350, 900);
                    self->duck_.IdleLook(delta, 2, 8, period, period / 2, period / 2);
                    break;
                }
                case ACTION_PREEN: {
                    if (!self->has_head_) break;
                    const int delta = params.direction >= 0 ? -15 : 15;
                    const int period = std::clamp(params.speed, 450, 1000);
                    self->duck_.IdleLook(delta, 3, 5, period, period / 2, period / 2);
                    break;
                }
                case ACTION_HAPPY_WADDLE: {
                    const auto& g = self->gait_defaults_;
                    self->duck_.Walk(2, g.speed, params.direction, g.head_swing, g.hip_offset,
                                     g.hip_amp, g.foot_amp, g.phase_deg);
                    if (self->has_head_) {
                        self->duck_.IdleLook(0, 2, 9, 300, 240, 240);
                    }
                    break;
                }
                case ACTION_STRETCH: {
                    const int period = std::clamp(params.speed, 650, 1200);
                    self->duck_.UpDown(1, period, 15);
                    if (self->has_head_) {
                        self->duck_.Yawn(period);
                    }
                    break;
                }
                case ACTION_DANCE: {
                    const auto& g = self->gait_defaults_;
                    const int period = std::clamp(params.speed, 500, 1000);
                    self->duck_.Walk(2, period, FORWARD, 25, g.hip_offset, g.hip_amp, g.foot_amp,
                                     g.phase_deg);
                    if (self->has_head_) {
                        self->duck_.IdleLook(-14, 2, 8, period / 2, period / 3, period / 3);
                    }
                    self->duck_.Walk(2, period, BACKWARD, 25, g.hip_offset, g.hip_amp, g.foot_amp,
                                     g.phase_deg);
                    if (self->has_head_) {
                        self->duck_.IdleLook(14, 2, 8, period / 2, period / 3, period / 3);
                        self->duck_.IdleLook(0, 3, 10, period / 2, period / 3, period / 3);
                    }
                    break;
                }
                case ACTION_PECK: {
                    const int period = std::clamp(params.speed, 450, 900);
                    self->duck_.UpDown(1, period, 18);
                    if (self->has_head_) {
                        self->duck_.IdleLook(0, 1, 12, 250, 200, 200);
                    }
                    break;
                }
                case ACTION_SPEAK_GESTURE: {
                    if (!self->has_head_) break;
                    // 有真正的指令在排队时，这段“说话动画”直接让位。
                    if (uxQueueMessagesWaiting(self->action_queue_) > 0) {
                        ESP_LOGI(TAG, "有指令排队，跳过说话动画");
                        break;
                    }
                    self->duck_.ClearGestureAbort();
                    self->duck_.SpeakGesture(params.steps, params.speed, params.mood, params.seed);
                    break;
                }
                case ACTION_STOP:
                    self->duck_.RequestStop();
                    self->duck_.Home(true);
                    break;
                default:
                    break;
            }

            // 说话手势自己会收场，不需要走整机 Home（那会把腿脚也拖 1.2 秒）
            if (params.action_type != ACTION_SPEAK_GESTURE && params.action_type != ACTION_SIT &&
                params.action_type != ACTION_HOME && params.action_type != ACTION_STOP) {
                // 转头/张嘴/闭嘴是“保持姿态”的动作，只复位腿脚；
                // 其余动作结束后完整回到中立姿态。
                const bool head_reset = !(params.action_type == ACTION_HEAD_TURN ||
                                          params.action_type == ACTION_MOUTH_OPEN ||
                                          params.action_type == ACTION_MOUTH_CLOSE);
                self->duck_.Home(head_reset);
            }

            self->is_action_in_progress_ = false;
            PowerManager::ResumeBatteryUpdate();
            self->next_idle_ms_ = NowMs() + 8000 + (esp_random() % 8000);
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }

    static uint32_t NowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

    void RunDriveStep() {
        const int mode = drive_mode_;
        if (mode == 0) {
            return;
        }
        const auto& g = gait_defaults_;
        const int dir = drive_direction_ >= 0 ? 1 : -1;
        PowerManager::PauseBatteryUpdate();
        duck_.ClearStopRequest();
        if (mode == 1) {
            duck_.Walk(1, g.speed, dir, g.head_swing, g.hip_offset, g.hip_amp, g.foot_amp,
                       g.phase_deg);
        } else {
            duck_.Turn(1, g.speed, dir, g.head_swing, g.hip_offset, g.hip_amp, g.foot_amp,
                       g.phase_deg);
        }
        PowerManager::ResumeBatteryUpdate();
    }

    void MaybeIdleGesture() {
        if (!has_head_ || is_action_in_progress_) {
            return;
        }

        const uint32_t now = NowMs();
        if (next_idle_ms_ == 0) {
            next_idle_ms_ = now + 8000 + (esp_random() % 8000);
            return;
        }
        if (static_cast<int32_t>(now - next_idle_ms_) < 0) {
            return;
        }

        // 只在本体完全空闲/待机时做；正在听、说、连网时都不插动作。
        if (Application::GetInstance().GetDeviceState() != kDeviceStateIdle) {
            next_idle_ms_ = now + 5000;
            return;
        }

        const int dir = (esp_random() % 2) == 0 ? -1 : 1;
        const int neck_delta = (8 + (esp_random() % 11)) * dir;  // 轻微 ±8~18°
        const int mouth_cycles = 2 + (esp_random() % 3);          // 张合 2~4 次
        const int mouth_amplitude = 5 + (esp_random() % 8);       // 每次只开 5~12°
        const int move_ms = 350 + (esp_random() % 350);
        const int open_ms = 180 + (esp_random() % 220);
        const int close_ms = 180 + (esp_random() % 220);

        ESP_LOGI(TAG, "空闲小动作: neck=%+d° mouth=%d×%d° move=%d open=%d close=%d",
                 neck_delta, mouth_cycles, mouth_amplitude, move_ms, open_ms, close_ms);
        duck_.IdleLook(neck_delta, mouth_cycles, mouth_amplitude, move_ms, open_ms, close_ms);

        next_idle_ms_ = NowMs() + 10000 + (esp_random() % 12000);
    }

    void StartActionTaskIfNeeded() {
        if (action_task_handle_ == nullptr) {
            xTaskCreate(ActionTask, "flashduck_action", 4096, this, 5, &action_task_handle_);
        }
    }

    // wait: 入队的最长等待。默认无限等待（手动动作、网页按钮）；
    // 由回调/事件触发的动作必须传 0，否则会把主事件循环卡住。
    bool QueueAction(int action_type, int steps, int speed, int direction, int amount,
                     int head_swing = 0,
                     int hip_offset = FLASHDUCK_WALK_HIP_OFFSET,
                     int hip_amp = FLASHDUCK_WALK_HIP_AMP,
                     int foot_amp = FLASHDUCK_WALK_FOOT_AMP,
                     int phase_deg = FLASHDUCK_WALK_PHASE_DEG,
                     uint32_t seed = 0, TickType_t wait = portMAX_DELAY,
                     bool is_command = true) {
        if (is_command) {
            // 指令优先：正在做的说话动画在这一帧之后收场，不等它演完。
            // 同时停掉网页摇杆的连续行走，交给这条指令。
            drive_mode_ = 0;
            duck_.RequestGestureAbort();
        }
        ActionParams params = {action_type, steps, speed, direction, amount, head_swing,
                               hip_offset, hip_amp, foot_amp, phase_deg, seed, 0};
        if (xQueueSend(action_queue_, &params, wait) != pdTRUE) {
            return false;
        }
        StartActionTaskIfNeeded();
        return true;
    }

    FlashduckGaitParams ClampGait(FlashduckGaitParams gait) const {
        gait.hip_offset = std::clamp(gait.hip_offset, 0, 25);
        gait.hip_amp = std::clamp(gait.hip_amp, 15, 50);
        gait.foot_amp = std::clamp(gait.foot_amp, 15, 50);
        gait.phase_deg = std::clamp(gait.phase_deg, 60, 120);
        gait.speed = std::clamp(gait.speed, 400, 2000);
        gait.head_swing = std::clamp(gait.head_swing, 0, 90);
        return gait;
    }

    void LoadGaitDefaults() {
        bool missing = true;
        {
            Settings settings("flashduck_gait", false);
            int speed = settings.GetInt("speed", -1);
            if (speed >= 0) {
                missing = false;
                gait_defaults_.hip_offset =
                    settings.GetInt("hip_offset", gait_defaults_.hip_offset);
                gait_defaults_.hip_amp = settings.GetInt("hip_amp", gait_defaults_.hip_amp);
                gait_defaults_.foot_amp =
                    settings.GetInt("foot_amp", gait_defaults_.foot_amp);
                gait_defaults_.phase_deg =
                    settings.GetInt("phase_deg", gait_defaults_.phase_deg);
                gait_defaults_.speed = speed;
                gait_defaults_.head_swing =
                    settings.GetInt("head_swing", gait_defaults_.head_swing);
            }
        }
        gait_defaults_ = ClampGait(gait_defaults_);
        if (missing) {
            // 第一次启动：把编译期推荐值写进 NVS，保证语音和网页默认一致。
            SaveGaitDefaults(gait_defaults_);
            ESP_LOGI(TAG, "首次写入默认步态到 NVS");
        }
        ESP_LOGI(TAG, "步态默认值: offset=%d amp=%d foot=%d phase=%d speed=%d head=%d",
                 gait_defaults_.hip_offset, gait_defaults_.hip_amp, gait_defaults_.foot_amp,
                 gait_defaults_.phase_deg, gait_defaults_.speed, gait_defaults_.head_swing);
    }

    void LoadTrimsFromNVS() {
        Settings settings("flashduck_trims", false);
        int left_leg = settings.GetInt("left_leg", 0);
        int right_leg = settings.GetInt("right_leg", 0);
        int left_foot = settings.GetInt("left_foot", 0);
        int right_foot = settings.GetInt("right_foot", 0);
        int neck = settings.GetInt("neck", 0);
        int mouth = settings.GetInt("mouth", 0);

        ESP_LOGI(TAG, "从NVS加载微调: LL=%d RL=%d LF=%d RF=%d NK=%d MW=%d", left_leg, right_leg,
                 left_foot, right_foot, neck, mouth);
        duck_.SetTrims(left_leg, right_leg, left_foot, right_foot, neck, mouth);
    }

public:
    void SetDrive(int mode, int direction) {
        if (mode != 1 && mode != 2) {
            drive_mode_ = 0;
            return;
        }
        drive_mode_ = mode;
        drive_direction_ = direction >= 0 ? 1 : -1;
        StartActionTaskIfNeeded();
    }

    void StopDrive() {
        drive_mode_ = 0;
        Stop();
    }

    bool IsDriving() const { return drive_mode_ != 0; }

    explicit FlashduckController(const HardwareConfig& hw_config) {
        // 摄像头版的 left_hand_pin/right_hand_pin 实际接嘴巴/脖子：
        // 嘴巴 = 原左手位 GPIO4，脖子 = 原右手位 GPIO7。
        duck_.Init(hw_config.left_leg_pin, hw_config.right_leg_pin, hw_config.left_foot_pin,
                   hw_config.right_foot_pin, hw_config.right_hand_pin, hw_config.left_hand_pin);

        has_head_ = (hw_config.left_hand_pin != GPIO_NUM_NC &&
                     hw_config.right_hand_pin != GPIO_NUM_NC);
        ESP_LOGI(TAG, "Flashduck 初始化%s头部舵机（脖子/嘴巴）", has_head_ ? "带" : "不带");
        ESP_LOGI(TAG, "舵机引脚: LL=%d RL=%d LF=%d RF=%d NK=%d MW=%d", hw_config.left_leg_pin,
                 hw_config.right_leg_pin, hw_config.left_foot_pin, hw_config.right_foot_pin,
                 hw_config.right_hand_pin, hw_config.left_hand_pin);

        LoadGaitDefaults();
        LoadTrimsFromNVS();
        action_queue_ = xQueueCreate(10, sizeof(ActionParams));
        QueueAction(ACTION_HOME, 1, 1000, 0, 0);
        RegisterMcpTools();
    }

    ~FlashduckController() {
        if (action_task_handle_ != nullptr) {
            vTaskDelete(action_task_handle_);
            action_task_handle_ = nullptr;
        }
        if (action_queue_ != nullptr) {
            vQueueDelete(action_queue_);
            action_queue_ = nullptr;
        }
    }

    void StartWalk(int steps, int speed, int direction, int hip_offset, int hip_amp,
                   int foot_amp, int phase_deg, int head_swing) {
        steps = std::clamp(steps, 1, 10);
        speed = std::clamp(speed, 400, 2000);
        direction = direction >= 0 ? 1 : -1;
        hip_offset = std::clamp(hip_offset, 0, 25);
        hip_amp = std::clamp(hip_amp, 15, 50);
        foot_amp = std::clamp(foot_amp, 15, 50);
        phase_deg = std::clamp(phase_deg, 60, 120);
        head_swing = std::clamp(head_swing, 0, 90);
        QueueAction(ACTION_WALK, steps, speed, direction, 0, head_swing, hip_offset, hip_amp,
                    foot_amp, phase_deg);
    }

    // 网页控制台/遥控按钮用：按名字执行已知动作。walk/turn 使用 NVS 默认步态，
    // 与语音指令走同一套参数，保证"网页走"和"说话走"一致。
    bool RunNamedAction(const std::string& action, int steps, int speed, int direction,
                        int amount) {
        const auto& g = gait_defaults_;
        if (action == "walk") {
            QueueAction(ACTION_WALK, std::clamp(steps, 1, 10), g.speed, direction >= 0 ? 1 : -1,
                        0, g.head_swing, g.hip_offset, g.hip_amp, g.foot_amp, g.phase_deg);
        } else if (action == "turn") {
            QueueAction(ACTION_TURN, std::clamp(steps, 1, 5), g.speed, direction >= 0 ? 1 : -1,
                        0, g.head_swing, g.hip_offset, g.hip_amp, g.foot_amp, g.phase_deg);
        } else if (action == "jump") {
            QueueAction(ACTION_JUMP, std::clamp(steps, 1, 3), speed, 0, 0);
        } else if (action == "swing") {
            QueueAction(ACTION_SWING, std::clamp(steps, 1, 5), speed, 0, amount);
        } else if (action == "updown") {
            QueueAction(ACTION_UPDOWN, std::clamp(steps, 1, 5), speed, 0, amount);
        } else if (action == "sit") {
            QueueAction(ACTION_SIT, 1, 0, 0, 0);
        } else if (action == "home") {
            QueueAction(ACTION_HOME, 1, speed, 0, 0);
        } else if (action == "head_turn") {
            if (!has_head_) return false;
            QueueAction(ACTION_HEAD_TURN, 1, speed, direction, 0);
        } else if (action == "head_shake") {
            if (!has_head_) return false;
            QueueAction(ACTION_HEAD_SHAKE, std::clamp(steps, 1, 5), speed, 0, amount);
        } else if (action == "look_around") {
            if (!has_head_) return false;
            QueueAction(ACTION_LOOK_AROUND, 1, speed, 0, 0);
        } else if (action == "quack") {
            if (!has_head_) return false;
            QueueAction(ACTION_QUACK, std::clamp(steps, 1, 3), speed, 0, amount);
        } else if (action == "chatter") {
            if (!has_head_) return false;
            QueueAction(ACTION_CHATTER, std::clamp(steps, 1, 5), speed, 0, amount);
        } else if (action == "curious") {
            if (!has_head_) return false;
            QueueAction(ACTION_CURIOUS, 1, speed, direction, amount);
        } else if (action == "preen") {
            if (!has_head_) return false;
            QueueAction(ACTION_PREEN, 1, speed, direction, amount);
        } else if (action == "happy_waddle") {
            QueueAction(ACTION_HAPPY_WADDLE, 2, speed, direction, 0);
        } else if (action == "stretch") {
            QueueAction(ACTION_STRETCH, 1, speed, 0, 0);
        } else if (action == "dance") {
            QueueAction(ACTION_DANCE, 1, speed, direction, amount);
        } else if (action == "peck") {
            QueueAction(ACTION_PECK, 1, speed, direction, amount);
        } else if (action == "yawn") {
            if (!has_head_) return false;
            QueueAction(ACTION_YAWN, 1, speed, 0, 0);
        } else if (action == "sleepy") {
            if (!has_head_) return false;
            QueueAction(ACTION_SLEEPY, std::clamp(steps, 1, 3), speed, 0, amount);
        } else if (action == "stop") {
            Stop();
        } else {
            return false;
        }
        return true;
    }

    void Stop() {
        duck_.RequestStop();
        QueueAction(ACTION_STOP, 1, 1000, 0, 0);
    }

    // 离开“说话中”时（被打断/说完）立刻收场，别让嘴和脖子自己演下去。
    void AbortSpeakGesture() { duck_.RequestGestureAbort(); }

    // 叫声同步的说话手势（嘴 + 脖子）：低优先级，不排队等待，有指令就让位。
    bool SpeakGesture(int style, int duration_ms, int mood, uint32_t seed) {
        // 正在走路/做动作，或已有指令在排队：这次不表演，免得声音和嘴对不上。
        if (is_action_in_progress_ || uxQueueMessagesWaiting(action_queue_) > 0) {
            return false;
        }
        ActionParams params = {ACTION_SPEAK_GESTURE, style, duration_ms, 0, 0, 0,
                               FLASHDUCK_WALK_HIP_OFFSET, FLASHDUCK_WALK_HIP_AMP,
                               FLASHDUCK_WALK_FOOT_AMP, FLASHDUCK_WALK_PHASE_DEG, seed, mood};
        if (xQueueSend(action_queue_, &params, 0) != pdTRUE) {
            return false;
        }
        StartActionTaskIfNeeded();
        return true;
    }

    FlashduckGaitParams GetGaitDefaults() const { return gait_defaults_; }

    void SaveGaitDefaults(const FlashduckGaitParams& gait) {
        gait_defaults_ = ClampGait(gait);
        Settings settings("flashduck_gait", true);
        settings.SetInt("hip_offset", gait_defaults_.hip_offset);
        settings.SetInt("hip_amp", gait_defaults_.hip_amp);
        settings.SetInt("foot_amp", gait_defaults_.foot_amp);
        settings.SetInt("phase_deg", gait_defaults_.phase_deg);
        settings.SetInt("speed", gait_defaults_.speed);
        settings.SetInt("head_swing", gait_defaults_.head_swing);
        ESP_LOGI(TAG, "步态默认值已保存: offset=%d amp=%d foot=%d phase=%d speed=%d head=%d",
                 gait_defaults_.hip_offset, gait_defaults_.hip_amp, gait_defaults_.foot_amp,
                 gait_defaults_.phase_deg, gait_defaults_.speed, gait_defaults_.head_swing);
    }

    bool IsMoving() const { return is_action_in_progress_; }

    void RegisterMcpTools() {
        auto& mcp_server = McpServer::GetInstance();

        mcp_server.AddTool(
            "self.flashduck.action",
            "执行 Flashduck 机器鸭动作。walk/turn 使用机器人 NVS 保存的默认步态。"
            "基础：walk(行走)、turn(转身)、jump(跳一下)、swing(左右摇摆)、updown(上下蹲起)、"
            "sit(坐下)、home(复位)；"
            "脖子：head_turn(转头，direction=1左/-1右/0回正)、head_shake(摇头)、look_around(环顾)；"
            "嘴巴和趣味动作：quack(张嘴合嘴1~3次，steps=次数，amount=开口5~12)、"
            "chatter(快速小声咂嘴)、curious(侧头好奇+轻叫)、preen(侧头理羽+咂嘴)、"
            "happy_waddle(开心走两步+轻叫)、stretch(伸懒腰)、dance(小段鸭舞)、"
            "peck(低头啄食+张嘴)、yawn(打哈欠)、sleepy(困倦)。"
            "direction=1 表示前进/左转/左看，-1 表示后退/右转/右看，0 表示回正。",
            PropertyList({
                Property("action", kPropertyTypeString, "home"),
                Property("steps", kPropertyTypeInteger, 3, 1, 100),
                Property("speed", kPropertyTypeInteger, 700, 100, 3000),
                Property("direction", kPropertyTypeInteger, 1, -1, 1),
                Property("amount", kPropertyTypeInteger, 30, 0, 170),
            }),
            [this](const PropertyList& properties) -> ReturnValue {
                std::string action = properties["action"].value<std::string>();
                int steps = properties["steps"].value<int>();
                int speed = properties["speed"].value<int>();
                int direction = properties["direction"].value<int>();
                int amount = properties["amount"].value<int>();

                if (!RunNamedAction(action, steps, speed, direction, amount)) {
                    return "错误：无效动作。可用动作：walk, turn, jump, swing, updown, sit, home, "
                           "head_turn, head_shake, look_around, quack, chatter, curious, preen, "
                           "happy_waddle, stretch, dance, peck, yawn, sleepy";
                }
                return true;
            });

        mcp_server.AddTool("self.flashduck.stop", "立即停止当前动作并复位", PropertyList(),
                           [this](const PropertyList&) -> ReturnValue {
                               Stop();
                               return true;
                           });

        mcp_server.AddTool("self.flashduck.get_status", "获取 Flashduck 当前状态", PropertyList(),
                           [this](const PropertyList&) -> ReturnValue {
                               return is_action_in_progress_ ? "moving" : "idle";
                           });

        mcp_server.AddTool(
            "self.flashduck.set_trim",
            "设置单个舵机的微调值。servo_type: left_leg/right_leg/left_foot/right_foot/neck/mouth；"
            "trim_value: -50~50 度。",
            PropertyList({Property("servo_type", kPropertyTypeString, "left_leg"),
                          Property("trim_value", kPropertyTypeInteger, 0, -50, 50)}),
            [this](const PropertyList& properties) -> ReturnValue {
                std::string servo_type = properties["servo_type"].value<std::string>();
                int trim_value = properties["trim_value"].value<int>();
                Settings settings("flashduck_trims", true);

                int left_leg = settings.GetInt("left_leg", 0);
                int right_leg = settings.GetInt("right_leg", 0);
                int left_foot = settings.GetInt("left_foot", 0);
                int right_foot = settings.GetInt("right_foot", 0);
                int neck = settings.GetInt("neck", 0);
                int mouth = settings.GetInt("mouth", 0);

                if (servo_type == "left_leg") {
                    left_leg = trim_value;
                } else if (servo_type == "right_leg") {
                    right_leg = trim_value;
                } else if (servo_type == "left_foot") {
                    left_foot = trim_value;
                } else if (servo_type == "right_foot") {
                    right_foot = trim_value;
                } else if (servo_type == "neck") {
                    neck = trim_value;
                } else if (servo_type == "mouth") {
                    mouth = trim_value;
                } else {
                    return "错误：servo_type 必须是 left_leg/right_leg/left_foot/right_foot/neck/mouth";
                }

                settings.SetInt("left_leg", left_leg);
                settings.SetInt("right_leg", right_leg);
                settings.SetInt("left_foot", left_foot);
                settings.SetInt("right_foot", right_foot);
                settings.SetInt("neck", neck);
                settings.SetInt("mouth", mouth);
                duck_.SetTrims(left_leg, right_leg, left_foot, right_foot, neck, mouth);
                return "已设置 " + servo_type + " 微调为 " + std::to_string(trim_value) + " 度";
            });

        mcp_server.AddTool("self.flashduck.get_trims", "获取所有舵机微调值", PropertyList(),
                           [](const PropertyList&) -> ReturnValue {
                               Settings settings("flashduck_trims", false);
                               std::string result =
                                   "{\"left_leg\":" + std::to_string(settings.GetInt("left_leg", 0)) +
                                   ",\"right_leg\":" +
                                   std::to_string(settings.GetInt("right_leg", 0)) +
                                   ",\"left_foot\":" +
                                   std::to_string(settings.GetInt("left_foot", 0)) +
                                   ",\"right_foot\":" +
                                   std::to_string(settings.GetInt("right_foot", 0)) +
                                   ",\"neck\":" + std::to_string(settings.GetInt("neck", 0)) +
                                   ",\"mouth\":" + std::to_string(settings.GetInt("mouth", 0)) +
                                   "}";
                               return result;
                           });

        mcp_server.AddTool("self.flashduck.get_ip", "获取 Flashduck 的 WiFi IP", PropertyList(),
                           [](const PropertyList&) -> ReturnValue {
                               auto& wifi = WifiManager::GetInstance();
                               std::string ip = wifi.GetIpAddress();
                               if (ip.empty()) {
                                   return "{\"ip\":\"\",\"connected\":false}";
                               }
                               return "{\"ip\":\"" + ip + "\",\"connected\":true}";
                           });

        mcp_server.AddTool("self.battery.get_level", "获取电池电量和充电状态", PropertyList(),
                           [](const PropertyList&) -> ReturnValue {
                               auto& board = Board::GetInstance();
                               int level = 0;
                               bool charging = false;
                               bool discharging = false;
                               board.GetBatteryLevel(level, charging, discharging);
                               return "{\"level\":" + std::to_string(level) +
                                      ",\"charging\":" + (charging ? "true" : "false") + "}";
                           });

        ESP_LOGI(TAG, "self.flashduck MCP 工具注册完成");
    }
};

static FlashduckController* g_flashduck_controller = nullptr;

void InitializeFlashduckController(const HardwareConfig& hw_config) {
    if (g_flashduck_controller == nullptr) {
        g_flashduck_controller = new FlashduckController(hw_config);
        ESP_LOGI(TAG, "Flashduck 控制器已初始化");
    }
}

void FlashduckStartWalk(int steps, int speed, int direction, int hip_offset, int hip_amp,
                        int foot_amp, int phase_deg, int head_swing) {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->StartWalk(steps, speed, direction, hip_offset, hip_amp, foot_amp,
                                          phase_deg, head_swing);
    }
}

void FlashduckAbortSpeakGesture() {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->AbortSpeakGesture();
    }
}

bool FlashduckSpeakGesture(int style, int duration_ms, int mood, uint32_t seed) {
    if (g_flashduck_controller == nullptr) {
        return false;
    }
    return g_flashduck_controller->SpeakGesture(style, duration_ms, mood, seed);
}

void FlashduckStop() {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->Stop();
    }
}

void FlashduckSetDrive(int mode, int direction) {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->SetDrive(mode, direction);
    }
}

void FlashduckStopDrive() {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->StopDrive();
    }
}

bool FlashduckIsDriving() {
    return g_flashduck_controller != nullptr && g_flashduck_controller->IsDriving();
}

bool FlashduckRunNamedAction(const char* action, int steps, int speed, int direction,
                             int amount) {
    if (g_flashduck_controller == nullptr || action == nullptr) {
        return false;
    }
    return g_flashduck_controller->RunNamedAction(action, steps, speed, direction, amount);
}

bool FlashduckIsMoving() {
    return g_flashduck_controller != nullptr && g_flashduck_controller->IsMoving();
}

FlashduckGaitParams FlashduckGetGaitDefaults() {
    if (g_flashduck_controller != nullptr) {
        return g_flashduck_controller->GetGaitDefaults();
    }
    return {FLASHDUCK_WALK_HIP_OFFSET, FLASHDUCK_WALK_HIP_AMP, FLASHDUCK_WALK_FOOT_AMP,
            FLASHDUCK_WALK_PHASE_DEG, FLASHDUCK_WALK_SPEED, FLASHDUCK_WALK_HEAD_SWING};
}

void FlashduckSaveGaitDefaults(const FlashduckGaitParams& gait) {
    if (g_flashduck_controller != nullptr) {
        g_flashduck_controller->SaveGaitDefaults(gait);
    }
}
