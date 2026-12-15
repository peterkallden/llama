#include "agent-lsp-protocol.h"

#include <algorithm>

namespace {
constexpr size_t max_header_bytes = 8192;
}

agent_lsp_message_decoder::agent_lsp_message_decoder(size_t max_message_bytes)
    : max_message_bytes_(max_message_bytes) {}

bool agent_lsp_message_decoder::feed(const char * data, size_t size, std::string & error) {
    if (size == 0) return true;
    if (buffer_.size() + size > max_message_bytes_ + max_header_bytes) {
        error = "LSP protocol buffer exceeds its limit";
        return false;
    }
    buffer_.append(data, size);

    while (true) {
        const auto header_end = buffer_.find("\r\n\r\n");
        if (header_end == std::string::npos) {
            if (buffer_.size() > max_header_bytes) {
                error = "LSP protocol header exceeds its limit";
                return false;
            }
            return true;
        }
        const auto header = buffer_.substr(0, header_end);
        const auto prefix = std::string("Content-Length:");
        const auto length_start = header.find(prefix);
        if (length_start == std::string::npos) {
            error = "LSP protocol message has no Content-Length";
            return false;
        }
        auto value_start = length_start + prefix.size();
        while (value_start < header.size() && (header[value_start] == ' ' || header[value_start] == '\t')) ++value_start;
        const auto value_end = header.find('\r', value_start);
        const auto value = header.substr(value_start, value_end == std::string::npos ? std::string::npos : value_end - value_start);
        size_t content_length = 0;
        try {
            size_t parsed = 0;
            content_length = std::stoull(value, &parsed);
            if (parsed != value.size()) throw std::invalid_argument("trailing data");
        } catch (...) {
            error = "LSP protocol Content-Length is invalid";
            return false;
        }
        if (content_length > max_message_bytes_) {
            error = "LSP protocol message exceeds its limit";
            return false;
        }
        const auto message_start = header_end + 4;
        if (buffer_.size() < message_start + content_length) return true;
        const auto payload = buffer_.substr(message_start, content_length);
        const auto message = agent_lsp_json::parse(payload, nullptr, false);
        if (message.is_discarded() || !message.is_object()) {
            error = "LSP protocol payload is not a JSON object";
            return false;
        }
        messages_.push_back(message);
        buffer_.erase(0, message_start + content_length);
    }
}

bool agent_lsp_message_decoder::pop(agent_lsp_json & message) {
    if (messages_.empty()) return false;
    message = std::move(messages_.front());
    messages_.pop_front();
    return true;
}

std::string agent_lsp_encode_message(const agent_lsp_json & message) {
    const auto payload = message.dump();
    return "Content-Length: " + std::to_string(payload.size()) + "\r\n\r\n" + payload;
}

agent_lsp_json agent_lsp_request(int64_t id, const std::string & method, const agent_lsp_json & params) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
}

agent_lsp_json agent_lsp_notification(const std::string & method, const agent_lsp_json & params) {
    return {{"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
}

std::string agent_lsp_file_uri(const std::filesystem::path & path) {
    std::error_code error;
    const auto canonical = std::filesystem::weakly_canonical(path, error);
    const auto generic = (error ? path : canonical).generic_u8string();
    std::string result = "file://";
    if (!generic.empty() && generic.front() != '/') result.push_back('/');
    for (const unsigned char c : generic) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '/' || c == '-' || c == '_' || c == '.' || c == '~' || c == ':') {
            result.push_back(static_cast<char>(c));
        } else {
            static constexpr char hex[] = "0123456789ABCDEF";
            result.push_back('%'); result.push_back(hex[c >> 4]); result.push_back(hex[c & 15]);
        }
    }
    return result;
}
