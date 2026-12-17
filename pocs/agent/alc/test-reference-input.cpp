#include "native/reference-input.h"
#include <cassert>
int main() {
    const auto chat = nlohmann::json::parse(R"({"prompt":"Question","tools":[{"name":"example","parameters":{"type":"object"},"result_schema":{"type":"string"}}],"tool_choice":"required"})");
    auto inputs = alc::reference_chat_inputs(chat);
    assert(inputs.messages.size() == 1 && inputs.messages[0].content == "Question");
    assert(inputs.tools.size() == 1 && inputs.tools[0].name == "example");
    assert(inputs.tools[0].result_schema == "{\"type\":\"string\"}");
    assert(inputs.tool_choice == COMMON_CHAT_TOOL_CHOICE_REQUIRED);
    assert(!inputs.enable_thinking);
    bool rejected = false;
    try { auto invalid = chat; invalid["messages"] = {{{"role", "user"}, {"content", "Other"}}}; alc::reference_chat_inputs(invalid); }
    catch (const std::exception &) { rejected = true; }
    assert(rejected);
    rejected = false;
    try { auto invalid = chat; invalid["unsupported"] = true; alc::reference_chat_inputs(invalid); }
    catch (const std::exception &) { rejected = true; }
    assert(rejected);
    const auto messages = alc::reference_chat_inputs(nlohmann::json::parse(R"({"messages":[{"role":"system","content":"System"},{"role":"user","content":"User"}]})"));
    assert(messages.messages.size() == 2 && messages.messages[0].role == "system");
}
