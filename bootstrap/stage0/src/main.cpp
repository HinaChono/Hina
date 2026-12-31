// SPDX-License-Identifier: GPL-3.0-or-later
#include "driver.hpp"

#include <iostream>

int main(int argc, char** argv) { return run_cli(argc, argv, std::cout, std::cerr); }
