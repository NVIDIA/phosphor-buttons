// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "id_button.hpp"

#include <sdbusplus/bus/match.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

nlohmann::json gpioDefs;

namespace phosphor::button
{

std::optional<UidResetPolicy> loadUidResetPolicy()
{
    return UidResetPolicy{"test-account", false};
}

} // namespace phosphor::button

using Clock = std::chrono::steady_clock;
static Clock::time_point now;

static Clock::time_point readClock() noexcept
{
    return now;
}

static bool check(bool condition, std::string_view scenario)
{
    std::cout << (condition ? "PASS " : "FAIL ") << scenario << '\n';
    return condition;
}

static void syncBus(sdbusplus::bus_t& bus)
{
    // The broker processes each connection's messages in order.
    auto barrier =
        bus.new_method_call("org.freedesktop.DBus", "/org/freedesktop/DBus",
                            "org.freedesktop.DBus", "GetId");
    bus.call(barrier);
}

int main()
{
    using namespace std::chrono_literals;
    namespace rules = sdbusplus::bus::match::rules;

    constexpr std::chrono::milliseconds threshold{UID_PASSWORD_RESET_TIME_MSEC};
    boost::asio::io_context io;
    auto sender = sdbusplus::bus::new_user();
    auto receiver = sdbusplus::bus::new_user();
    constexpr auto path = IDButton::getDbusObjectPath();
    constexpr auto interface = "xyz.openbmc_project.Chassis.Buttons.ID";
    buttonConfig config{};
    config.formFactorName = ID_BUTTON;
    IDButton button(sender, path, config, io, readClock);

    std::size_t releases = 0;
    std::size_t longPresses = 0;
    uint64_t longPressTime = 0;
    sdbusplus::bus::match_t match(
        receiver,
        rules::type::signal() + rules::sender(sender.get_unique_name()) +
            rules::path(path) + rules::interface(interface),
        [&](sdbusplus::message_t& message) {
            const std::string_view member{message.get_member()};
            if (member == "Released")
            {
                ++releases;
            }
            else if (member == "PressedLong")
            {
                ++longPresses;
                message.read(longPressTime);
            }
        });

    const auto release = [&] {
        button.handleEvent(false, {});
        syncBus(sender);
        syncBus(receiver);
        while (receiver.process_discard())
        {}
    };

    release();
    bool passed = check(releases == 0 && longPresses == 0,
                        "orphan release emits neither signal");

    button.handleEvent(true, {});
    now += threshold - 1ms;
    release();
    passed &= check(releases == 1 && longPresses == 0,
                    "hold below the threshold emits Released");

    now += threshold;
    release();
    passed &= check(releases == 1 && longPresses == 0,
                    "duplicate release emits neither signal");

    button.handleEvent(true, {});
    now += threshold;
    release();
    passed &=
        check(releases == 1 && longPresses == 1 &&
                  longPressTime == static_cast<uint64_t>(threshold.count()),
              "hold at the threshold emits PressedLong with its duration");

    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
