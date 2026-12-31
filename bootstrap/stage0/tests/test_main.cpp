// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_harness.hpp"
int main() {
    int failed_tests = 0;
    for (const auto& tc : test_registry()) {
        int before = test_failures();
        tc.fn();
        if (test_failures() != before) { ++failed_tests; std::cerr << "FAIL " << tc.name << "\n"; }
        else { std::cout << "PASS " << tc.name << "\n"; }
    }
    std::cout << test_registry().size() << " tests, " << failed_tests << " failed\n";
    return failed_tests == 0 ? 0 : 1;
}
