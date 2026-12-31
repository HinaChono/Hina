// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <iostream>
#include <string>
#include <vector>

struct TestCase { const char* name; void (*fn)(); };
inline std::vector<TestCase>& test_registry() { static std::vector<TestCase> tests; return tests; }
inline int& test_failures() { static int failures = 0; return failures; }
inline bool register_test(const char* name, void (*fn)()) { test_registry().push_back({name, fn}); return true; }
#define TEST(name) static void name(); static bool reg_##name = register_test(#name, name); static void name()
#define CHECK(cond) do { if (!(cond)) { std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; ++test_failures(); } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: " #a " == " #b "\n"; ++test_failures(); } } while (0)
#define CHECK_CONTAINS(haystack, needle) do { std::string _h = (haystack); std::string _n = (needle); if (_h.find(_n) == std::string::npos) { std::cerr << __FILE__ << ":" << __LINE__ << ": missing \"" << _n << "\" in: " << _h << "\n"; ++test_failures(); } } while (0)
