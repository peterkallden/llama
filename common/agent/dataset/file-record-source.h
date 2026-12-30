#pragma once
#include "agent/data-store.h"

#include <cstddef>
#include <string>

// A streaming source; descriptors contain paths and parser identity, never file bytes.
class common_agent_file_record_source final : public common_agent_virtual_dataset_source {
  public:
    explicit common_agent_file_record_source(std::string root);
    bool open(const nlohmann::ordered_json & request, nlohmann::ordered_json & source, std::string & error) const;
    bool query(const nlohmann::ordered_json & source,
               const nlohmann::ordered_json & request,
               const nlohmann::ordered_json & cursor,
               nlohmann::ordered_json &       result,
               nlohmann::ordered_json &       next,
               std::string &                  error) const;
    bool record(const nlohmann::ordered_json & source,
                const nlohmann::ordered_json & reference,
                size_t                         offset,
                nlohmann::ordered_json &       result,
                std::string &                  error) const;
    bool execute(const common_agent_dataset_descriptor &,
                 const std::string &,
                 const std::string &,
                 const common_agent_scope &,
                 bool,
                 std::string &,
                 std::string &) override;
  private:
    std::string root_;
};
