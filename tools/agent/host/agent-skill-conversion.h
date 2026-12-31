#pragma once
#include "subproc.h"
#include <chrono>
#include <cstdlib>
#include <thread>

// Host administrative conversion only; never called by method discovery.
inline bool agent_convert_skill_directory(const std::string & directory, const std::string & library,
        std::string & output, std::string & error) {
    const char * script = std::getenv("LLAMA_AGENT_SKILLS_CONVERTER");
    const char * python = std::getenv("LLAMA_AGENT_SKILLS_PYTHON");
    const std::string converter = script ? script : LLAMA_AGENT_SKILLS_CONVERTER_DEFAULT;
    common_subproc process;
    if (!process.create({python ? python : "python3", converter, directory, "--library", library, "--emit-package"},
            subprocess_option_search_user_path | subprocess_option_inherit_environment |
            subprocess_option_combined_stdout_stderr | subprocess_option_enable_async)) {
        error="cannot start skill converter"; return false;
    }
    process.close_stdin();
    output.clear();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(120);
    char buffer[8192];
    for (;;) {
        const auto count=process.read_stdout(buffer,sizeof(buffer));
        if(count) output.append(buffer,count);
        if(output.size()>32*1024*1024 || std::chrono::steady_clock::now()>deadline) {
            process.terminate(); process.join(); error="skill conversion exceeded output or time budget"; return false;
        }
        if(!count && !process.alive()) break;
        if(!count) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if(process.join()!=0) { error="skill conversion failed: "+output.substr(0,2048); return false; }
    return true;
}
