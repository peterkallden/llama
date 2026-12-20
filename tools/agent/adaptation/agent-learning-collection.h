#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

struct agent_learning_collection_options {
    // Operator-owned argv only. No job/corpus/model text becomes a command.
    std::vector<std::string> command;
    size_t timeout_seconds = 60;
    size_t max_log_bytes = 64 * 1024;
};

// One bounded maintenance tick for the existing offline worker. It neither
// claims training jobs nor interprets collector output as learning admission.
bool agent_learning_collect_once(const std::filesystem::path & queue_root,
        const agent_learning_collection_options & options, std::string & error);
