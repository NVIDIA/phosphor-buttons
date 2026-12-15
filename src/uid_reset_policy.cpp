// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "config.h"

#include "uid_reset_policy.hpp"

#if UID_RESET_RUNTIME
#include <nlohmann/json.hpp>
#include <phosphor-logging/lg2.hpp>

#include <fstream>
#include <utility>
#endif

namespace phosphor::button
{

std::optional<UidResetPolicy> loadUidResetPolicy()
{
#if UID_RESET_RUNTIME
    std::ifstream input(UID_RESET_POLICY_PATH);
    if (!input)
    {
        return std::nullopt;
    }

    try
    {
        const auto policy = nlohmann::json::parse(input);
        if (!policy.at("enabled").get<bool>())
        {
            return std::nullopt;
        }

        auto account = policy.at("account").get<std::string>();
        const bool expireAfterReset =
            policy.at("expire_after_reset").get<bool>();
        if (account.empty() || account.find('\0') != std::string::npos)
        {
            lg2::error("UID reset policy requires a valid account");
            return std::nullopt;
        }

        return UidResetPolicy{std::move(account), expireAfterReset};
    }
    catch (const nlohmann::json::exception&)
    {
        lg2::error("Invalid UID reset policy");
        return std::nullopt;
    }
#else
    return UidResetPolicy{USERNAME, UID_RESET_EXPIRE_PASSWORD != 0};
#endif
}

} // namespace phosphor::button
