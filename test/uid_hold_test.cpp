// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "uid_hold.hpp"

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

static bool check(bool condition, std::string_view scenario)
{
    std::cout << (condition ? "PASS " : "FAIL ") << scenario << '\n';
    return condition;
}

int main()
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    const auto start = Clock::time_point{};
    constexpr auto threshold = 30s;
    std::optional<Clock::time_point> pressedAt;
    std::size_t releases = 0;
    std::optional<std::chrono::milliseconds> longPress;
    const auto release = [&](Clock::time_point releasedAt) {
        phosphor::button::dispatchUidRelease(
            pressedAt, releasedAt, threshold, [&] { ++releases; },
            [&](std::chrono::milliseconds duration) { longPress = duration; });
    };

    release(start + 60s);
    bool passed =
        check(releases == 0 && !longPress, "release without a recorded press");

    pressedAt = start;
    release(start + threshold - 1ms);
    passed &= check(releases == 1 && !longPress,
                    "release one millisecond below the threshold");

    release(start + 60s);
    passed &= check(releases == 1 && !longPress,
                    "duplicate release after consuming the press");

    pressedAt = start;
    release(start + threshold);
    passed &= check(releases == 1 && longPress == threshold,
                    "release exactly at the long-press threshold");

    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
