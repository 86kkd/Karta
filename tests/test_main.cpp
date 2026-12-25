#include <cstdlib>
#include <iostream>

#include "test_suite.h"
#include "test_support.h"

int main() {
    run_minimap_tests();
    run_core_logic_tests();
    run_layout_snapshot_tests();
    run_session_snapshot_tests();
    run_layout_logic_tests();
    run_topology_route_tests();
    run_overview_logic_tests();
    run_overview_scene_tests();
    run_overview_session_logic_tests();
    run_overview_session_effects_tests();

    if (failures != 0) {
        std::cerr << failures << " logic test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "All logic tests passed\n";
    return EXIT_SUCCESS;
}
