// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#pragma once

#include <optional>
#include <string>

namespace phosphor::button
{

struct UidResetPolicy
{
    std::string account;
    bool expireAfterReset;
};

std::optional<UidResetPolicy> loadUidResetPolicy();

} // namespace phosphor::button
