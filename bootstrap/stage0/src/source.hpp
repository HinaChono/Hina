// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

struct SourceFile {
    std::string path;
    std::string text;
};

struct Span {
    size_t start = 0;
    size_t end = 0;
    uint32_t line = 1;
    uint32_t column = 1;
};
