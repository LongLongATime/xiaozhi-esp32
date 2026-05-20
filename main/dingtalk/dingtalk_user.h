// main/dingtalk/dingtalk_user.h
#ifndef DINGTALK_USER_H
#define DINGTALK_USER_H

#include <string>
#include <cstdint>

// 登录状态枚举
enum class DingtalkLoginState {
    kIdle,           // 空闲
    kRequestingQr,   // 正在请求二维码
    kShowingQr,      // 显示二维码，等待扫码
    kPolling,        // 轮询登录状态
    kFetchingUser,   // 正在获取用户信息
    kSuccess,        // 登录成功
    kExpired,        // 二维码过期
    kTimeout,        // 登录超时
    kFailed,         // 登录失败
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