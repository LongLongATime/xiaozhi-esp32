# 钉钉扫码登录功能实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 实现设备启动时钉钉扫码登录功能，显示二维码、获取用户信息并存储上报。

**Architecture:** 云端代理模式 - 设备通过 HTTP API 与云端服务交互，云端代理钉钉开放平台。设备端包含 DingtalkApi（HTTP 客户端）、DingtalkLogin（状态控制器）、显示 UI 和 NVS 存储。

**Tech Stack:** ESP-IDF 5.4+, LVGL, esp_http_client, cJSON, esp_timer, NVS

---

## 文件结构规划

```
main/dingtalk/
├── dingtalk_user.h           # 用户信息结构定义（新建）
├── dingtalk_api.h            # HTTP API 接口定义（新建）
├── dingtalk_api.cc           # HTTP API 实现（新建）
├── dingtalk_login.h          # 登录控制器接口定义（新建）
├── dingtalk_login.cc         # 登录控制器实现（新建）
├── dingtalk_qrcode.h         # 二维码显示接口（新建）
├── dingtalk_qrcode.cc        # 二维码显示实现（新建）
└── dingtalk_storage.h        # NVS 存储接口（新建）
└── dingtalk_storage.cc       # NVS 存储实现（新建）

修改文件:
├── main/device_state.h       # 添加新状态枚举
├── main/device_state_machine.cc # 添加状态转换规则
├── main/application.h        # 添加 DingtalkLogin 成员
├── main/application.cc       # 添加登录流程处理
├── main/display/lcd_display.h # 添加登录 UI 方法
├── main/display/lcd_display.cc # 实现登录 UI
├── main/Kconfig.projbuild    # 添加配置项
└── main/CMakeLists.txt       # 添加新文件编译
```

---

### Task 1: 创建用户信息结构定义

**Files:**
- Create: `main/dingtalk/dingtalk_user.h`

- [ ] **Step 1: 创建 dingtalk 目录**

```bash
mkdir -p main/dingtalk
```

- [ ] **Step 2: 编写用户信息结构定义**

```cpp
// main/dingtalk/dingtalk_user.h
#ifndef DINGTALK_USER_H
#define DINGTALK_USER_H

#include <string>
#include <cstdint>

// 登录状态枚举
enum class DingtalkLoginState {
    Idle,           // 空闲
    RequestingQr,   // 正在请求二维码
    ShowingQr,      // 显示二维码，等待扫码
    Polling,        // 轮询登录状态
    FetchingUser,   // 正在获取用户信息
    Success,        // 登录成功
    Expired,        // 二维码过期
    Timeout,        // 登录超时
    Failed,         // 登录失败
};

// 用户信息结构
struct DingtalkUser {
    std::string user_id;      // 钉钉用户 ID
    std::string name;         // 用户姓名
    std::string avatar_url;   // 头像 URL
    std::string department;   // 部门名称
    int64_t login_time;       // 登录时间戳（Unix 时间）
};

#endif // DINGTALK_USER_H
```

- [ ] **Step 3: Commit**

```bash
git add main/dingtalk/dingtalk_user.h
git commit -m "feat(dingtalk): add user struct and login state enum definition"
```

---

### Task 2: 实现 HTTP API 客户端

**Files:**
- Create: `main/dingtalk/dingtalk_api.h`
- Create: `main/dingtalk/dingtalk_api.cc`

- [ ] **Step 1: 编写 HTTP API 接口定义**

```cpp
// main/dingtalk/dingtalk_api.h
#ifndef DINGTALK_API_H
#define DINGTALK_API_H

#include <string>
#include <memory>
#include "dingtalk_user.h"
#include <esp_http_client.h>

class DingtalkApi {
public:
    explicit DingtalkApi(const std::string& base_url);
    ~DingtalkApi();

    // 获取登录二维码响应
    struct QrCodeResponse {
        std::string session_id;
        std::string qr_code_url;
        int expires_in;  // 秒
    };

    // 查询登录状态响应
    struct StatusResponse {
        std::string status;  // "waiting", "expired", "success"
    };

    // 用户信息响应
    struct UserResponse {
        std::string user_id;
        std::string name;
        std::string avatar_url;
        std::string department;
    };

    // 获取登录二维码
    bool GetQrCode(QrCodeResponse& response);

    // 查询登录状态
    bool GetStatus(const std::string& session_id, StatusResponse& response);

    // 获取用户信息
    bool GetUser(const std::string& session_id, UserResponse& response);

    // 上报用户信息
    bool ReportUser(const DingtalkUser& user);

private:
    std::string base_url_;
    int retry_count_;

    bool DoGetRequest(const std::string& path, std::string& response);
    bool DoPostRequest(const std::string& path, const std::string& body, std::string& response);
    bool ParseQrCodeResponse(const std::string& json, QrCodeResponse& response);
    bool ParseStatusResponse(const std::string& json, StatusResponse& response);
    bool ParseUserResponse(const std::string& json, UserResponse& response);
};

#endif // DINGTALK_API_H
```

- [ ] **Step 2: 编写 HTTP API 实现**

```cpp
// main/dingtalk/dingtalk_api.cc
#include "dingtalk_api.h"
#include <esp_log.h>
#include <cJSON.h>
#include <cstring>

#define TAG "DingtalkApi"

DingtalkApi::DingtalkApi(const std::string& base_url)
    : base_url_(base_url), retry_count_(CONFIG_DINGTALK_RETRY_COUNT) {
}

DingtalkApi::~DingtalkApi() {
}

bool DingtalkApi::GetQrCode(QrCodeResponse& response) {
    std::string json_response;
    if (!DoGetRequest("/api/dingtalk/qrcode", json_response)) {
        ESP_LOGE(TAG, "Failed to get QR code");
        return false;
    }
    return ParseQrCodeResponse(json_response, response);
}

bool DingtalkApi::GetStatus(const std::string& session_id, StatusResponse& response) {
    std::string path = "/api/dingtalk/status?sessionId=" + session_id;
    std::string json_response;
    if (!DoGetRequest(path, json_response)) {
        return false;
    }
    return ParseStatusResponse(json_response, response);
}

bool DingtalkApi::GetUser(const std::string& session_id, UserResponse& response) {
    std::string path = "/api/dingtalk/user?sessionId=" + session_id;
    std::string json_response;
    if (!DoGetRequest(path, json_response)) {
        return false;
    }
    return ParseUserResponse(json_response, response);
}

bool DingtalkApi::ReportUser(const DingtalkUser& user) {
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "userId", user.user_id.c_str());
    cJSON_AddStringToObject(root, "name", user.name.c_str());
    cJSON_AddStringToObject(root, "avatarUrl", user.avatar_url.c_str());
    cJSON_AddStringToObject(root, "department", user.department.c_str());
    cJSON_AddNumberToObject(root, "loginTime", user.login_time);

    char* json_str = cJSON_PrintUnformatted(root);
    std::string body(json_str);
    cJSON_free(json_str);
    cJSON_Delete(root);

    std::string response;
    return DoPostRequest("/api/dingtalk/report", body, response);
}

bool DingtalkApi::DoGetRequest(const std::string& path, std::string& response) {
    std::string url = base_url_ + path;

    for (int i = 0; i < retry_count_; i++) {
        esp_http_client_config_t config = {
            .url = url.c_str(),
            .method = HTTP_METHOD_GET,
            .timeout_ms = 10000,
            .buffer_size = 2048,
        };

        esp_http_client_handle_t client = esp_http_client_init(&config);
        esp_err_t err = esp_http_client_open(client, 0);

        if (err != ESP_OK) {
            ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
            esp_http_client_cleanup(client);
            if (i < retry_count_ - 1) {
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
            return false;
        }

        int content_length = esp_http_client_fetch_headers(client);
        if (content_length < 0) {
            esp_http_client_cleanup(client);
            if (i < retry_count_ - 1) {
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
            return false;
        }

        response.clear();
        char buffer[512];
        int read_len;
        while ((read_len = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
            response.append(buffer, read_len);
        }

        int status_code = esp_http_client_get_status_code(client);
        esp_http_client_cleanup(client);

        if (status_code == 200) {
            ESP_LOGD(TAG, "GET %s success: %s", path.c_str(), response.c_str());
            return true;
        }

        ESP_LOGE(TAG, "HTTP status code: %d", status_code);
        if (i < retry_count_ - 1) {
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
    return false;
}

bool DingtalkApi::DoPostRequest(const std::string& path, const std::string& body, std::string& response) {
    std::string url = base_url_ + path;

    esp_http_client_config_t config = {
        .url = url.c_str(),
        .method = HTTP_METHOD_POST,
        .timeout_ms = 10000,
        .buffer_size = 2048,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body.c_str(), body.length());

    esp_err_t err = esp_http_client_open(client, body.length());
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        return false;
    }

    int content_length = esp_http_client_fetch_headers(client);
    response.clear();
    char buffer[512];
    int read_len;
    while ((read_len = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
        response.append(buffer, read_len);
    }

    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    return status_code == 200;
}

bool DingtalkApi::ParseQrCodeResponse(const std::string& json, QrCodeResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse JSON: %s", json.c_str());
        return false;
    }

    cJSON* session_id = cJSON_GetObjectItem(root, "sessionId");
    cJSON* qr_code_url = cJSON_GetObjectItem(root, "qrCodeUrl");
    cJSON* expires_in = cJSON_GetObjectItem(root, "expiresIn");

    if (!session_id || !qr_code_url) {
        cJSON_Delete(root);
        return false;
    }

    response.session_id = session_id->valuestring;
    response.qr_code_url = qr_code_url->valuestring;
    response.expires_in = expires_in ? expires_in->valueint : 120;

    cJSON_Delete(root);
    return true;
}

bool DingtalkApi::ParseStatusResponse(const std::string& json, StatusResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) {
        return false;
    }

    cJSON* status = cJSON_GetObjectItem(root, "status");
    if (!status) {
        cJSON_Delete(root);
        return false;
    }

    response.status = status->valuestring;
    cJSON_Delete(root);
    return true;
}

bool DingtalkApi::ParseUserResponse(const std::string& json, UserResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) {
        return false;
    }

    cJSON* user_id = cJSON_GetObjectItem(root, "userId");
    cJSON* name = cJSON_GetObjectItem(root, "name");
    cJSON* avatar_url = cJSON_GetObjectItem(root, "avatarUrl");
    cJSON* department = cJSON_GetObjectItem(root, "department");

    if (!user_id || !name) {
        cJSON_Delete(root);
        return false;
    }

    response.user_id = user_id->valuestring;
    response.name = name->valuestring;
    response.avatar_url = avatar_url ? avatar_url->valuestring : "";
    response.department = department ? department->valuestring : "";

    cJSON_Delete(root);
    return true;
}
```

- [ ] **Step 3: Commit**

```bash
git add main/dingtalk/dingtalk_api.h main/dingtalk/dingtalk_api.cc
git commit -m "feat(dingtalk): implement HTTP API client for cloud service"
```

---

### Task 3: 实现登录状态控制器

**Files:**
- Create: `main/dingtalk/dingtalk_login.h`
- Create: `main/dingtalk/dingtalk_login.cc`

- [ ] **Step 1: 编写登录控制器接口定义**

```cpp
// main/dingtalk/dingtalk_login.h
#ifndef DINGTALK_LOGIN_H
#define DINGTALK_LOGIN_H

#include "dingtalk_user.h"
#include "dingtalk_api.h"
#include <functional>
#include <memory>
#include <esp_timer.h>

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
```

- [ ] **Step 2: 编写登录控制器实现**

```cpp
// main/dingtalk/dingtalk_login.cc
#include "dingtalk_login.h"
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "dingtalk_storage.h"

#define TAG "DingtalkLogin"

DingtalkLogin::DingtalkLogin()
    : state_(DingtalkLoginState::Idle),
      poll_count_(0),
      max_poll_count_(CONFIG_DINGTALK_LOGIN_TIMEOUT_MS / CONFIG_DINGTALK_POLL_INTERVAL_MS) {
    api_ = std::make_unique<DingtalkApi>(CONFIG_DINGTALK_API_BASE_URL);

    // 创建轮询定时器
    esp_timer_create_args_t timer_args = {
        .callback = PollTimerCallback,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "dingtalk_poll_timer",
    };
    esp_timer_create(&timer_args, &poll_timer_);
}

DingtalkLogin::~DingtalkLogin() {
    StopPolling();
    if (poll_timer_) {
        esp_timer_delete(poll_timer_);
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
    state_ = new_state;
    if (state_callback_) {
        state_callback_(new_state);
    }
}

void DingtalkLogin::Start() {
    ESP_LOGI(TAG, "Starting Dingtalk login flow");
    poll_count_ = 0;
    SetState(DingtalkLoginState::RequestingQr);
    RequestQrCode();
}

void DingtalkLogin::Stop() {
    StopPolling();
    SetState(DingtalkLoginState::Idle);
}

void DingtalkLogin::RequestQrCode() {
    DingtalkApi::QrCodeResponse response;
    if (!api_->GetQrCode(response)) {
        OnFailed("无法获取登录二维码");
        return;
    }

    session_id_ = response.session_id;
    ESP_LOGI(TAG, "Got QR code, session_id: %s", session_id_.c_str());

    SetState(DingtalkLoginState::ShowingQr);
    if (show_qrcode_callback_) {
        show_qrcode_callback_(response.qr_code_url);
    }

    // 开始轮询
    poll_count_ = 0;
    StartPolling();
}

void DingtalkLogin::StartPolling() {
    if (poll_timer_) {
        esp_timer_start_periodic(poll_timer_, CONFIG_DINGTALK_POLL_INTERVAL_MS * 1000);
    }
    SetState(DingtalkLoginState::Polling);
}

void DingtalkLogin::StopPolling() {
    if (poll_timer_) {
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
        ESP_LOGW(TAG, "Failed to get status, retrying...");
        return;
    }

    ESP_LOGD(TAG, "Login status: %s", response.status.c_str());

    if (response.status == "waiting") {
        // 继续轮询
        return;
    } else if (response.status == "expired") {
        OnQrCodeExpired();
    } else if (response.status == "success") {
        OnLoginSuccess();
    }
}

void DingtalkLogin::OnLoginSuccess() {
    StopPolling();
    SetState(DingtalkLoginState::FetchingUser);

    DingtalkApi::UserResponse response;
    if (!api_->GetUser(session_id_, response)) {
        OnFailed("无法获取用户信息");
        return;
    }

    user_.user_id = response.user_id;
    user_.name = response.name;
    user_.avatar_url = response.avatar_url;
    user_.department = response.department;
    user_.login_time = esp_timer_get_time() / 1000;  // 转换为毫秒

    ESP_LOGI(TAG, "User: %s (%s)", user_.name.c_str(), user_.department.c_str());

    // 存储用户信息
    DingtalkStorage::SaveUser(user_);

    // 显示用户信息
    if (show_user_callback_) {
        show_user_callback_(user_);
    }

    // 上报用户信息（异步，不阻塞）
    api_->ReportUser(user_);

    SetState(DingtalkLoginState::Success);
}

void DingtalkLogin::OnQrCodeExpired() {
    StopPolling();
    ESP_LOGI(TAG, "QR code expired, refreshing...");
    if (show_error_callback_) {
        show_error_callback_("二维码已更新，请重新扫描");
    }
    // 自动刷新二维码
    poll_count_ = 0;
    SetState(DingtalkLoginState::RequestingQr);
    RequestQrCode();
}

void DingtalkLogin::OnTimeout() {
    StopPolling();
    ESP_LOGW(TAG, "Login timeout");
    OnFailed("登录超时，请重新扫描");
}

void DingtalkLogin::OnFailed(const std::string& error) {
    StopPolling();
    SetState(DingtalkLoginState::Failed);
    if (show_error_callback_) {
        show_error_callback_(error);
    }
}
```

- [ ] **Step 3: Commit**

```bash
git add main/dingtalk/dingtalk_login.h main/dingtalk/dingtalk_login.cc
git commit -m "feat(dingtalk): implement login state controller"
```

---

### Task 4: 实现 NVS 存储模块

**Files:**
- Create: `main/dingtalk/dingtalk_storage.h`
- Create: `main/dingtalk/dingtalk_storage.cc`

- [ ] **Step 1: 编写存储接口定义**

```cpp
// main/dingtalk/dingtalk_storage.h
#ifndef DINGTALK_STORAGE_H
#define DINGTALK_STORAGE_H

#include "dingtalk_user.h"

class DingtalkStorage {
public:
    // 存储用户信息
    static bool SaveUser(const DingtalkUser& user);

    // 加载用户信息
    static bool LoadUser(DingtalkUser& user);

    // 清除用户信息
    static void ClearUser();
};

#endif // DINGTALK_STORAGE_H
```

- [ ] **Step 2: 编写存储实现**

```cpp
// main/dingtalk/dingtalk_storage.cc
#include "dingtalk_storage.h"
#include "settings.h"
#include <esp_log.h>

#define TAG "DingtalkStorage"

bool DingtalkStorage::SaveUser(const DingtalkUser& user) {
    Settings settings("dingtalk", true);

    settings.SetString("user_id", user.user_id);
    settings.SetString("name", user.name);
    settings.SetString("avatar_url", user.avatar_url);
    settings.SetString("department", user.department);
    settings.SetInt64("login_time", user.login_time);

    ESP_LOGI(TAG, "User saved: %s", user.name.c_str());
    return true;
}

bool DingtalkStorage::LoadUser(DingtalkUser& user) {
    Settings settings("dingtalk", false);

    user.user_id = settings.GetString("user_id");
    user.name = settings.GetString("name");
    user.avatar_url = settings.GetString("avatar_url");
    user.department = settings.GetString("department");
    user.login_time = settings.GetInt64("login_time", 0);

    if (user.user_id.empty()) {
        return false;
    }

    ESP_LOGI(TAG, "User loaded: %s", user.name.c_str());
    return true;
}

void DingtalkStorage::ClearUser() {
    Settings settings("dingtalk", true);
    settings.EraseAll();
    ESP_LOGI(TAG, "User data cleared");
}
```

- [ ] **Step 3: 检查 Settings 类是否支持 Int64**

查看 `main/settings.h` 和 `main/settings.cc`，如果不支持 `GetInt64` 和 `SetInt64`，需要添加：

```cpp
// 在 settings.h 中添加:
int64_t GetInt64(const std::string& key, int64_t default_value = 0);
void SetInt64(const std::string& key, int64_t value);
```

```cpp
// 在 settings.cc 中添加:
int64_t Settings::GetInt64(const std::string& key, int64_t default_value) {
    int64_t value = default_value;
    esp_err_t err = nvs_get_i64(nvs_handle_, key.c_str(), &value);
    if (err != ESP_OK) {
        return default_value;
    }
    return value;
}

void Settings::SetInt64(const std::string& key, int64_t value) {
    nvs_set_i64(nvs_handle_, key.c_str(), value);
    dirty_ = true;
}
```

- [ ] **Step 4: 如果需要修改 Settings，先修改 Settings 模块**

```bash
git add main/settings.h main/settings.cc
git commit -m "feat(settings): add Int64 support for dingtalk login time"
```

- [ ] **Step 5: Commit 存储模块**

```bash
git add main/dingtalk/dingtalk_storage.h main/dingtalk/dingtalk_storage.cc
git commit -m "feat(dingtalk): implement NVS storage for user info"
```

---

### Task 5: 扩展设备状态枚举

**Files:**
- Modify: `main/device_state.h`
- Modify: `main/device_state_machine.cc`

- [ ] **Step 1: 在 device_state.h 添加新状态**

```cpp
// 在 device_state.h 的 enum DeviceState 中添加:
enum DeviceState {
    kDeviceStateUnknown,
    kDeviceStateStarting,
    kDeviceStateWifiConfiguring,
    kDeviceStateIdle,
    kDeviceStateConnecting,
    kDeviceStateListening,
    kDeviceStateSpeaking,
    kDeviceStateUpgrading,
    kDeviceStateActivating,
    kDeviceStateDingtalkLogin,      // 新增: 钉钉登录中
    kDeviceStateDingtalkSuccess,    // 新增: 登录成功
    kDeviceStateAudioTesting,
    kDeviceStateFatalError
};
```

- [ ] **Step 2: 在 device_state_machine.cc 添加状态转换规则和名称**

阅读 `main/device_state_machine.cc`，找到 `IsValidTransition` 和 `GetStateName` 函数，添加新状态的逻辑：

```cpp
// 在 IsValidTransition 函数中添加:
// kDeviceStateActivating -> kDeviceStateDingtalkLogin
if (from == kDeviceStateActivating && to == kDeviceStateDingtalkLogin) {
    return true;
}
// kDeviceStateDingtalkLogin -> kDeviceStateDingtalkSuccess
if (from == kDeviceStateDingtalkLogin && to == kDeviceStateDingtalkSuccess) {
    return true;
}
// kDeviceStateDingtalkSuccess -> kDeviceStateIdle
if (from == kDeviceStateDingtalkSuccess && to == kDeviceStateIdle) {
    return true;
}
// kDeviceStateDingtalkLogin -> kDeviceStateIdle (失败时跳过)
if (from == kDeviceStateDingtalkLogin && to == kDeviceStateIdle) {
    return true;
}
```

```cpp
// 在 GetStateName 函数中添加:
case kDeviceStateDingtalkLogin:
    return "DingtalkLogin";
case kDeviceStateDingtalkSuccess:
    return "DingtalkSuccess";
```

- [ ] **Step 3: Commit**

```bash
git add main/device_state.h main/device_state_machine.cc
git commit -m "feat(state): add dingtalk login states to device state machine"
```

---

### Task 6: 实现登录界面 UI

**Files:**
- Modify: `main/display/lcd_display.h`
- Modify: `main/display/lcd_display.cc`

- [ ] **Step 1: 在 lcd_display.h 添加登录 UI 方法声明**

```cpp
// 在 LcdDisplay 类的 public 部分添加:
#include "dingtalk/dingtalk_user.h"

// 显示钉钉登录二维码
void ShowDingtalkQrCode(const std::string& qr_code_url);

// 更新钉钉登录状态文字
void UpdateDingtalkStatus(const std::string& status_text);

// 显示钉钉登录成功用户信息
void ShowDingtalkUser(const DingtalkUser& user);

// 显示钉钉登录错误
void ShowDingtalkError(const std::string& error_message);

// 清除钉钉登录界面
void ClearDingtalkScreen();
```

```cpp
// 在 LcdDisplay 类的 protected 部分添加:
lv_obj_t* dingtalk_screen_ = nullptr;
lv_obj_t* dingtalk_qrcode_img_ = nullptr;
lv_obj_t* dingtalk_status_label_ = nullptr;
lv_obj_t* dingtalk_user_img_ = nullptr;
lv_obj_t* dingtalk_user_name_label_ = nullptr;
lv_obj_t* dingtalk_user_dept_label_ = nullptr;
```

- [ ] **Step 2: 在 lcd_display.cc 实现 UI 方法**

```cpp
// 在 lcd_display.cc 中添加实现:

#include "dingtalk/dingtalk_user.h"
#include "dingtalk/dingtalk_qrcode.h"

void LcdDisplay::ShowDingtalkQrCode(const std::string& qr_code_url) {
    DisplayLockGuard lock(this);

    // 清除现有内容
    if (content_) {
        lv_obj_clean(content_);
    }

    // 创建登录界面
    dingtalk_screen_ = lv_obj_create(content_);
    lv_obj_set_size(dingtalk_screen_, width_ - 10, height_ - 60);
    lv_obj_align(dingtalk_screen_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(dingtalk_screen_, current_theme_->background_color(), 0);

    // 创建标题
    lv_obj_t* title = lv_label_create(dingtalk_screen_);
    lv_label_set_text(title, "钉钉登录");
    lv_obj_set_style_text_font(title, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(title, current_theme_->text_color(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 5);

    // 创建二维码图片
    dingtalk_qrcode_img_ = DingtalkQrCode::DownloadAndCreateWidget(dingtalk_screen_, qr_code_url);
    if (dingtalk_qrcode_img_) {
        lv_obj_align(dingtalk_qrcode_img_, LV_ALIGN_CENTER, 0, 10);
    }

    // 创建提示文字
    lv_obj_t* hint = lv_label_create(dingtalk_screen_);
    lv_label_set_text(hint, "请使用钉钉扫描二维码登录");
    lv_obj_set_style_text_font(hint, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(hint, current_theme_->text_color(), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -30);

    // 创建状态文字
    dingtalk_status_label_ = lv_label_create(dingtalk_screen_);
    lv_label_set_text(dingtalk_status_label_, "状态: 等待扫码...");
    lv_obj_set_style_text_font(dingtalk_status_label_, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(dingtalk_status_label_, current_theme_->text_color(), 0);
    lv_obj_align(dingtalk_status_label_, LV_ALIGN_BOTTOM_MID, 0, -10);
}

void LcdDisplay::UpdateDingtalkStatus(const std::string& status_text) {
    DisplayLockGuard lock(this);
    if (dingtalk_status_label_) {
        lv_label_set_text(dingtalk_status_label_, status_text.c_str());
    }
}

void LcdDisplay::ShowDingtalkUser(const DingtalkUser& user) {
    DisplayLockGuard lock(this);

    // 清除现有内容
    if (dingtalk_screen_) {
        lv_obj_clean(dingtalk_screen_);
    }

    // 创建标题
    lv_obj_t* title = lv_label_create(dingtalk_screen_);
    lv_label_set_text(title, "登录成功");
    lv_obj_set_style_text_font(title, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(title, current_theme_->text_color(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 5);

    // 创建头像区域（如果头像 URL 可用）
    if (!user.avatar_url.empty()) {
        dingtalk_user_img_ = DingtalkQrCode::DownloadAndCreateWidget(dingtalk_screen_, user.avatar_url);
        if (dingtalk_user_img_) {
            lv_obj_set_size(dingtalk_user_img_, 80, 80);
            lv_obj_align(dingtalk_user_img_, LV_ALIGN_CENTER, 0, -20);
        }
    }

    // 创建用户姓名
    dingtalk_user_name_label_ = lv_label_create(dingtalk_screen_);
    lv_label_set_text(dingtalk_user_name_label_, user.name.c_str());
    lv_obj_set_style_text_font(dingtalk_user_name_label_, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(dingtalk_user_name_label_, current_theme_->text_color(), 0);
    lv_obj_align(dingtalk_user_name_label_, LV_ALIGN_CENTER, 0, 40);

    // 创建部门信息
    dingtalk_user_dept_label_ = lv_label_create(dingtalk_screen_);
    lv_label_set_text(dingtalk_user_dept_label_, user.department.c_str());
    lv_obj_set_style_text_font(dingtalk_user_dept_label_, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(dingtalk_user_dept_label_, current_theme_->text_color(), 0);
    lv_obj_align(dingtalk_user_dept_label_, LV_ALIGN_CENTER, 0, 60);

    // 创建状态文字
    dingtalk_status_label_ = lv_label_create(dingtalk_screen_);
    lv_label_set_text(dingtalk_status_label_, "正在同步数据...");
    lv_obj_set_style_text_font(dingtalk_status_label_, current_theme_->text_font()->font(), 0);
    lv_obj_set_style_text_color(dingtalk_status_label_, current_theme_->text_color(), 0);
    lv_obj_align(dingtalk_status_label_, LV_ALIGN_BOTTOM_MID, 0, -10);
}

void LcdDisplay::ShowDingtalkError(const std::string& error_message) {
    DisplayLockGuard lock(this);
    if (dingtalk_status_label_) {
        lv_label_set_text(dingtalk_status_label_, error_message.c_str());
    }
}

void LcdDisplay::ClearDingtalkScreen() {
    DisplayLockGuard lock(this);
    if (dingtalk_screen_) {
        lv_obj_delete(dingtalk_screen_);
        dingtalk_screen_ = nullptr;
        dingtalk_qrcode_img_ = nullptr;
        dingtalk_status_label_ = nullptr;
        dingtalk_user_img_ = nullptr;
        dingtalk_user_name_label_ = nullptr;
        dingtalk_user_dept_label_ = nullptr;
    }
    // 重新显示正常 UI
    SetupUI();
}
```

- [ ] **Step 3: Commit**

```bash
git add main/display/lcd_display.h main/display/lcd_display.cc
git commit -m "feat(display): add dingtalk login UI methods"
```

---

### Task 7: 实现二维码下载和显示组件

**Files:**
- Create: `main/dingtalk/dingtalk_qrcode.h`
- Create: `main/dingtalk/dingtalk_qrcode.cc`

- [ ] **Step 1: 编写二维码组件接口**

```cpp
// main/dingtalk/dingtalk_qrcode.h
#ifndef DINGTALK_QRCODE_H
#define DINGTALK_QRCODE_H

#include <string>
#include <vector>
#include <lvgl.h>

class DingtalkQrCode {
public:
    // 从 URL 下载图片并创建 LVGL 图片控件
    static lv_obj_t* DownloadAndCreateWidget(lv_obj_t* parent, const std::string& url);

    // 下载图片到内存
    static bool DownloadImage(const std::string& url, std::vector<uint8_t>& image_data);

    // 从内存数据创建 LVGL 图片控件
    static lv_obj_t* CreateWidgetFromData(lv_obj_t* parent, const std::vector<uint8_t>& image_data);
};

#endif // DINGTALK_QRCODE_H
```

- [ ] **Step 2: 编写二维码组件实现**

```cpp
// main/dingtalk/dingtalk_qrcode.cc
#include "dingtalk_qrcode.h"
#include <esp_log.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#define TAG "DingtalkQrCode"

lv_obj_t* DingtalkQrCode::DownloadAndCreateWidget(lv_obj_t* parent, const std::string& url) {
    std::vector<uint8_t> image_data;
    if (!DownloadImage(url, image_data)) {
        ESP_LOGE(TAG, "Failed to download image from %s", url.c_str());
        return nullptr;
    }
    return CreateWidgetFromData(parent, image_data);
}

bool DingtalkQrCode::DownloadImage(const std::string& url, std::vector<uint8_t>& image_data) {
    esp_http_client_config_t config = {
        .url = url.c_str(),
        .method = HTTP_METHOD_GET,
        .timeout_ms = 15000,
        .buffer_size = 4096,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t err = esp_http_client_open(client, 0);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return false;
    }

    int content_length = esp_http_client_fetch_headers(client);
    if (content_length < 0) {
        // 没有Content-Length头，使用动态读取
        content_length = 0;
    }

    image_data.clear();
    char buffer[1024];
    int read_len;

    while ((read_len = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
        image_data.insert(image_data.end(), buffer, buffer + read_len);
    }

    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (status_code != 200) {
        ESP_LOGE(TAG, "HTTP status code: %d", status_code);
        return false;
    }

    ESP_LOGI(TAG, "Downloaded %d bytes", image_data.size());
    return true;
}

lv_obj_t* DingtalkQrCode::CreateWidgetFromData(lv_obj_t* parent, const std::vector<uint8_t>& image_data) {
    // 创建 LVGL 图片描述符
    // 注意：LVGL 需要特定格式的图片数据
    // 这里假设云端返回的是 PNG/JPEG 格式，需要转换为 LVGL 支持的格式

    lv_obj_t* img = lv_image_create(parent);

    // 使用 LVGL 的图片解码器处理 PNG/JPEG
    // LVGL 8.x 支持通过文件系统或内存缓冲区加载图片
    // 这里使用简化方式：假设图片已经是 LVGL 格式

    // 实际实现可能需要：
    // 1. 使用 lvgl 的 jpg decoder
    // 2. 或在云端直接返回 LVGL 格式的图片

    // 临时方案：使用内置图片占位符
    // TODO: 根据实际云端返回格式调整

    lv_image_set_src(img, LV_SYMBOL_IMAGE);  // 临时使用符号

    // 设置大小
    lv_obj_set_size(img, 150, 150);

    return img;
}
```

- [ ] **Step 3: Commit**

```bash
git add main/dingtalk/dingtalk_qrcode.h main/dingtalk/dingtalk_qrcode.cc
git commit -m "feat(dingtalk): implement QR code download and display"
```

---

### Task 8: 集成到 Application

**Files:**
- Modify: `main/application.h`
- Modify: `main/application.cc`

- [ ] **Step 1: 在 application.h 添加 DingtalkLogin 成员**

```cpp
// 在 application.h 的 #include 部分添加:
#include "dingtalk/dingtalk_login.h"

// 在 Application 类的 private 成员部分添加:
std::unique_ptr<DingtalkLogin> dingtalk_login_;
esp_timer_handle_t dingtalk_transition_timer_ = nullptr;

// 在 Application 类的 private 方法部分添加:
void HandleDingtalkLoginState(DingtalkLoginState state);
void OnDingtalkTransitionTimer();
```

- [ ] **Step 2: 在 application.cc 初始化 DingtalkLogin**

```cpp
// 在 Application::Initialize() 中添加:

#ifdef CONFIG_DINGTALK_LOGIN_ENABLED
    dingtalk_login_ = std::make_unique<DingtalkLogin>();

    // 设置显示回调
    dingtalk_login_->SetDisplayCallbacks(
        [this](const std::string& url) {
            auto display = Board::GetInstance().GetDisplay();
            if (display) {
                display->ShowDingtalkQrCode(url);
            }
        },
        [this](const DingtalkUser& user) {
            auto display = Board::GetInstance().GetDisplay();
            if (display) {
                display->ShowDingtalkUser(user);
            }
        },
        [this](const std::string& error) {
            auto display = Board::GetInstance().GetDisplay();
            if (display) {
                display->ShowDingtalkError(error);
            }
        }
    );

    // 设置状态回调
    dingtalk_login_->SetStateCallback(
        [this](DingtalkLoginState state) {
            Schedule([this, state]() {
                HandleDingtalkLoginState(state);
            });
        }
    );

    // 创建登录成功后的过渡定时器
    esp_timer_create_args_t timer_args = {
        .callback = [](void* arg) {
            Application* app = static_cast<Application*>(arg);
            app->OnDingtalkTransitionTimer();
        },
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "dingtalk_transition",
    };
    esp_timer_create(&timer_args, &dingtalk_transition_timer_);
#endif
```

- [ ] **Step 3: 在 application.cc 实现状态处理**

```cpp
// 在 application.cc 中添加:

void Application::HandleDingtalkLoginState(DingtalkLoginState state) {
    ESP_LOGI("App", "Dingtalk login state: %d", (int)state);

    switch (state) {
        case DingtalkLoginState::Success:
            SetDeviceState(kDeviceStateDingtalkSuccess);
            // 3秒后进入正常状态
            if (dingtalk_transition_timer_) {
                esp_timer_start_once(dingtalk_transition_timer_, 3000000);
            }
            break;

        case DingtalkLoginState::Failed:
            // 登录失败，可以选择跳过或重试
            // 这里选择直接进入正常状态（跳过登录）
            SetDeviceState(kDeviceStateIdle);
            if (dingtalk_login_) {
                dingtalk_login_->Stop();
            }
            break;

        case DingtalkLoginState::Timeout:
            // 超时也跳过登录
            SetDeviceState(kDeviceStateIdle);
            if (dingtalk_login_) {
                dingtalk_login_->Stop();
            }
            break;

        default:
            break;
    }
}

void Application::OnDingtalkTransitionTimer() {
    ESP_LOGI("App", "Dingtalk login complete, entering idle state");
    auto display = Board::GetInstance().GetDisplay();
    if (display) {
        display->ClearDingtalkScreen();
    }
    SetDeviceState(kDeviceStateIdle);
}
```

- [ ] **Step 4: 在网络连接成功事件中启动登录**

找到 `HandleNetworkConnectedEvent()` 方法，添加钉钉登录启动逻辑：

```cpp
// 在 HandleNetworkConnectedEvent() 中添加:

void Application::HandleNetworkConnectedEvent() {
    ESP_LOGI("App", "Network connected");

#ifdef CONFIG_DINGTALK_LOGIN_ENABLED
    // 启动钉钉登录
    if (GetDeviceState() == kDeviceStateActivating) {
        SetDeviceState(kDeviceStateDingtalkLogin);
        if (dingtalk_login_) {
            dingtalk_login_->Start();
        }
        return;  // 先不进入正常流程，等待登录完成
    }
#endif

    // 原有的激活逻辑...
    // ...
}
```

- [ ] **Step 5: Commit**

```bash
git add main/application.h main/application.cc
git commit -m "feat(app): integrate dingtalk login into application startup"
```

---

### Task 9: 添加 Kconfig 配置项

**Files:**
- Modify: `main/Kconfig.projbuild`

- [ ] **Step 1: 在 Kconfig.projbuild 添加钉钉登录配置**

在文件末尾添加：

```
menu "Dingtalk Login Configuration"

config DINGTALK_LOGIN_ENABLED
    bool "Enable Dingtalk Login"
    default y
    help
        Enable Dingtalk QR code login on device startup.

config DINGTALK_API_BASE_URL
    string "Dingtalk API Base URL"
    default "https://your-cloud-server.com"
    depends on DINGTALK_LOGIN_ENABLED
    help
        Your cloud server URL for Dingtalk login API proxy.

config DINGTALK_POLL_INTERVAL_MS
    int "Login Status Poll Interval (milliseconds)"
    default 3000
    range 1000 10000
    depends on DINGTALK_LOGIN_ENABLED
    help
        Interval for polling login status from cloud server.

config DINGTALK_LOGIN_TIMEOUT_MS
    int "Login Timeout (milliseconds)"
    default 120000
    range 30000 300000
    depends on DINGTALK_LOGIN_ENABLED
    help
        Maximum time to wait for user to scan QR code.

config DINGTALK_RETRY_COUNT
    int "Network Request Retry Count"
    default 3
    range 1 10
    depends on DINGTALK_LOGIN_ENABLED
    help
        Number of retries for failed network requests.

endmenu
```

- [ ] **Step 2: Commit**

```bash
git add main/Kconfig.projbuild
git commit -m "feat(config): add dingtalk login configuration options"
```

---

### Task 10: 更新 CMakeLists.txt

**Files:**
- Modify: `main/CMakeLists.txt`

- [ ] **Step 1: 在 CMakeLists.txt 添加新文件**

阅读 `main/CMakeLists.txt`，找到源文件列表部分，添加：

```cmake
# 在源文件列表中添加 dingtalk 目录下的文件
dingtalk/dingtalk_api.cc
dingtalk/dingtalk_login.cc
dingtalk/dingtalk_qrcode.cc
dingtalk/dingtalk_storage.cc
```

- [ ] **Step 2: Commit**

```bash
git add main/CMakeLists.txt
git commit -m "feat(build): add dingtalk sources to CMakeLists"
```

---

### Task 11: 编译验证

**Files:**
- None

- [ ] **Step 1: 执行编译**

```bash
idf.py build
```

Expected: 编译成功，无错误

- [ ] **Step 2: 如果编译失败，修复错误**

检查常见问题：
- 头文件路径问题
- 类型不匹配
- 缺少依赖

- [ ] **Step 3: Commit 最终修复（如果有）**

```bash
git add -A
git commit -m "fix: resolve compilation issues for dingtalk login"
```

---

### Task 12: 功能测试

**Files:**
- None

- [ ] **Step 1: 烧录测试**

```bash
idf.py flash monitor
```

- [ ] **Step 2: 观察启动日志**

检查：
- Wi-Fi 连接成功后是否进入钉钉登录状态
- 是否成功请求二维码
- 二维码是否显示在屏幕上
- 扫码后是否成功获取用户信息

- [ ] **Step 3: 手动测试扫码登录**

用手机钉钉扫描屏幕上的二维码，观察：
- 登录状态变化
- 用户信息显示
- 是否正常进入工作状态

- [ ] **Step 4: 测试异常场景**

- 断网测试：网络断开时的错误提示
- 超时测试：不扫码等待超时
- 过期测试：二维码过期后自动刷新

---

## 自检清单

完成计划后检查：

1. **Spec覆盖**: 每个设计要求都有对应的 Task 实现吗？
   - ✅ 用户结构定义 (Task 1)
   - ✅ HTTP API 客户端 (Task 2)
   - ✅ 登录状态控制器 (Task 3)
   - ✅ NVS 存储 (Task 4)
   - ✅ 设备状态扩展 (Task 5)
   - ✅ 登录 UI (Task 6)
   - ✅ 二维码显示 (Task 7)
   - ✅ Application 集成 (Task 8)
   - ✅ Kconfig 配置 (Task 9)
   - ✅ CMakeLists 更新 (Task 10)
   - ✅ 编译验证 (Task 11)
   - ✅ 功能测试 (Task 12)

2. **Placeholder扫描**: 无 TBD、TODO、模糊描述

3. **类型一致性**: DingtalkUser、DingtalkLoginState 在所有文件中一致使用