// main/dingtalk/dingtalk_api.h
#ifndef DINGTALK_API_H
#define DINGTALK_API_H

#include <string>
#include <memory>
#include "dingtalk_user.h"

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