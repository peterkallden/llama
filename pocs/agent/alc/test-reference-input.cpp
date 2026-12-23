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
    auto with_grammar = nlohmann::json::parse(R"({"messages":[{"role":"user","content":"Exact context"}],"grammar":"root ::= \"OK\""})");
    assert(alc::reference_chat_inputs(with_grammar).grammar == "root ::= \"OK\"");
    auto dsl = chat; dsl["tool_output_format"] = "dsl";
    dsl["tools"][0]["parameters"]["properties"] = nlohmann::json::object();
    auto raw = alc::reference_chat_inputs(dsl, false);
    auto prepared = alc::reference_chat_inputs(dsl);
    std::string error;
    assert(common_prepare_model_tool_output(common_agent_tool_output_format::compact_dsl,
        raw.messages, raw.tools, raw.tool_choice, error));
    auto native = alc::reference_chat_inputs(dsl, false);
    assert(common_prepare_model_tool_output(common_agent_tool_output_format::native,
        native.messages, native.tools, native.tool_choice, error));
    assert(native.messages.size() == 1 && native.tools.size() == 1);
    auto failed = native;
    failed.tools[0].parameters = R"({"type":"string"})";
    assert(!common_prepare_model_tool_output(common_agent_tool_output_format::compact_dsl,
        failed.messages, failed.tools, failed.tool_choice, error));
    assert(!error.empty() && failed.messages.size() == 1 && failed.tools.size() == 1);
    assert(prepared.tools.empty() && prepared.tool_choice == COMMON_CHAT_TOOL_CHOICE_NONE);
    assert(prepared.messages.size() == 2 && prepared.messages[0].role == "system");
    assert(prepared.messages[0].content == raw.messages[0].content);
    assert(prepared.messages[1].content == raw.messages[1].content);
    assert(prepared.messages[0].content.find("open! TOOL_NAME") != std::string::npos);
    common_agent_tool_call call;
    const auto source = alc::reference_chat_inputs(dsl, false);
    assert(common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,
        "open! example", source.tools, call, error));
    assert(call.name == "example" && call.arguments_json == "{}");
    assert(!common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,
        "```json\n{}\n```", source.tools, call, error));
    auto captured = dsl; captured["model_tools"] = captured["tools"]; captured.erase("tools");
    rejected = false;
    try { alc::reference_chat_inputs(captured); } catch (const std::exception &) { rejected = true; }
    assert(rejected);
    captured.erase("prompt");
    captured["messages"] = {{{"role", "system"}, {"content", prepared.messages[0].content}},
                            {{"role", "user"}, {"content", prepared.messages[1].content}}};
    captured["tool_presentation_prepared"] = true;
    captured["tool_choice"] = "none";
    const auto recorded = alc::reference_chat_inputs(captured);
    assert(recorded.messages.size() == 2 && recorded.messages[0].content == prepared.messages[0].content);
    assert(recorded.tools.empty());
    assert(alc::reference_chat_inputs(captured, false).tools.size() == 1);
    auto mixed = dsl;
    mixed["tools"].push_back({{"name", "unsupported"}, {"parameters", {{"type", "string"}}}});
    rejected = false;
    try { alc::reference_chat_inputs(mixed); } catch (const std::exception & e) {
        rejected = std::string(e.what()).find("incomplete DSL tool presentation") != std::string::npos;
    }
    assert(rejected);
    auto catalog_case = dsl;
    catalog_case["tools"][0]["name"] = "data.aggregate";
    catalog_case["tool_schema_source"] = "builtin_catalog";
    const auto catalog_prepared = alc::reference_chat_inputs(catalog_case);
    assert(catalog_prepared.messages[0].content.find("data.aggregate") != std::string::npos);
    const auto catalog_source = alc::reference_chat_inputs(catalog_case, false);
    assert(catalog_source.tools.size() == 1 && catalog_source.tools[0].parameters.find("x-agent-flat") != std::string::npos);
    assert(common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,
        "open! data.aggregate\ndataset: dataset://local/sales\ngroup_by: region\nmeasure: sum amount total_amount",
        catalog_source.tools, call, error));
    assert(call.name == "data.aggregate");
    assert(nlohmann::json::parse(call.arguments_json)["measures"][0]["function"] == "sum");
    auto invalid = dsl; invalid["json_schema"] = {{"type", "object"}};
    rejected = false;
    try { alc::reference_chat_inputs(invalid); } catch (const std::exception &) { rejected = true; }
    assert(rejected);
    auto answer=nlohmann::json{{"messages",{{{"role","user"},{"content","Exact grounded context"}}}},
        {"tool_output_format","dsl"},{"tool_presentation_prepared",true},{"response_contract","grounded_draft_dsl"},
        {"grammar",R"(root ::= "answer: OK")"}};
    assert(alc::reference_chat_inputs(answer).tools.empty());
    assert(alc::reference_chat_inputs(answer).messages[0].content=="Exact grounded context");
    auto imitation=answer;imitation["response_contract"]="original_model_imitation";
    assert(alc::reference_chat_inputs(imitation).messages[0].content=="Exact grounded context");
    assert(alc::reference_chat_inputs(imitation).tools.empty());
    auto mixed_answer=answer;mixed_answer["model_tools"]=nlohmann::json::array();
    rejected=false;try{alc::reference_chat_inputs(mixed_answer);}catch(const std::exception &){rejected=true;}assert(rejected);

}
