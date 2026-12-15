/*
// Copyright (c) 2018 Intel Corporation
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
*/

#pragma once
#include "config.h"

#include "button_factory.hpp"
#include "button_interface.hpp"
#include "common.hpp"
#include "gpio.hpp"
#if HAVE_UID_RESET_SUPPORT
#include "uid_reset_policy.hpp"
#endif
#include "xyz/openbmc_project/Chassis/Buttons/ID/server.hpp"
#include "xyz/openbmc_project/Chassis/Common/error.hpp"

#include <unistd.h>

#include <boost/asio/io_context.hpp>
#include <phosphor-logging/elog-errors.hpp>

#include <chrono>
#include <optional>

static constexpr std::string_view ID_BUTTON = "ID_BTN";

class IDButton :
    public sdbusplus::server::object_t<
        sdbusplus::xyz::openbmc_project::Chassis::Buttons::server::ID>,
    public ButtonIface
{
    using Clock = std::chrono::steady_clock;
    using ReadClock = Clock::time_point (*)() noexcept;

  public:
    IDButton(sdbusplus::bus_t& bus, const char* path, buttonConfig& buttonCfg,
             boost::asio::io_context& io,
             [[maybe_unused]] ReadClock readClock = Clock::now) :
        sdbusplus::server::object_t<
            sdbusplus::xyz::openbmc_project::Chassis::Buttons::server::ID>(
            bus, path),
        ButtonIface(bus, buttonCfg, io)
#if HAVE_UID_RESET_SUPPORT
        ,
        readClock(readClock)
#endif
    {
        init();
    }

    ~IDButton()
    {
        deInit();
    }

    void simPress() override;

    void handleEvent(bool asserted, std::string /* gpio_name */) override;

    static constexpr std::string_view getFormFactorName()
    {
        return ID_BUTTON;
    }
    static constexpr const char* getDbusObjectPath()
    {
        return ID_DBUS_OBJECT_NAME;
    }

#if HAVE_UID_RESET_SUPPORT
  private:
    const bool uidRecoveryEnabled =
        phosphor::button::loadUidResetPolicy().has_value();
    const ReadClock readClock;
    std::optional<Clock::time_point> pressedAt;
#endif
};
