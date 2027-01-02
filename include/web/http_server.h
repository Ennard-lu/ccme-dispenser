#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ccme::web {

enum class WebError {
    kBindFailed,
    kListenFailed,
    kRunning,
    kNotRunning,
};

struct ApiError {
    std::string code;
    std::string message;
    std::string hint;
};

using StatusCallback = std::function<std::string()>;

struct StartParams {
    double volume_ml{0.0};
    int stir_speed_rpm{200};
    double heat_temp_c{50.0};
    double dispense_volume_ml{10.0};
    bool dead_volume_enabled{false};
    double dead_volume_ml{0.0};
};

using StartCallback =
    std::function<std::expected<void, ApiError>(const StartParams& params)>;

struct CleanParams {
    double water_volume_ml{0.0};
    int stir_speed_rpm{200};
};

using CleanCallback =
    std::function<std::expected<void, ApiError>(const CleanParams& params)>;

struct ChatTurn {
    std::string role;     // "user" or "assistant"
    std::string content;
};

struct ChatParams {
    std::string message;
    std::vector<ChatTurn> history;
};

// Returns a JSON string with the assistant reply and executed API actions.
using ChatCallback = std::function<std::expected<std::string, ApiError>(
    const ChatParams& params)>;

using StopCallback = std::function<std::expected<void, ApiError>()>;
using ResetCallback = std::function<std::expected<void, ApiError>()>;
// Returns whether the solution is dissolved.
using CheckCallback = std::function<std::expected<bool, ApiError>()>;

struct ServerConfig {
    std::string listen_address{"0.0.0.0"};
    std::uint16_t port{8080};
    std::string static_dir{"frontend"};
    // MPEG-TS stream used by the MSE proxy.
    std::string mpegts_url;
    // Raw H.264 stream used by ccme-camera; preferred by MJPEG because it is
    // the stream OpenCV decodes most reliably on the target board.
    std::string camera_url;
};

class HttpServer {
public:
    explicit HttpServer(ServerConfig config);
    ~HttpServer();

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;
    HttpServer(HttpServer&&) noexcept;
    HttpServer& operator=(HttpServer&&) noexcept;

    void SetStatusCallback(StatusCallback cb);
    void SetStartCallback(StartCallback cb);
    void SetCleanCallback(CleanCallback cb);
    void SetChatCallback(ChatCallback cb);
    void SetStopCallback(StopCallback cb);
    void SetResetCallback(ResetCallback cb);
    void SetCheckCallback(CheckCallback cb);

    std::expected<bool, WebError> Start();
    std::expected<bool, WebError> Stop();
    [[nodiscard]] bool IsRunning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ccme::web
