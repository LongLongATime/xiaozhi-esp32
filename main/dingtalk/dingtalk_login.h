// main/dingtalk/dingtalk_login.h
#ifndef DINGTALK_LOGIN_H
#define DINGTALK_LOGIN_H

#include "dingtalk_user.h"
#include "dingtalk_api.h"

#include <functional>
#include <memory>
#include <esp_timer.h>

// 钉钉登录控制器
class DingtalkLogin {
public:
    DingtalkLogin();
    ~DingtalkLogin();

    // 启动登录流程
    void Start();

    // 停止登录流程
    void Stop();

    // 获取当前状态
    DingtalkLoginState GetState() const { return state_; }

    // 获取用户信息
    const DingtalkUser& GetUser() const { return user_; }

    // 设置状态回调
    void SetStateCallback(std::function<void(DingtalkLoginState)> callback);

    // 设置显示回调（用于显示二维码和用户信息）
    void SetDisplayCallbacks(
        std::function<void(const std::string&)> show_qrcode,
        std::function<void(const DingtalkUser&)> show_user,
        std::function<void(const std::string&)> show_error
    );

private:
    DingtalkLoginState state_;
    DingtalkUser user_;
    std::string session_id_;
    std::unique_ptr<DingtalkApi> api_;

    esp_timer_handle_t poll_timer_;
    int poll_count_;
    int max_poll_count_;

    std::function<void(DingtalkLoginState)> state_callback_;
    std::function<void(const std::string&)> show_qrcode_callback_;
    std::function<void(const DingtalkUser&)> show_user_callback_;
    std::function<void(const std::string&)> show_error_callback_;

    void SetState(DingtalkLoginState new_state);
    void RequestQrCode();
    void StartPolling();
    void StopPolling();
    static void PollTimerCallback(void* arg);
    void DoPoll();
    void OnLoginSuccess();
    void OnQrCodeExpired();
    void OnTimeout();
    void OnFailed(const std::string& error);
};

#endif // DINGTALK_LOGIN_H