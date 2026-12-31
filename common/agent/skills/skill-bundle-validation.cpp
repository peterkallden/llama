#include "skill-bundle-validation.h"
#include "base64.hpp"
#include "hash/hash.h"
#include <set>
#include <sstream>

bool common_agent_validate_skill_files(const common_agent_skill_bundle & bundle, std::string & error) {
    if (!bundle.metadata.is_object() || bundle.files.size() > 512) {
        error="invalid or duplicate skill bundle";
        return false;
    }
    std::set<std::string> paths;
    size_t bytes=0;
    for (const auto & file : bundle.files) {
        const auto path=file.path;
        if (path.empty() || path.size()>1024 || path.front()=='/' || path.find('\\')!=std::string::npos ||
            path.find(':')!=std::string::npos || path.find('\0')!=std::string::npos ||
            !paths.insert(path).second) { error="invalid skill file path"; return false; }
        std::istringstream parts(path); std::string part;
        while (std::getline(parts,part,'/')) if(part.empty() || part=="." || part=="..") {
            error="skill file path must stay inside its bundle"; return false;
        }
        const auto encoded=file.content_base64;
        if (encoded.size()>24*1024*1024) { error="skill file exceeds limit"; return false; }
        std::string data;
        try { data=base64::decode(encoded); } catch (const std::exception &) {
            error="invalid skill file base64"; return false;
        }
        bytes+=data.size();
        if (bytes>16*1024*1024 || hash_sha256_hex(data.data(),data.size())!=file.sha256) {
            error="skill bundle exceeds limit or file hash differs"; return false;
        }
    }
    if (!paths.count("SKILL.md")) { error="skill bundle requires SKILL.md"; return false; }
    return true;
}
