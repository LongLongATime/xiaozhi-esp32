# 自定义服务器配置指南

本文档介绍如何修改小智AI连接的远程服务端地址，实现与自建服务器的对接。

## 配置机制概述

小智AI的服务端地址采用**动态配置**机制：

1. 设备启动时访问 **OTA URL** 检查版本更新
2. OTA 服务器返回包含 `mqtt` 或 `websocket` 配置的 JSON
3. 设备将配置存储到 **NVS (Non-Volatile Storage)** 中
4. 后续连接时从 NVS 读取配置连接服务器

```
┌─────────────┐    HTTP POST     ┌─────────────┐
│   设备      │ ──────────────► │  OTA 服务器  │
│             │                  │             │
│  1. 启动    │   JSON 配置      │  返回配置   │
│  2. 存储    │ ◄────────────── │             │
│  3. 连接    │                  └─────────────┘
└─────────────┘
      │
      │ MQTT/WebSocket
      ▼
┌─────────────┐
│ AI 服务器   │
└─────────────┘
```

## 方法一：修改编译时默认 OTA URL

通过 `menuconfig` 修改默认 OTA 服务器地址：

```bash
idf.py menuconfig
# 导航到: Xiaozhi Assistant -> Default OTA URL
# 修改默认值: https://api.tenclass.net/xiaozhi/ota/
```

或直接修改 `main/Kconfig.projbuild` 第5行：

```kconfig
config OTA_URL
    string "Default OTA URL"
    default "https://your-server.com/xiaozhi/ota/"
```

修改后重新编译固件：

```bash
idf.py build
idf.py flash
```

## 方法二：通过 NVS 直接写入配置

如果需要在设备运行时动态修改配置，可以通过代码直接写入 NVS：

### MQTT 协议配置

```cpp
Settings settings("mqtt", true);
settings.SetString("endpoint", "mqtt.your-server.com:1883");
settings.SetString("client_id", "your-client-id");
settings.SetString("username", "your-username");
settings.SetString("password", "your-password");
settings.SetString("publish_topic", "xiaozhi/audio/in");
settings.SetInt("keepalive", 240);
```

### WebSocket 协议配置

```cpp
Settings settings("websocket", true);
settings.SetString("endpoint", "wss://your-server.com/websocket");
settings.SetString("client_id", "your-client-id");
```

### OTA URL 配置

```cpp
Settings settings("wifi", true);
settings.SetString("ota_url", "https://your-server.com/xiaozhi/ota/");
```

## 方法三：自建 OTA 服务器

### OTA 服务器接口规范

设备向 OTA URL 发送 POST 请求，请求体包含设备信息 JSON：

```json
{
  "device_id": "AA:BB:CC:DD:EE:FF",
  "client_id": "uuid-string",
  "board_type": "bread-compact-wifi",
  "version": "2.2.4",
  "language": "zh-CN"
}
```

服务器应返回以下格式的 JSON：

```json
{
  "mqtt": {
    "endpoint": "mqtt.your-server.com:1883",
    "client_id": "device-xxx",
    "username": "user",
    "password": "pass",
    "publish_topic": "xiaozhi/audio/in",
    "subscribe_topic": "xiaozhi/audio/out",
    "keepalive": 240
  },
  "websocket": {
    "endpoint": "wss://your-server.com/websocket",
    "client_id": "device-xxx"
  },
  "server_time": {
    "timestamp": 1700000000000,
    "timezone_offset": 480
  },
  "firmware": {
    "version": "2.2.5",
    "url": "https://your-server.com/firmware.bin",
    "force": 0
  },
  "activation": {
    "message": "请访问 xiaozhi.me 激活设备",
    "code": "ABCD1234",
    "timeout_ms": 300000
  }
}
```

### 配置字段说明

| 字段 | 必填 | 说明 |
|------|------|------|
| `mqtt.endpoint` | 是 | MQTT 服务器地址，格式：`host:port` |
| `mqtt.client_id` | 是 | MQTT 客户端标识 |
| `mqtt.username` | 否 | MQTT 认证用户名 |
| `mqtt.password` | 否 | MQTT 认证密码 |
| `mqtt.publish_topic` | 是 | 音频数据发布主题 |
| `mqtt.subscribe_topic` | 否 | 接收数据订阅主题 |
| `mqtt.keepalive` | 否 | 心跳间隔(秒)，默认 240 |
| `websocket.endpoint` | 是 | WebSocket 服务器地址 |
| `websocket.client_id` | 是 | WebSocket 客户端标识 |
| `firmware.version` | 否 | 最新固件版本号 |
| `firmware.url` | 否 | 固件下载地址 |
| `firmware.force` | 否 | 强制升级标志，1=强制升级 |
| `server_time.timestamp` | 否 | 服务器时间戳(毫秒) |
| `server_time.timezone_offset` | 否 | 时区偏移(分钟) |
| `activation.code` | 否 | 激活码，设备未激活时显示 |
| `activation.message` | 否 | 激活提示信息 |
| `activation.timeout_ms` | 否 | 激活超时时间(毫秒) |

### 仅使用 MQTT 或 WebSocket

设备支持两种通信协议，可以选择其一：

- **MQTT + UDP**: 音频数据通过 MQTT 发布，实时音频通过 UDP 传输
- **WebSocket**: 所有数据通过单个 WebSocket 连接传输

返回的 JSON 中只需要包含 `mqtt` 或 `websocket` 其中一个配置节即可。

## 关键源码位置

| 文件路径 | 功能 |
|----------|------|
| `main/Kconfig.projbuild:3-7` | OTA URL 编译配置定义 |
| `main/ota.cc:46-53` | OTA URL 获取逻辑，优先从 NVS 读取 |
| `main/ota.cc:146-186` | 解析 OTA 响应，存储 mqtt/websocket 配置 |
| `main/protocols/mqtt_protocol.cc:65-72` | MQTT 协议从 NVS 读取 endpoint 等配置 |
| `main/protocols/websocket_protocol.cc` | WebSocket 协议实现 |
| `main/settings.h` / `settings.cc` | NVS 配置存储接口封装 |

## 相关开源服务器项目

小智AI社区已有多个开源服务器实现可供参考：

| 项目 | 语言 | 地址 |
|------|------|------|
| xiaozhi-esp32-server | Python | https://github.com/xinnan-tech/xiaozhi-esp32-server |
| xiaozhi-esp32-server-java | Java | https://github.com/joey-zhou/xiaozhi-esp32-server-java |
| xiaozhi-server-go | Golang | https://github.com/AnimeAIChat/xiaozhi-server-go |
| hackers365/xiaozhi-esp32-server-golang | Golang | https://github.com/hackers365/xiaozhi-esp32-server-golang |

## 推荐配置方案

### 个人自建服务器

1. 部署上述任意开源服务器项目
2. 修改固件 `CONFIG_OTA_URL` 指向自己的服务器
3. 编译并烧录自定义固件

### 多设备管理

1. 在 OTA URL 配置中使用设备类型区分：
   ```
   https://your-server.com/ota/{board_type}
   ```
2. OTA 服务器根据设备类型返回不同配置
3. 支持固件版本管理和强制升级

### 临时测试

直接在设备上修改 NVS 配置（无需重新编译）：

```cpp
// 在 application.cc 的 Initialize() 中临时添加
Settings settings("mqtt", true);
settings.SetString("endpoint", "192.168.1.100:1883");
```

## 注意事项

1. **配置持久化**: NVS 配置写入后会永久保存，除非手动清除或 OTA 更新覆盖
2. **OTA 优先级**: 每次 OTA 检查都会更新 NVS 配置，覆盖之前的设置
3. **协议兼容**: 自建服务器需要实现小智AI的通信协议，详见 `docs/websocket.md` 和 `docs/mqtt-udp.md`
4. **安全考虑**: 建议在生产环境使用 TLS (MQTT over SSL / WSS) 加密通信