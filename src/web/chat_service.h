#pragma once

#include "ai/chat_client.h"
#include "web/http_server.h"

#include <expected>
#include <memory>
#include <string>

namespace ccme::web {

// Builds the chat model configuration from the same environment/CMake options
// as the vision client (CCME_AI_*), so both use the same model endpoint.
[[nodiscard]] ai::ChatConfig LoadChatConfig();

// Loads docs/api_for_llm.md (or an installed copy) as the system prompt.
[[nodiscard]] std::string LoadApiDocPrompt(std::string& source_path);

class ChatService {
public:
    ChatService(ai::ChatConfig config, std::string api_doc,
                std::string base_url);

    std::expected<std::string, ApiError> Handle(
        const ChatParams& params) const;

private:
    ai::ChatConfig config_;
    std::unique_ptr<ai::OpenAiChatClient> client_;
    std::string api_doc_;
    std::string base_url_;
};

}  // namespace ccme::web
