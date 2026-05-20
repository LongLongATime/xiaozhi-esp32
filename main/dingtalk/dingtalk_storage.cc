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

    ESP_LOGI(TAG, "User saved: %s (id: %s)", user.name.c_str(), user.user_id.c_str());
    return true;
}

bool DingtalkStorage::LoadUser(DingtalkUser& user) {
    Settings settings("dingtalk", false);

    user.user_id = settings.GetString("user_id");
    user.name = settings.GetString("name");
    user.avatar_url = settings.GetString("avatar_url");
    user.department = settings.GetString("department");
    user.login_time = settings.GetInt64("login_time", 0);

    // 如果 user_id 为空，说明没有存储的用户信息
    if (user.user_id.empty()) {
        ESP_LOGD(TAG, "No stored user found");
        return false;
    }

    ESP_LOGI(TAG, "User loaded: %s (id: %s)", user.name.c_str(), user.user_id.c_str());
    return true;
}

void DingtalkStorage::ClearUser() {
    Settings settings("dingtalk", true);
    settings.EraseAll();
    ESP_LOGI(TAG, "User data cleared");
}