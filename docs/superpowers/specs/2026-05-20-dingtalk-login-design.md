# 钉钉扫码登录功能设计文档

**日期**: 2026-05-20
**状态**: 待实现
**作者**: Claude (头脑风暴输出)

---

## 1. 功能概述

设备启动时通过 HTTP API 从云端获取钉钉登录二维码，显示在 LCD 屏幕上。用户用手机钉钉扫码登录后，设备轮询获取用户信息，显示在屏幕上，同时存储到本地 NVS 并上报云端。

### 核心特性

- 每次启动都需要重新扫码登录
- 企业内部应用场景（钉钉企业开发者账号）
- Wi-Fi 网络环境
- 中等尺寸 LCD 屏幕（1.54/2.4寸），可清晰显示二维码
- 用户信息用途：显示 + 存储 + 上报

---

## 2. 架构设计

### 2.1 技术方案：云端代理模式

设备不直接调用钉钉 API，通过云端服务代理：

```
ESP32 设备                云端服务              钉钉开放平台
    |                          |                        |
    |---请求二维码------------->|                        |
    |                          |---获取二维码------------>|
    |                          |<--返回二维码URL---------|
    |<--返回二维码图片----------|                        |
    |                          |                        |
    |   (用户手机扫码)          |<--扫码回调-------------|
    |                          |---查询用户信息---------->|
    |<--推送用户信息------------|<--返回用户信息----------|
```

**优势**：
- AppKey/AppSecret 等敏感信息只在云端，设备端安全
- 云端统一处理用户信息上报和业务对接
- 设备端代码简单，只需 HTTP 通信

### 2.2 模块划分

```
main/dingtalk/
├── dingtalk_login.h/cc       # 钉钉登录核心逻辑（控制器）
├── dingtalk_api.h/cc         # HTTP API 封装（调用云端服务）
├── dingtalk_qrcode.h/cc      # 二维码生成/显示组件
└── dingtalk_user.h           # 用户信息结构定义

main/display/
└── dingtalk_login_screen.h/cc # 登录界面 UI（扩展 LcdDisplay）
```

### 2.3 系统集成点

- **Application.cc**: 在 `kDeviceStateStarting` 状态后，插入登录状态
- **DeviceStateMachine**: 扩展状态枚举，添加登录相关状态
- **WifiBoard**: 利用现有网络能力发起 HTTP 请求
- **NVS**: 存储用户信息（利用现有 settings 模块）

---

## 3. 数据流设计

### 3.1 登录流程时序

```
设备启动
    │
    ▼
Wi-Fi 连接成功 (WifiBoard.NetworkEvent::Connected)
    │
    ▼
请求登录二维码 (HTTP GET /api/dingtalk/qrcode)
    │
    ▼
屏幕显示二维码 + 提示文字 "请使用钉钉扫码登录"
    │
    ▼
开始轮询登录状态 (HTTP GET /api/dingtalk/status?sessionId=xxx)
    │    每 3 秒轮询一次
    │    超时时间：120 秒
    │
    ├──► 状态: waiting → 继续轮询
    │
    ├──► 状态: expired → 刷新二维码，重新显示
    │
    ├──► 状态: success → 获取用户信息
    │         │
    │         ▼
    │    请求用户信息 (HTTP GET /api/dingtalk/user?sessionId=xxx)
    │         │
    │         ▼
    │    屏幕显示用户信息（姓名 + 头像）
    │         │
    │         ▼
    │    存储用户信息到 NVS
    │         │
    │         ▼
    │    上报用户信息到云端
    │         │
    │         ▼
    │    进入正常工作状态
    │
    └──► 状态: timeout → 显示登录失败提示，允许重试
```

### 3.2 API 接口约定（需与云端对齐）

| 接口 | 方法 | 功能 | 返回 |
|------|------|------|------|
| `/api/dingtalk/qrcode` | GET | 获取登录二维码 | `{sessionId, qrCodeUrl, expiresIn}` |
| `/api/dingtalk/status` | GET | 查询登录状态 | `{status: "waiting"/"expired"/"success"}` |
| `/api/dingtalk/user` | GET | 获取用户信息 | `{userId, name, avatarUrl, department}` |

### 3.3 设备状态扩展

在 `device_state_machine.h` 中添加：

```cpp
enum DeviceState {
    ...
    kDeviceStateDingtalkLogin,    // 钉钉登录中（显示二维码）
    kDeviceStateDingtalkSuccess,  // 登录成功（显示用户信息）
    ...
};
```

---

## 4. 核心组件详细设计

### 4.1 DingtalkLogin 类（核心控制器）

**职责**：协调登录流程，管理状态转换

```cpp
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

class DingtalkLogin {
public:
    DingtalkLogin();

    // 启动登录流程（Wi-Fi 连接成功后调用）
    void Start();

    // 停止登录流程（成功或超时后调用）
    void Stop();

    // 获取当前登录状态
    DingtalkLoginState GetState() const;

    // 获取已登录的用户信息
    const DingtalkUser& GetUser() const;

    // 设置状态变化回调
    void SetStateCallback(std::function<void(DingtalkLoginState)> callback);

private:
    // 请求二维码
    void RequestQrCode();

    // 显示二维码
    void ShowQrCode(const std::string& qrCodeUrl);

    // 轮询登录状态
    void StartPolling();
    void StopPolling();
    static void PollTimerCallback(void* arg);

    // 处理登录成功
    void OnLoginSuccess();

    // 处理二维码过期
    void OnQrCodeExpired();

    // 处理登录超时
    void OnTimeout();

    DingtalkLoginState state_;
    DingtalkUser user_;
    std::string session_id_;
    esp_timer_handle_t poll_timer_;
    int poll_count_;
    int max_poll_count_;  // 120秒 / 3秒 = 40次
    std::function<void(DingtalkLoginState)> state_callback_;
};
```

### 4.2 DingtalkApi 类（HTTP 客户端）

**职责**：封装云端 API 调用

```cpp
class DingtalkApi {
public:
    DingtalkApi(const std::string& base_url);

    // 获取登录二维码
    struct QrCodeResponse {
        std::string session_id;
        std::string qr_code_url;
        int expires_in;  // 秒
    };
    bool GetQrCode(QrCodeResponse& response);

    // 查询登录状态
    struct StatusResponse {
        std::string status;  // "waiting", "expired", "success"
    };
    bool GetStatus(const std::string& session_id, StatusResponse& response);

    // 获取用户信息
    struct UserResponse {
        std::string user_id;
        std::string name;
        std::string avatar_url;
        std::string department;
    };
    bool GetUser(const std::string& session_id, UserResponse& response);

    // 上报用户信息（登录成功后）
    bool ReportUser(const DingtalkUser& user);

private:
    std::string base_url_;
    esp_http_client_handle_t http_client_;

    bool DoGetRequest(const std::string& path, std::string& response);
    bool ParseJsonResponse(const std::string& json, cJSON*& root);
};
```

### 4.3 DingtalkUser 结构体

**职责**：用户信息数据结构

```cpp
struct DingtalkUser {
    std::string user_id;      // 钉钉用户 ID
    std::string name;         // 用户姓名
    std::string avatar_url;   // 头像 URL
    std::string department;   // 部门名称
    int64_t login_time;       // 登录时间戳（Unix 时间）
};
```

### 4.4 DingtalkQrCode 类（二维码显示）

**职责**：处理二维码图片下载和显示

```cpp
class DingtalkQrCode {
public:
    // 从 URL 下载二维码图片并显示
    // 返回 LVGL 图片对象
    static lv_obj_t* DownloadAndCreateWidget(lv_obj_t* parent, const std::string& url);

    // 下载图片到内存
    static bool DownloadImage(const std::string& url, std::vector<uint8_t>& image_data);

    // 创建二维码显示控件
    static lv_obj_t* CreateWidget(lv_obj_t* parent, const std::vector<uint8_t>& image_data);
};
```

---

## 5. UI 显示设计

### 5.1 登录界面布局

适配中等尺寸 LCD（约 240x320）：

```
┌─────────────────────────────┐
│       钉钉登录              │  ← 标题栏
├─────────────────────────────┤
│                             │
│    ┌─────────────────┐      │
│    │                 │      │
│    │    [二维码]     │      │  ← 二维码区域 (约 150x150)
│    │                 │      │
│    └─────────────────┘      │
│                             │
│  请使用钉钉扫描二维码登录    │  ← 提示文字
│                             │
├─────────────────────────────┤
│     状态: 等待扫码...       │  ← 状态提示
└─────────────────────────────┘
```

### 5.2 登录成功界面

```
┌─────────────────────────────┐
│       登录成功              │  ← 标题栏
├─────────────────────────────┤
│                             │
│    ┌─────────────────┐      │
│    │   [用户头像]    │      │  ← 头像区域 (约 80x80)
│    └─────────────────┘      │
│                             │
│        张三                 │  ← 用户姓名
│        技术部               │  ← 部门
│                             │
├─────────────────────────────┤
│     正在同步数据...         │  ← 状态提示
└─────────────────────────────┘
```

### 5.3 Display 扩展方法

在 `LcdDisplay` 或新建 `DingtalkLoginScreen` 中添加：

```cpp
// 显示登录二维码
void ShowDingtalkQrCode(const std::string& qr_code_url, const std::string& status_text);

// 更新登录状态文字
void UpdateDingtalkStatus(const std::string& status_text);

// 显示登录成功用户信息
void ShowDingtalkUser(const DingtalkUser& user, const std::string& status_text);

// 显示登录错误
void ShowDingtalkError(const std::string& error_message);

// 清除登录界面，进入正常工作模式
void ClearDingtalkScreen();
```

---

## 6. 错误处理设计

### 6.1 错误场景处理

| 错误场景 | 处理策略 | 用户提示 |
|---------|---------|---------|
| 网络请求失败 | 自动重试 3 次，间隔 5 秒 | "网络连接失败，正在重试..." |
| 二维码下载失败 | 显示错误，5 秒后自动重试 | "二维码加载失败" |
| 二维码过期 | 自动刷新二维码 | "二维码已更新，请重新扫描" |
| 登录超时 (120秒) | 显示超时提示，提供重试选项 | "登录超时，请重新扫描" |
| 用户信息获取失败 | 显示错误，允许重试 | "信息获取失败，请重试" |
| 用户信息上报失败 | 本地存储成功后继续，后台静默重试上报 | 不影响用户，继续进入正常状态 |

### 6.2 NVS 存储设计

利用现有 Settings 模块存储用户信息：

```cpp
// 存储键名
#define NVS_KEY_DINGTALK_USER_ID      "dingtalk_uid"
#define NVS_KEY_DINGTALK_USER_NAME    "dingtalk_name"
#define NVS_KEY_DINGTALK_USER_AVATAR  "dingtalk_avatar"
#define NVS_KEY_DINGTALK_USER_DEPT    "dingtalk_dept"
#define NVS_KEY_DINGTALK_LOGIN_TIME   "dingtalk_login_ts"

// 存储接口
void SaveUserToNvs(const DingtalkUser& user);
bool LoadUserFromNvs(DingtalkUser& user);
void ClearUserFromNvs();
```

---

## 7. 系统集成设计

### 7.1 Application 启动流程修改

原流程：
```
kDeviceStateStarting → kDeviceStateActivating → kDeviceStateIdle
```

新流程：
```
kDeviceStateStarting → [Wi-Fi连接] → kDeviceStateDingtalkLogin → kDeviceStateDingtalkSuccess → kDeviceStateIdle
```

### 7.2 关键修改点

| 文件 | 修改内容 |
|------|---------|
| `application.h` | 添加 `DingtalkLogin* dingtalk_login_` 成员 |
| `application.cc` | 处理 `kDeviceStateDingtalkLogin` 和 `kDeviceStateDingtalkSuccess` 状态 |
| `device_state_machine.h` | 扩展状态枚举 |
| `WifiBoard` | 在 `NetworkEvent::Connected` 回调中触发钉钉登录 |

### 7.3 启动流程代码示例

```cpp
// application.cc

void Application::OnNetworkConnected() {
    if (device_state_ == kDeviceStateActivating) {
        SetDeviceState(kDeviceStateDingtalkLogin);
        dingtalk_login_->Start();
    }
}

void Application::OnDingtalkStateChanged(DingtalkLoginState state) {
    switch (state) {
        case DingtalkLoginState::Success:
            SetDeviceState(kDeviceStateDingtalkSuccess);
            display_->ShowDingtalkUser(dingtalk_login_->GetUser(), "正在同步数据...");
            // 3 秒后进入正常状态
            esp_timer_start_once(transition_timer_, 3000000);
            break;
        case DingtalkLoginState::Timeout:
            display_->ShowDingtalkError("登录超时，请重新扫描");
            dingtalk_login_->Start();  // 自动重新开始
            break;
        case DingtalkLoginState::Failed:
            display_->ShowDingtalkError("登录失败，请重试");
            break;
        default:
            break;
    }
}
```

---

## 8. 配置项设计

### 8.1 Kconfig.projbuild 新增配置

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
    help
        Your cloud server URL for Dingtalk login API proxy.

config DINGTALK_POLL_INTERVAL_MS
    int "Login Status Poll Interval (milliseconds)"
    default 3000
    range 1000 10000
    help
        Interval for polling login status from cloud server.

config DINGTALK_LOGIN_TIMEOUT_MS
    int "Login Timeout (milliseconds)"
    default 120000
    range 30000 300000
    help
        Maximum time to wait for user to scan QR code.

config DINGTALK_RETRY_COUNT
    int "Network Request Retry Count"
    default 3
    range 1 10
    help
        Number of retries for failed network requests.

endmenu
```

---

## 9. 测试策略

### 9.1 测试类型

| 测试类型 | 测试内容 | 方法 |
|---------|---------|------|
| **单元测试** | DingtalkApi HTTP 请求逻辑 | 模拟云端响应 |
| **单元测试** | DingtalkLogin 状态转换逻辑 | 状态机测试 |
| **集成测试** | 完整登录流程 | 真实云端环境 |
| **边界测试** | 网络断开、二维码过期、超时 | 模拟异常场景 |
| **UI 测试** | 二维码显示清晰度 | 手机实际扫描测试 |

### 9.2 测试命令（串口调试）

```cpp
// 提供测试命令
// "dingtalk_start" - 手动触发登录流程
// "dingtalk_status" - 查询当前登录状态
// "dingtalk_mock" - 模拟登录成功（用于 UI 测试）
// "dingtalk_clear" - 清除存储的用户信息
```

---

## 10. 依赖项

| 依赖 | 用途 | 状态 |
|------|------|------|
| `esp_http_client` | HTTP 请求 | ESP-IDF 内置，已有 |
| `LVGL` | UI 显示 | 项目已有 |
| `cJSON` | JSON 解析 | 项目已有 |
| `esp_timer` | 定时器 | ESP-IDF 内置，已有 |
| `nvs_flash` | 本地存储 | 项目已有 |

无需新增外部依赖。

---

## 11. 实现优先级

1. **P0 - 核心**: DingtalkApi（HTTP 客户端）、DingtalkLogin（状态控制器）
2. **P0 - 核心**: 设备状态扩展、Application 集成
3. **P1 - 显示**: 二维码下载和显示、登录界面 UI
4. **P2 - 存储**: NVS 存储逻辑
5. **P3 - 配置**: Kconfig 配置项

---

## 12. 待确认事项

在实现前需与云端服务确认：

1. API 接口的具体路径和参数格式
2. 二维码返回格式：是图片 URL 还是二维码内容字符串
3. 用户头像格式：URL 还是 base64
4. 上报用户信息的接口和时机

---

## 附录：参考资料

- 钉钉开放平台文档：https://open.dingtalk.com/document/orgapp
- ESP-IDF HTTP Client：https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/protocols/esp_http_client.html
- LVGL 图片显示：https://docs.lvgl.io/master/widgets/image.html