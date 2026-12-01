#include "tools/agent/host/agent-project-source-bindings.h"
#include "agent-cli-command.h"

int main(int argc, char ** argv) {
    agent_project_source_index_lifetime source_index_lifetime;
    return run_agent_command_main(argv[0], argc, argv);
}
