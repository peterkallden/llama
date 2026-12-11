#pragma once

#include "resource/resource-contract.h"
#include "hash/hash.h"
#include <nlohmann/json.hpp>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <set>
#include <ctime>

// Read-only bridge from a scoped execution receipt to exact retained crash
// bytes. No repository path, current binary or independently supplied dump is
// substituted. The temporary tree belongs to this one analysis and is removed
// on every exit. A bundle is evidence from the execution, not trusted commands.
struct agent_crash_evidence {
    using json = nlohmann::ordered_json;
    std::filesystem::path root;
    std::string executable, dump;
    json provenance;
    agent_crash_evidence() = default;
    agent_crash_evidence(const agent_crash_evidence &) = delete;
    agent_crash_evidence & operator=(const agent_crash_evidence &) = delete;
    ~agent_crash_evidence() { if (!root.empty()) { std::error_code ec; std::filesystem::remove_all(root, ec); } }

    void load(const json & args, const agent_resource_runtime & runtime) {
        if (!runtime.store) throw std::runtime_error("Crash resources are unavailable");
        const auto authority = make_agent_resource_read_authority(runtime, std::time(nullptr));
        auto read = [&](const std::string & uri, size_t limit, const std::string & purpose) {
            agent_resource_descriptor descriptor; std::string bytes, error;
            if (!runtime.store->stat(uri, authority, descriptor, error) || descriptor.size_bytes > limit ||
                    descriptor.metadata.purpose != purpose ||
                    !runtime.store->read_bytes(uri, authority, limit, bytes, error))
                throw std::runtime_error("Crash evidence is unavailable, outside scope or exceeds its byte budget");
            const auto derivation = purpose == "development_execution_receipt" ? "development-execution-receipt:v1" : "development-execution-artifact:v1";
            if (descriptor.lineage.derivation != derivation) throw std::runtime_error("Crash resource has no execution provenance");
            return bytes;
        };
        const auto receipt_ref = args.at("receipt_ref").get<std::string>();
        const auto receipt = json::parse(read(receipt_ref, 262144, "development_execution_receipt"));
        if (receipt.value("schema", "") != "development-execution-receipt.v1" ||
                !receipt.contains("source_snapshot") || !receipt["source_snapshot"].is_object())
            throw std::runtime_error("Crash analysis requires a retained source-bound execution receipt");
        const auto & snapshot = receipt.at("source_snapshot");
        const auto snapshot_hash = snapshot.value("manifest_sha256", std::string{});
        if (snapshot.value("resource_uri", std::string{}).empty() || snapshot_hash.size() != 71 ||
                snapshot_hash.rfind("sha256:", 0) != 0 || snapshot_hash.substr(7).find_first_not_of("0123456789abcdef") != std::string::npos)
            throw std::runtime_error("Crash receipt has no immutable source identity");
        const auto & artifacts = receipt.at("artifacts");
        if (!artifacts.is_array() || artifacts.size() > 128) throw std::runtime_error("Invalid receipt artifact manifest");
        json selected;
        for (const auto & artifact : artifacts) {
            if (artifact.value("mime_type", "") != "application/vnd.llama-agent.native-crash-bundle+json") continue;
            if (args.contains("bundle") && artifact.value("name", "") != args.at("bundle")) continue;
            if (!selected.is_null()) throw std::runtime_error("Several crash bundles exist; select a bundle name from this receipt");
            selected = artifact;
        }
        if (selected.is_null()) throw std::runtime_error("This execution has no retained native crash bundle");
        size_t used = 0;
        auto artifact_bytes = [&](const json & artifact) {
            const auto bytes = read(artifact.at("uri"), 16 * 1024 * 1024, "development_execution_artifact");
            const auto hash = "sha256:" + hash_sha256_hex(bytes.data(), bytes.size());
            if (artifact.value("sha256", "") != hash || artifact.value("size_bytes", size_t(-1)) != bytes.size())
                throw std::runtime_error("Retained artifact does not match the execution receipt");
            used += bytes.size();
            if (used > 16 * 1024 * 1024) throw std::runtime_error("Crash evidence exceeds 16 MiB");
            return bytes;
        };
        if (selected.value("size_bytes", size_t(-1)) > 65536) throw std::runtime_error("Crash bundle manifest exceeds 64 KiB");
        const auto bundle = json::parse(artifact_bytes(selected));
        if (bundle.value("schema", "") != "native-crash-bundle.v1") throw std::runtime_error("Unsupported crash bundle schema");
        // Exclusive directory creation avoids predictable/reused temporary roots.
        static std::atomic<uint64_t> nonce{0};
        for (size_t attempt = 0; attempt < 16; ++attempt) {
            const auto id = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++nonce);
            auto candidate = std::filesystem::temp_directory_path() / ("agent-crash-" + id);
            if (std::filesystem::create_directory(candidate)) { root = candidate; break; }
        }
        if (root.empty()) throw std::runtime_error("Cannot create isolated crash evidence directory");
        std::filesystem::permissions(root, std::filesystem::perms::owner_all);
        std::set<std::string> paths;
        auto materialize = [&](const json & item) {
            const auto name = item.at("name").get<std::string>(); const std::filesystem::path path(name);
            if (name.empty() || name.size() > 512 || name.find('\\') != std::string::npos || name.find('\0') != std::string::npos ||
                    path.is_absolute() || path.lexically_normal() != path || !paths.insert(name).second)
                throw std::runtime_error("Invalid or duplicate crash artifact path");
            for (const auto & part : path) if (part == ".." || part == ".") throw std::runtime_error("Crash artifact traversal denied");
            const json * found = nullptr;
            for (const auto & artifact : artifacts) if (artifact.value("name", "") == name) {
                if (found) throw std::runtime_error("Ambiguous crash artifact name");
                found = &artifact;
            }
            if (!found || found->value("sha256", "") != item.at("sha256"))
                throw std::runtime_error("Crash bundle references bytes absent from this execution receipt");
            const auto bytes = artifact_bytes(*found);
            const auto destination = root / path;
            std::filesystem::create_directories(destination.parent_path());
            std::ofstream file(destination, std::ios::binary); file.write(bytes.data(), bytes.size());
            if (!file) throw std::runtime_error("Cannot materialize retained crash bytes");
            return name;
        };
        executable = materialize(bundle.at("executable")); dump = materialize(bundle.at("dump"));
        const auto symbols = bundle.value("symbols", json::array());
        if (!symbols.is_array() || symbols.size() > 8) throw std::runtime_error("Crash symbol file budget exceeded");
        for (const auto & item : symbols) materialize(item);
        provenance = {{"receipt_ref", receipt_ref}, {"bundle_ref", selected.at("uri")},
            {"source_snapshot", receipt.at("source_snapshot")}, {"image", receipt.value("image", "")},
            {"backend_execution_id", receipt.value("backend_execution_id", "")},
            {"limitations", json::array({"Analysis uses retained executable/dump/symbol bytes, not a rebuild. Runtime libraries and source files may be unavailable; frames are observations, not a confirmed root cause."})}};
    }
};
