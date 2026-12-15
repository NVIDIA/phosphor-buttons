// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "config.h"

#include "uid_reset_policy.hpp"

namespace phosphor::button
{

std::optional<UidResetPolicy> loadUidResetPolicy()
{
    return UidResetPolicy{USERNAME, UID_RESET_EXPIRE_PASSWORD != 0};
}

} // namespace phosphor::button
