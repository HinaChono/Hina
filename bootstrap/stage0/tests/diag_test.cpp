// SPDX-License-Identifier: GPL-3.0-or-later
#include "diag.hpp"
#include "test_harness.hpp"
TEST(diag_render_points_at_line_and_column) {
    SourceFile src{"demo.hina", "fn main() -> Int {\n    let x =\n}\n"};
    DiagBag diags;
    Span s; s.start = 32; s.end = 37; s.line = 3; s.column = 1;
    diags.error(s, "expected expression");
    CHECK(diags.has_errors());
    CHECK_EQ(diags.diagnostics().size(), std::size_t{1});
    auto text = diags.render(src);
    CHECK_CONTAINS(text, "demo.hina:3:1: error: expected expression");
    CHECK_CONTAINS(text, "}");
    CHECK_CONTAINS(text, "^\n");
}
TEST(diag_multiple_errors_preserve_order) {
    DiagBag diags;
    Span a; Span b;
    diags.error(a, "first"); diags.error(b, "second");
    CHECK_EQ(diags.diagnostics()[0].message, std::string{"first"});
    CHECK_EQ(diags.diagnostics()[1].message, std::string{"second"});
}
