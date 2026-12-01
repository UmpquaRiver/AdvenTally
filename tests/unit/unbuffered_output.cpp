// SPDX-License-Identifier: GPL-3.0-or-later
//
// Linked into every test: make stdout/stderr unbuffered, so the output of a
// test that crashes is not lost (Windows fully buffers a piped stdout).
#include <cstdio>

namespace {
[[maybe_unused]] const int kUnbuffered = [] {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    return 0;
}();
} // namespace
