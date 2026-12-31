// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "source.hpp"

#include <string>
#include <vector>

struct Diagnostic {
    Span span;
    std::string message;
};

class DiagBag {
public:
    void error(Span span, std::string message);
    bool has_errors() const;
    const std::vector<Diagnostic>& diagnostics() const;
    std::string render(const SourceFile& source) const;

private:
    std::vector<Diagnostic> diagnostics_;
};
