#include "pocs/agent/smoke/support/method-phase-scenario.h"
#include <iostream>

int main() {
    try {
        const auto plan=method_phase_scenario::run();
        std::cout << "PASS: local inspection -> retained phase decision -> normal planner continuation -> "
            "external evidence -> final review; plan=" << plan.id << "\n";
        method_phase_scenario::run(false,false,false,12,2,16,true);
        std::cout << "PASS: compact phase closure -> generated final answer -> separate final review; no repeated tools\n";
        method_phase_scenario::run(false,false,false,12,2,16,true,true);
        std::cout << "PASS: one connected plan with dependent result binding; retained phase closure\n";
        return 0;
    } catch (const std::exception & error) {
        std::cerr << "FAIL: " << error.what() << '\n';return 1;
    }
}
