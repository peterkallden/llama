#include "agent-learning-collection.h"
#include "subproc.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <thread>

bool agent_learning_collect_once(const std::filesystem::path & queue_root,
        const agent_learning_collection_options & options, std::string & error) {
    error.clear();
    if (options.command.empty()) return true;
    if (options.command.front().empty() || options.timeout_seconds == 0 || options.timeout_seconds > 86400 ||
            options.max_log_bytes == 0 || options.max_log_bytes > 1024 * 1024 ||
            !common_subproc::is_supported()) {
        error = "material collection requires an executable, positive bounds and subprocess support";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(queue_root, ec);
    if (ec) {
        error = "cannot create collection log directory";
        return false;
    }
    std::ofstream log(queue_root / "collection.log", std::ios::binary | std::ios::trunc);
    if (!log) {
        error = "cannot open bounded collection log";
        return false;
    }
    common_subproc process;
    const int flags = subprocess_option_no_window | subprocess_option_combined_stdout_stderr |
        subprocess_option_enable_async | subprocess_option_inherit_environment | subprocess_option_search_user_path;
    if (!process.create(options.command, flags)) {
        error = "could not start configured material collector";
        return false;
    }
    process.close_stdin();
    size_t written = 0;
    const auto drain = [&]() {
        char buffer[4096];
        for (size_t chunk = 0; chunk < 64; ++chunk) {
            const auto count = process.read_stdout(buffer, sizeof(buffer));
            if (count == 0) break;
            const auto bytes = std::min<size_t>(count, options.max_log_bytes - written);
            log.write(buffer, static_cast<std::streamsize>(bytes));
            written += bytes;
        }
    };
    const auto started = std::chrono::steady_clock::now();
    while (process.alive()) {
        drain();
        if (std::chrono::steady_clock::now() - started >= std::chrono::seconds(options.timeout_seconds)) {
            process.terminate();
            process.join();
            error = "material collector exceeded worker runtime bound";
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    drain();
    if (process.join() != 0 || !log) {
        error = "material collector failed; current material is retained; see collection.log";
        return false;
    }
    return true;
}
