// main/dingtalk/dingtalk_login.cc
#include "dingtalk_login.h"
#include "dingtalk_storage.h"

#include <esp_log.h>
#include <esp_timer.h>

// 默认配置值（后续通过 Kconfig 配置）
#define DINGTALK_POLL_INTERVAL_MS 3000
#define DINGTALK_LOGIN_TIMEOUT_MS 120000

#define TAG "DingtalkLogin"

DingtalkLogin::DingtalkLogin()
    : state_(DingtalkLoginState::kIdle),
      poll_timer_(nullptr),
      poll_count_(0),
      max_poll_count_(DINGTALK_LOGIN_TIMEOUT_MS / DINGTALK_POLL_INTERVAL_MS) {
    // API 基础 URL 通过构造函数参数传入或使用默认值
    // 这里使用空字符串，实际使用时需要设置
    api_ = std::make_unique<DingtalkApi>("");

    // 创建轮询定时器
    esp_timer_create_args_t timer_args = {
        .callback = PollTimerCallback,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "dingtalk_poll_timer",
        .skip_unhandled_events = true
    };
    esp_timer_create(&timer_args, &poll_timer_);
}

DingtalkLogin::~DingtalkLogin() {
    StopPolling();
    if (poll_timer_ != nullptr) {
        esp_timer_stop(poll_timer_);
        esp_timer_delete(poll_timer_);
        poll_timer_ = nullptr;
    }
}

void DingtalkLogin::SetStateCallback(std::function<void(DingtalkLoginState)> callback) {
    state_callback_ = callback;
}

void DingtalkLogin::SetDisplayCallbacks(
    std::function<void(const std::string&)> show_qrcode,
    std::function<void(const DingtalkUser&)> show_user,
    std::function<void(const std::string&)> show_error) {
    show_qrcode_callback_ = show_qrcode;
    show_user_callback_ = show_user;
    show_error_callback_ = show_error;
}

void DingtalkLogin::SetState(DingtalkLoginState new_state) {
    if (state_ == new_state) {
        return;
    }
    state_ = new_state;
    ESP_LOGI(TAG, "State changed to: %d", static_cast<int>(new_state));
    if (state_callback_) {
        state_callback_(new_state);
    }
}

void DingtalkLogin::Start() {
    ESP_LOGI(TAG, "Starting Dingtalk login flow");
    poll_count_ = 0;
    SetState(DingtalkLoginState::kRequestingQr);
    RequestQrCode();
}

void DingtalkLogin::Stop() {
    ESP_LOGI(TAG, "Stopping Dingtalk login flow");
    StopPolling();
    SetState(DingtalkLoginState::kIdle);
}

void DingtalkLogin::RequestQrCode() {
    DingtalkApi::QrCodeResponse response;
    if (!api_->GetQrCode(response)) {
        OnFailed("无法获取登录二维码");
        return;
    }

    session_id_ = response.session_id;
    ESP_LOGI(TAG, "Got QR code, session_id: %s, expires_in: %d",
             session_id_.c_str(), response.expires_in);

    SetState(DingtalkLoginState::kShowingQr);
    if (show_qrcode_callback_) {
        show_qrcode_callback_(response.qr_code_url);
    }

    // 开始轮询登录状态
    poll_count_ = 0;
    StartPolling();
}

void DingtalkLogin::StartPolling() {
    if (poll_timer_ != nullptr) {
        // 周期性定时器，单位是微秒
        esp_timer_start_periodic(poll_timer_, DINGTALK_POLL_INTERVAL_MS * 1000);
    }
    SetState(DingtalkLoginState::kPolling);
}

void DingtalkLogin::StopPolling() {
    if (poll_timer_ != nullptr) {
        esp_timer_stop(poll_timer_);
    }
}

void DingtalkLogin::PollTimerCallback(void* arg) {
    DingtalkLogin* login = static_cast<DingtalkLogin*>(arg);
    login->DoPoll();
}

void DingtalkLogin::DoPoll() {
    poll_count_++;

    if (poll_count_ > max_poll_count_) {
        OnTimeout();
        return;
    }

    DingtalkApi::StatusResponse response;
    if (!api_->GetStatus(session_id_, response)) {
        ESP_LOGW(TAG, "Failed to get status (poll %d/%d), retrying...",
                 poll_count_, max_poll_count_);
        return;
    }

    ESP_LOGD(TAG, "Login status: %s (poll %d/%d)",
             response.status.c_str(), poll_count_, max_poll_count_);

    if (response.status == "waiting") {
        // 继续轮询，等待用户扫码
        return;
    } else if (response.status == "expired") {
        OnQrCodeExpired();
    } else if (response.status == "success") {
        OnLoginSuccess();
    } else {
        ESP_LOGW(TAG, "Unknown status: %s", response.status.c_str());
    }
}

void DingtalkLogin::OnLoginSuccess() {
    StopPolling();
    SetState(DingtalkLoginState::kFetchingUser);

    DingtalkApi::UserResponse response;
    if (!api_->GetUser(session_id_, response)) {
        OnFailed("无法获取用户信息");
        return;
    }

    // 构建用户信息
    user_.user_id = response.user_id;
    user_.name = response.name;
    user_.avatar_url = response.avatar_url;
    user_.department = response.department;
    user_.login_time = esp_timer_get_time() / 1000;  // 转换为毫秒

    ESP_LOGI(TAG, "User info: %s (id: %s, dept: %s)",
             user_.name.c_str(), user_.user_id.c_str(), user_.department.c_str());

    // 存储用户信息到 NVS
    DingtalkStorage::SaveUser(user_);

    // 显示用户信息
    if (show_user_callback_) {
        show_user_callback_(user_);
    }

    // 上报用户信息到云端（异步，不阻塞主流程）
    api_->ReportUser(user_);

    SetState(DingtalkLoginState::kSuccess);
}

void DingtalkLogin::OnQrCodeExpired() {
    StopPolling();
    ESP_LOGI(TAG, "QR code expired, refreshing...");

    if (show_error_callback_) {
        show_error_callback_("二维码已过期，正在刷新...");
    }

    // 自动刷新二维码
    poll_count_ = 0;
    SetState(DingtalkLoginState::kRequestingQr);
    RequestQrCode();
}

void DingtalkLogin::OnTimeout() {
    StopPolling();
    ESP_LOGW(TAG, "Login timeout after %d polls", poll_count_);
    OnFailed("登录超时，请重试");
}

void DingtalkLogin::OnFailed(const std::string& error) {
    StopPolling();
    SetState(DingtalkLoginState::kFailed);
    ESP_LOGE(TAG, "Login failed: %s", error.c_str());

    if (show_error_callback_) {
        show_error_callback_(error);
    }
}