# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

小智AI语音聊天机器人是一个基于ESP32的嵌入式AI助手项目，支持语音唤醒、流式ASR+LLM+TTS交互、MCP协议设备控制等功能。项目支持70+种开源硬件开发板，使用ESP-IDF 5.4+开发。

## 常用命令

### 构建与烧录

```bash
# 设置目标芯片 (首次或更换芯片时)
idf.py set-target esp32s3   # ESP32-S3
idf.py set-target esp32c3   # ESP32-C3
idf.py set-target esp32p4   # ESP32-P4

# 配置开发板类型
idf.py menuconfig
# 在菜单中导航: Xiaozhi Assistant -> Board Type

# 清理并重新构建
idf.py fullclean && idf.py build

# 烧录并监控
idf.py flash monitor

# 仅构建
idf.py build
```

### 使用 release.py 自动编译

```bash
# 列出所有支持的开发板
python scripts/release.py --list-boards

# 编译指定开发板
python scripts/release.py <board-directory-name>
# 例如: python scripts/release.py bread-compact-wifi
```

### 代码格式化

```bash
# 格式化单个文件
clang-format -i path/to/file.cc

# 格式化整个项目
find main -iname "*.h" -o -iname "*.cc" | xargs clang-format -i

# 检查格式是否符合规范 (不修改文件)
clang-format --dry-run -Werror path/to/file.cc
```

## 核心架构

### 入口与主循环

- `main/main.cc`: 应用入口，初始化NVS并启动Application
- `main/application.h`: 核心Application类，管理设备状态、事件循环、音频服务

### 板级架构 (Board System)

所有开发板实现位于 `main/boards/` 目录，采用工厂模式:

- `Board` (`boards/common/board.h`): 基类，定义硬件抽象接口
- `WifiBoard` (`boards/common/wifi_board.h`): Wi-Fi连接开发板
- `Ml307Board` (`boards/common/ml307_board.h`): 4G模块开发板
- `DualNetworkBoard` (`boards/common/dual_network_board.h`): 双网络切换开发板

开发板通过 `DECLARE_BOARD(ClassName)` 宏注册，系统通过 `Board::GetInstance()` 获取实例。

### 核心组件目录

```
main/
├── audio/           # 音频服务、编解码器、唤醒词、音频处理器
│   ├── codecs/      # ES8311, ES8388 等音频编解码器
│   ├── processors/  # AEC音频处理器
│   └── wake_words/  # 离线唤醒词实现
├── boards/          # 70+种开发板实现
│   └── common/      # 公共组件 (电源管理、背光、按钮等)
├── display/         # 显示驱动 (LCD, OLED, LVGL)
├── protocols/       # 通信协议 (MQTT, WebSocket)
├── led/             # LED控制
├── application.cc   # 主应用逻辑
├── mcp_server.cc    # MCP协议服务器实现
└── ota.cc           # OTA升级
```

### 设备状态机

`DeviceStateMachine` (`device_state_machine.h`) 管理设备状态转换:
- `kDeviceStateStarting` -> `kDeviceStateActivating` -> `kDeviceStateIdle` -> `kDeviceStateListening` -> `kDeviceStateSpeaking`

### MCP协议

MCP (Model Context Protocol) 用于设备控制，参见:
- `docs/mcp-protocol.md`: 协议交互流程
- `docs/mcp-usage.md`: IoT控制使用方法

## 添加新开发板

详见 `docs/custom-board.md`，主要步骤:

1. 在 `main/boards/` 创建目录，命名格式: `[品牌]-[型号]`
2. 创建必要文件:
   - `config.h`: 硬件引脚配置
   - `config.json`: 编译配置 (target, sdkconfig_append)
   - `xxx_board.cc`: 板级初始化代码，继承 WifiBoard/Ml307Board
   - `README.md`: 说明文档
3. 在 `main/Kconfig.projbuild` 添加 `config BOARD_TYPE_xxx` 选项
4. 在 `main/CMakeLists.txt` 添加对应的 elseif 分支
5. 使用 `python scripts/release.py <board-name>` 编译

## 分区表

项目使用v2分区表 (`partitions/v2/`), 根据Flash大小选择:
- `4m.csv`: 4MB Flash
- `8m.csv`: 8MB Flash
- `16m.csv`: 16MB Flash
- `32m.csv`: 32MB Flash

v1分区表已弃用，无法OTA从v1升级到v2。

## 语言支持

项目支持多语言 (`main/assets/locales/`), 通过 `idf.py menuconfig` 配置:
- `CONFIG_LANGUAGE_ZH_CN`: 简体中文
- `CONFIG_LANGUAGE_EN_US`: 英语
- `CONFIG_LANGUAGE_JA_JP`: 日语
- 等其他语言...

## 代码风格

项目使用Google C++风格，通过 `.clang-format` 配置:
- 4空格缩进
- 行宽100字符
- Attach风格大括号

提交前必须运行 `clang-format` 格式化代码。

## 资源管理

- 声音文件: `main/assets/locales/<lang>/*.ogg` (OPUS编码)
- 字体/表情: 通过 `scripts/build_default_assets.py` 构建
- 自定义资源生成器: https://github.com/78/xiaozhi-assets-generator

## 烧录说明
1、设置开发版型号：idf.py set-target ESP32-S3
2、编译程序：idf.py build
3、清除旧固件：idf.py erase_flash
4、烧录新固件：idf.py build flash monitor