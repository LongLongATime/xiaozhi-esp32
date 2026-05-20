// main/dingtalk/dingtalk_storage.h
#ifndef DINGTALK_STORAGE_H
#define DINGTALK_STORAGE_H

#include "dingtalk_user.h"

// 钉钉用户信息 NVS 存储模块
class DingtalkStorage {
public:
    // 存储用户信息到 NVS
    static bool SaveUser(const DingtalkUser& user);

    // 从 NVS 加载用户信息
    static bool LoadUser(DingtalkUser& user);

    // 清除 NVS 中的用户信息
    static void ClearUser();
};

#endif // DINGTALK_STORAGE_H