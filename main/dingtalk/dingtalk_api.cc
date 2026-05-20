// main/dingtalk/dingtalk_api.cc
#include "dingtalk_api.h"
#include "board.h"
#include <cJSON.h>
#include <esp_log.h>

#define TAG "DingtalkApi"

DingtalkApi::DingtalkApi(const std::string& base_url)
    : base_url_(base_url), retry_count_(3) {
}

DingtalkApi::~DingtalkApi() {
}

bool DingtalkApi::GetQrCode(QrCodeResponse& response) {
    std::string json_response;
    if (!DoGetRequest("/api/dingtalk/qrcode", json_response)) {
        ESP_LOGE(TAG, "Failed to get QR code");
        return false;
    }

    if (!ParseQrCodeResponse(json_response, response)) {
        ESP_LOGE(TAG, "Failed to parse QR code response: %s", json_response.c_str());
        return false;
    }

    ESP_LOGI(TAG, "QR code obtained, session_id: %s, expires_in: %d",
             response.session_id.c_str(), response.expires_in);
    return true;
}

bool DingtalkApi::GetStatus(const std::string& session_id, StatusResponse& response) {
    std::string path = "/api/dingtalk/status?session_id=" + session_id;
    std::string json_response;

    if (!DoGetRequest(path, json_response)) {
        ESP_LOGE(TAG, "Failed to get status for session: %s", session_id.c_str());
        return false;
    }

    if (!ParseStatusResponse(json_response, response)) {
        ESP_LOGE(TAG, "Failed to parse status response: %s", json_response.c_str());
        return false;
    }

    return true;
}

bool DingtalkApi::GetUser(const std::string& session_id, UserResponse& response) {
    std::string path = "/api/dingtalk/user?session_id=" + session_id;
    std::string json_response;

    if (!DoGetRequest(path, json_response)) {
        ESP_LOGE(TAG, "Failed to get user for session: %s", session_id.c_str());
        return false;
    }

    if (!ParseUserResponse(json_response, response)) {
        ESP_LOGE(TAG, "Failed to parse user response: %s", json_response.c_str());
        return false;
    }

    ESP_LOGI(TAG, "User obtained, user_id: %s, name: %s",
             response.user_id.c_str(), response.name.c_str());
    return true;
}

bool DingtalkApi::ReportUser(const DingtalkUser& user) {
    // 构建 JSON 请求体
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "user_id", user.user_id.c_str());
    cJSON_AddStringToObject(root, "name", user.name.c_str());
    cJSON_AddStringToObject(root, "avatar_url", user.avatar_url.c_str());
    cJSON_AddStringToObject(root, "department", user.department.c_str());
    cJSON_AddNumberToObject(root, "login_time", user.login_time);

    char* json_str = cJSON_PrintUnformatted(root);
    std::string body(json_str);
    cJSON_free(json_str);
    cJSON_Delete(root);

    std::string json_response;
    if (!DoPostRequest("/api/dingtalk/report", body, json_response)) {
        ESP_LOGE(TAG, "Failed to report user: %s", user.user_id.c_str());
        return false;
    }

    ESP_LOGI(TAG, "User reported successfully: %s", user.user_id.c_str());
    return true;
}

bool DingtalkApi::DoGetRequest(const std::string& path, std::string& response) {
    auto& board = Board::GetInstance();
    auto network = board.GetNetwork();
    if (network == nullptr) {
        ESP_LOGE(TAG, "Network not available");
        return false;
    }

    std::string url = base_url_ + path;

    for (int i = 0; i < retry_count_; ++i) {
        auto http = network->CreateHttp(0);
        if (http == nullptr) {
            ESP_LOGE(TAG, "Failed to create HTTP client");
            return false;
        }

        http->SetTimeout(10000);  // 10 seconds timeout
        http->SetHeader("Content-Type", "application/json");
        http->SetHeader("Accept", "application/json");

        if (!http->Open("GET", url)) {
            int error = http->GetLastError();
            ESP_LOGW(TAG, "HTTP GET failed (attempt %d/%d), error: 0x%x",
                     i + 1, retry_count_, error);
            continue;
        }

        int status_code = http->GetStatusCode();
        if (status_code != 200) {
            ESP_LOGW(TAG, "HTTP GET returned status %d (attempt %d/%d)",
                     status_code, i + 1, retry_count_);
            http->Close();
            continue;
        }

        response = http->ReadAll();
        http->Close();

        if (response.empty()) {
            ESP_LOGW(TAG, "Empty response received (attempt %d/%d)", i + 1, retry_count_);
            continue;
        }

        return true;
    }

    ESP_LOGE(TAG, "HTTP GET request failed after %d retries", retry_count_);
    return false;
}

bool DingtalkApi::DoPostRequest(const std::string& path, const std::string& body, std::string& response) {
    auto& board = Board::GetInstance();
    auto network = board.GetNetwork();
    if (network == nullptr) {
        ESP_LOGE(TAG, "Network not available");
        return false;
    }

    std::string url = base_url_ + path;

    for (int i = 0; i < retry_count_; ++i) {
        auto http = network->CreateHttp(0);
        if (http == nullptr) {
            ESP_LOGE(TAG, "Failed to create HTTP client");
            return false;
        }

        http->SetTimeout(10000);  // 10 seconds timeout
        http->SetHeader("Content-Type", "application/json");
        http->SetHeader("Accept", "application/json");
        http->SetContent(std::string(body));

        if (!http->Open("POST", url)) {
            int error = http->GetLastError();
            ESP_LOGW(TAG, "HTTP POST failed (attempt %d/%d), error: 0x%x",
                     i + 1, retry_count_, error);
            continue;
        }

        int status_code = http->GetStatusCode();
        if (status_code != 200 && status_code != 201) {
            ESP_LOGW(TAG, "HTTP POST returned status %d (attempt %d/%d)",
                     status_code, i + 1, retry_count_);
            http->Close();
            continue;
        }

        response = http->ReadAll();
        http->Close();

        return true;
    }

    ESP_LOGE(TAG, "HTTP POST request failed after %d retries", retry_count_);
    return false;
}

bool DingtalkApi::ParseQrCodeResponse(const std::string& json, QrCodeResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) {
        ESP_LOGE(TAG, "Failed to parse JSON: null root");
        return false;
    }

    cJSON* session_id = cJSON_GetObjectItem(root, "session_id");
    cJSON* qr_code_url = cJSON_GetObjectItem(root, "qr_code_url");
    cJSON* expires_in = cJSON_GetObjectItem(root, "expires_in");

    bool success = false;
    if (cJSON_IsString(session_id) && cJSON_IsString(qr_code_url) && cJSON_IsNumber(expires_in)) {
        response.session_id = session_id->valuestring;
        response.qr_code_url = qr_code_url->valuestring;
        response.expires_in = expires_in->valueint;
        success = true;
    } else {
        ESP_LOGE(TAG, "Invalid QR code response format");
    }

    cJSON_Delete(root);
    return success;
}

bool DingtalkApi::ParseStatusResponse(const std::string& json, StatusResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) {
        ESP_LOGE(TAG, "Failed to parse JSON: null root");
        return false;
    }

    cJSON* status = cJSON_GetObjectItem(root, "status");

    bool success = false;
    if (cJSON_IsString(status)) {
        response.status = status->valuestring;
        success = true;
    } else {
        ESP_LOGE(TAG, "Invalid status response format");
    }

    cJSON_Delete(root);
    return success;
}

bool DingtalkApi::ParseUserResponse(const std::string& json, UserResponse& response) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) {
        ESP_LOGE(TAG, "Failed to parse JSON: null root");
        return false;
    }

    cJSON* user_id = cJSON_GetObjectItem(root, "user_id");
    cJSON* name = cJSON_GetObjectItem(root, "name");
    cJSON* avatar_url = cJSON_GetObjectItem(root, "avatar_url");
    cJSON* department = cJSON_GetObjectItem(root, "department");

    bool success = false;
    if (cJSON_IsString(user_id) && cJSON_IsString(name)) {
        response.user_id = user_id->valuestring;
        response.name = name->valuestring;

        // avatar_url 和 department 是可选字段
        if (cJSON_IsString(avatar_url)) {
            response.avatar_url = avatar_url->valuestring;
        }
        if (cJSON_IsString(department)) {
            response.department = department->valuestring;
        }

        success = true;
    } else {
        ESP_LOGE(TAG, "Invalid user response format");
    }

    cJSON_Delete(root);
    return success;
}