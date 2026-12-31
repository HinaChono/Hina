// SPDX-License-Identifier: GPL-3.0-or-later
#include "diag.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

void DiagBag::error(Span span, std::string message) {
    diagnostics_.push_back(Diagnostic{span, std::move(message)});
}

bool DiagBag::has_errors() const {
    return !diagnostics_.empty();
}

const std::vector<Diagnostic>& DiagBag::diagnostics() const {
    return diagnostics_;
}

std::string DiagBag::render(const SourceFile& source) const {
    std::string out;
    for (const auto& diag : diagnostics_) {
        out += source.path + ":" + std::to_string(diag.span.line) + ":" +
               std::to_string(diag.span.column) + ": error: " + diag.message + "\n";
        if (diag.span.line == 0) {
            continue;
        }
        std::string line_text;
        bool found = false;
        size_t current_line = 1;
        size_t pos = 0;
        while (pos <= source.text.size()) {
            const size_t newline = source.text.find('\n', pos);
            if (current_line == diag.span.line) {
                const size_t length =
                    newline == std::string::npos ? std::string::npos : newline - pos;
                line_text = source.text.substr(pos, length);
                found = true;
                break;
            }
            if (newline == std::string::npos) {
                break;
            }
            pos = newline + 1;
            ++current_line;
        }
        if (!found) {
            continue;
        }
        if (!line_text.empty() && line_text.back() == '\r') {
            line_text.pop_back();
        }
        out += line_text + "\n";
        const size_t indent =
            static_cast<size_t>(std::max<uint32_t>(1u, diag.span.column) - 1u);
        out += std::string(indent, ' ') + "^\n";
    }
    return out;
}
