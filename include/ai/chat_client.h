#pragma once

#include <expected>
#include <string>
#include <vector>

namespace ccme::ai {

enum class ChatError {
    kNotConfigured,
    kInvalidRequest,
    kNetworkError,
    kHttpError,
    kInvalidResponse,
};

struct ChatErrorInfo {
    ChatError code{ChatError::kInvalidRequest};
    int http_status{0};
    std::string detail;
};

struct ChatConfig {
    // OpenAI-compatible chat-completions URL, same as the vision client.
    std::string api_url;
    std::string api_key;
    std::string model;
    int timeout_sec{30};
    int max_tokens{1200};
    bool disable_thinking{true};
    // API documentation / system prompt loaded from a markdown file.
    std::string system_prompt;
    std::string system_prompt_source;
};

struct ChatMessage {
    std::string role;  // "user" or "assistant"
    std::string content;
};

struct ChatReply {
    std::string content;
};

class OpenAiChatClient {
public:
    explicit OpenAiChatClient(ChatConfig config);

    [[nodiscard]] bool IsConfigured() const noexcept;
    [[nodiscard]] const ChatConfig& Config() const noexcept { return config_; }

    // Sends system prompt + conversation history + user message, returns the
    // assistant's raw text content.
    std::expected<ChatReply, ChatErrorInfo> Complete(
        const std::vector<ChatMessage>& messages) const;

private:
    ChatConfig config_;
};

[[nodiscard]] const char* ToString(ChatError error) noexcept;

}  // namespace ccme::ai
