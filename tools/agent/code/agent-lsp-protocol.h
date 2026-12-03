#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <string>

using agent_lsp_json = nlohmann::ordered_json;

class agent_lsp_message_decoder {
public:
    explicit agent_lsp_message_decoder(size_t max_message_bytes = 4 * 1024 * 1024);

    bool feed(const char * data, size_t size, std::string & error);
    bool feed(const std::string & data, std::string & error) { return feed(data.data(), data.size(), error); }
    bool pop(agent_lsp_json & message);
    size_t buffered_bytes() const { return buffer_.size(); }

private:
    size_t max_message_bytes_;
    std::string buffer_;
    std::deque<agent_lsp_json> messages_;
};

std::string agent_lsp_encode_message(const agent_lsp_json & message);
agent_lsp_json agent_lsp_request(int64_t id, const std::string & method, const agent_lsp_json & params = agent_lsp_json::object());
agent_lsp_json agent_lsp_notification(const std::string & method, const agent_lsp_json & params = agent_lsp_json::object());

// Encode host-owned local paths for LSP requests and workspace initialization.
std::string agent_lsp_file_uri(const std::filesystem::path & path);
