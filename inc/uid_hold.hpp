// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#pragma once

#include <chrono>
#include <optional>

namespace phosphor::button
{

template <typename OnReleased, typename OnPressedLong>
void dispatchUidRelease(
    std::optional<std::chrono::steady_clock::time_point>& pressedAt,
    std::chrono::steady_clock::time_point releasedAt,
    std::chrono::milliseconds threshold, OnReleased onReleased,
    OnPressedLong onPressedLong)
{
    if (!pressedAt)
    {
        return;
    }

    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        releasedAt - *pressedAt);
    pressedAt.reset();
    if (duration >= threshold)
    {
        onPressedLong(duration);
        return;
    }
    onReleased();
}

} // namespace phosphor::button
