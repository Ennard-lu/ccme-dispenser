#include "chat_service.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ccme::web {

namespace {

constexpr std::size_t kMaxHistoryTurns = 20;
constexpr std::size_t kMaxMessageChars = 4000;
constexpr std::size_t kMaxActions = 5;
constexpr int kInternalHttpTimeoutSec = 60;

[[nodiscard]] std::string EnvString(const char* name,
                                    const char* fallback) {
    const char* value = std::getenv(name);
    return (value != nullptr && *value != '\0') ? std::string{value}
                                                : std::string{fallback};
}

[[nodiscard]] int EnvInt(const char* name, int fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return fallback;
    }
    char* end = nullptr;
    const long parsed = std::strtol(value, &end, 10);
    return (end != value) ? static_cast<int>(parsed) : fallback;
}

[[nodiscard]] bool EnvBool(const char* name, bool fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return fallback;
    }
    std::string text{value};
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) {
                       return static_cast<char>(std::tolower(c));
                   });
    return text == "1" || text == "true" || text == "yes" || text == "on";
}

[[nodiscard]] std::string Trim(std::string text) {
    const auto is_space = [](unsigned char c) {
        return std::isspace(c) != 0;
    };
    const auto begin = std::find_if_not(text.begin(), text.end(), is_space);
    const auto end = std::find_if_not(text.rbegin(), text.rend(), is_space).base();
    if (begin >= end) {
        return {};
    }
    return std::string{begin, end};
}

[[nodiscard]] std::string Truncate(std::string text, std::size_t limit) {
    if (text.size() > limit) {
        text.resize(limit);
        text += "...";
    }
    return text;
}

[[nodiscard]] std::optional<std::string> ReadTextFile(
    const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    std::string text = Trim(buffer.str());
    if (text.empty()) {
        return std::nullopt;
    }
    return text;
}

[[nodiscard]] ApiError MakeApiError(std::string code, std::string message,
                                    std::string hint) {
    return ApiError{std::move(code), std::move(message), std::move(hint)};
}

[[nodiscard]] bool IsAllowedAction(const std::string& method,
                                   const std::string& path) {
    if (method == "GET" && path == "/api/status") {
        return true;
    }
    if (method == "POST" &&
        (path == "/api/start" || path == "/api/clean" ||
         path == "/api/check" || path == "/api/stop" ||
         path == "/api/reset")) {
        return true;
    }
    return false;
}

[[nodiscard]] std::string FetchStatusContext(const std::string& base_url) {
    try {
        httplib::Client client(base_url);
        client.set_connection_timeout(5);
        client.set_read_timeout(10);
        client.set_write_timeout(5);
        auto response = client.Get("/api/status");
        if (!response || response->status < 200 || response->status >= 300) {
            return "{}";
        }
        return response->body;
    } catch (const std::exception& e) {
        std::cerr << "[WEB] Chat status context failed: " << e.what() << "\n";
        return "{}";
    }
}

[[nodiscard]] std::string ExtractJsonObject(const std::string& content) {
    const auto begin = content.find('{');
    const auto end = content.rfind('}');
    if (begin == std::string::npos || end == std::string::npos ||
        end <= begin) {
        return {};
    }
    return content.substr(begin, end - begin + 1);
}

}  // namespace

ai::ChatConfig LoadChatConfig() {
    ai::ChatConfig config;
    config.api_url = EnvString("CCME_AI_API_URL", CCME_AI_API_URL);
    config.api_key = EnvString("CCME_AI_API_KEY", CCME_AI_API_KEY);
    if (config.api_key.empty()) {
        config.api_key = EnvString("DEEPSEEK_API_KEY", "");
    }
    if (config.api_key.empty()) {
        config.api_key = EnvString("ARK_API_KEY", "");
    }
    config.model = EnvString("CCME_AI_MODEL", CCME_AI_MODEL);
    config.timeout_sec = EnvInt("CCME_AI_TIMEOUT_SEC", CCME_AI_TIMEOUT_SEC);
    config.max_tokens = EnvInt("CCME_CHAT_MAX_TOKENS", 1200);
    config.disable_thinking =
        EnvBool("CCME_AI_DISABLE_THINKING", CCME_AI_DISABLE_THINKING);
    return config;
}

std::string LoadApiDocPrompt(std::string& source_path) {
    source_path.clear();

    if (const char* explicit_path = std::getenv("CCME_CHAT_PROMPT_FILE");
        explicit_path != nullptr && *explicit_path != '\0') {
        if (auto text = ReadTextFile(explicit_path)) {
            source_path = explicit_path;
            return *text;
        }
        std::cerr << "[WEB] Warning: cannot read CCME_CHAT_PROMPT_FILE="
                  << explicit_path << "\n";
        return {};
    }

    std::vector<std::string> candidates;
    if (const char* home = std::getenv("HOME");
        home != nullptr && *home != '\0') {
        candidates.push_back(std::string{home} +
                             "/.config/ccme/api_for_llm.md");
        candidates.push_back(std::string{home} +
                             "/.local/etc/ccme/api_for_llm.md");
    }
    candidates.emplace_back("/etc/ccme/api_for_llm.md");
    candidates.emplace_back("/usr/etc/ccme/api_for_llm.md");
    candidates.emplace_back("/usr/local/etc/ccme/api_for_llm.md");
    candidates.emplace_back("config/api_for_llm.md");
    candidates.emplace_back("docs/api_for_llm.md");

    for (const auto& path : candidates) {
        if (auto text = ReadTextFile(path)) {
            source_path = path;
            return *text;
        }
    }
    return {};
}

ChatService::ChatService(ai::ChatConfig config, std::string api_doc,
                         std::string base_url)
    : config_(std::move(config)),
      api_doc_(std::move(api_doc)),
      base_url_(std::move(base_url)) {
    config_.system_prompt = api_doc_;
    client_ = std::make_unique<ai::OpenAiChatClient>(config_);
}

std::expected<std::string, ApiError> ChatService::Handle(
    const ChatParams& params) const {
    const std::string message = Trim(params.message);
    if (message.empty()) {
        return std::unexpected(MakeApiError(
            "invalid_request", "消息不能为空", "请输入要告诉设备的操作"));
    }

    if (!client_->IsConfigured()) {
        return std::unexpected(MakeApiError(
            "chat_not_configured", "语言模型或 API 文档尚未配置",
            "设置 CCME_AI_API_KEY / CCME_AI_MODEL / CCME_AI_API_URL，"
            "并确认 api_for_llm.md 存在"));
    }

    std::vector<ai::ChatMessage> messages;

    const std::string status = FetchStatusContext(base_url_);
    messages.push_back(ai::ChatMessage{
        "system",
        "当前设备实时状态（只读上下文，供你回答状态问题与决定动作）：\n" +
            status,
    });

    const std::size_t history_start =
        params.history.size() > kMaxHistoryTurns
            ? params.history.size() - kMaxHistoryTurns
            : 0;
    for (std::size_t i = history_start; i < params.history.size(); ++i) {
        const auto& turn = params.history[i];
        if ((turn.role != "user" && turn.role != "assistant") ||
            turn.content.empty()) {
            continue;
        }
        messages.push_back(ai::ChatMessage{
            turn.role, Truncate(turn.content, kMaxMessageChars)});
    }
    messages.push_back(ai::ChatMessage{"user", Truncate(message, kMaxMessageChars)});

    auto completion = client_->Complete(messages);
    if (!completion) {
        std::string code = "chat_ai_failed";
        std::string hint = "检查模型 API 配置和网络连接";
        if (completion.error().code == ai::ChatError::kNotConfigured) {
            code = "chat_not_configured";
            hint = "设置 CCME_AI_API_KEY / CCME_AI_MODEL / CCME_AI_API_URL";
        } else if (completion.error().code == ai::ChatError::kInvalidResponse) {
            code = "chat_ai_invalid_response";
            hint = "模型返回内容无法解析，请重试或检查 API 文档提示词";
        }
        std::cerr << "[WEB] Chat AI request failed ("
                  << ai::ToString(completion.error().code) << "): "
                  << completion.error().detail << "\n";
        return std::unexpected(MakeApiError(
            code, completion.error().detail, hint));
    }

    const std::string raw_content = completion->content;
    const std::string json_text = ExtractJsonObject(raw_content);
    if (json_text.empty()) {
        return std::unexpected(MakeApiError(
            "chat_ai_invalid_response",
            "模型未返回 JSON 对象: " + Truncate(raw_content, 300),
            "请重试，或检查 api_for_llm.md 提示词"));
    }

    const auto parsed = nlohmann::json::parse(json_text, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return std::unexpected(MakeApiError(
            "chat_ai_invalid_response",
            "模型返回的 JSON 无法解析: " + Truncate(raw_content, 300),
            "请重试，或检查 api_for_llm.md 提示词"));
    }

    std::string reply;
    if (parsed.contains("reply") && parsed["reply"].is_string()) {
        reply = parsed["reply"].get<std::string>();
    }

    nlohmann::json actions_json = nlohmann::json::array();
    if (parsed.contains("actions")) {
        if (!parsed["actions"].is_array()) {
            return std::unexpected(MakeApiError(
                "chat_ai_invalid_response",
                "模型返回的 actions 字段不是数组",
                "请重试，或检查 api_for_llm.md 提示词"));
        }
        actions_json = parsed["actions"];
    }

    if (actions_json.size() > kMaxActions) {
        return std::unexpected(MakeApiError(
            "chat_ai_invalid_response",
            "模型请求的动作数量超过限制",
            "请拆分需求后重试"));
    }

    nlohmann::json results = nlohmann::json::array();
    bool any_failed = false;

    for (const auto& action : actions_json) {
        nlohmann::json result;
        result["ok"] = false;

        if (!action.is_object() || !action.contains("method") ||
            !action["method"].is_string() || !action.contains("path") ||
            !action["path"].is_string()) {
            result["method"] = "";
            result["path"] = "";
            result["status"] = 0;
            result["error"] = "动作格式无效";
            results.push_back(std::move(result));
            any_failed = true;
            continue;
        }

        std::string method = action["method"].get<std::string>();
        std::transform(method.begin(), method.end(), method.begin(),
                       [](unsigned char c) {
                           return static_cast<char>(std::toupper(c));
                       });
        const std::string path = action["path"].get<std::string>();

        result["method"] = method;
        result["path"] = path;

        if (!IsAllowedAction(method, path)) {
            result["status"] = 0;
            result["error"] = "不支持的 API 调用";
            results.push_back(std::move(result));
            any_failed = true;
            continue;
        }

        nlohmann::json body = nlohmann::json::object();
        if (action.contains("body")) {
            if (!action["body"].is_object()) {
                result["status"] = 0;
                result["error"] = "body 必须是 JSON 对象";
                results.push_back(std::move(result));
                any_failed = true;
                continue;
            }
            body = action["body"];
        }
        if (method == "POST") {
            result["body"] = body;
        }

        try {
            httplib::Client client(base_url_);
            client.set_connection_timeout(10);
            client.set_read_timeout(kInternalHttpTimeoutSec);
            client.set_write_timeout(10);

            httplib::Result response;
            if (method == "GET") {
                response = client.Get(path);
            } else {
                response = client.Post(
                    path, httplib::Headers{{"Accept", "application/json"}},
                    body.dump(), "application/json");
            }

            if (!response) {
                result["status"] = 0;
                result["error"] =
                    "内部 API 请求失败: " +
                    httplib::to_string(response.error());
                any_failed = true;
            } else {
                result["status"] = response->status;
                result["ok"] = response->status >= 200 &&
                                response->status < 300;
                if (!result["ok"].get<bool>()) {
                    any_failed = true;
                }
                const auto parsed_body = nlohmann::json::parse(
                    response->body, nullptr, false);
                if (!parsed_body.is_discarded()) {
                    result["response"] = parsed_body;
                } else {
                    result["response"] = response->body;
                }
            }
        } catch (const std::exception& e) {
            result["status"] = 0;
            result["error"] =
                std::string{"内部 API 请求异常: "} + e.what();
            any_failed = true;
        }

        results.push_back(std::move(result));
    }

    if (any_failed) {
        if (!reply.empty()) {
            reply += "\n";
        }
        reply += "⚠ 部分 API 调用失败，请查看下方的执行结果。";
    }
    if (reply.empty()) {
        reply = results.empty() ? "未执行任何操作。" : "已执行请求的操作。";
    }

    nlohmann::json output;
    output["success"] = true;
    output["reply"] = reply;
    output["actions"] = results;
    output["action_errors"] = any_failed;
    return output.dump();
}

}  // namespace ccme::web
