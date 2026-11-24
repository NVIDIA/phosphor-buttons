// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#pragma once
#include "config.h"

#include "button_factory.hpp"
#include "button_interface.hpp"
#include "common.hpp"
#include "xyz/openbmc_project/Chassis/Buttons/ID/server.hpp"

static constexpr std::string_view ID_OFF_BUTTON = "ID_OFF_BTN";

// GPIO input for turning the UID LED off.
class IDOffButton :
    public sdbusplus::server::object::object<
        sdbusplus::xyz::openbmc_project::Chassis::Buttons::server::ID>,
    public ButtonIface
{
  public:
    IDOffButton(sdbusplus::bus::bus& bus, const char* path,
                buttonConfig& buttonCfg, boost::asio::io_context& io) :
        sdbusplus::server::object::object<
            sdbusplus::xyz::openbmc_project::Chassis::Buttons::server::ID>(
            bus, path),
        ButtonIface(bus, buttonCfg, io)
    {
        init();
    }

    ~IDOffButton()
    {
        deInit();
    }

    void simPress() override;

    void handleEvent(bool asserted, std::string gpioName) override;

    static constexpr std::string_view getFormFactorName()
    {
        return ID_OFF_BUTTON;
    }

    static constexpr const char* getDbusObjectPath()
    {
        return ID_OFF_DBUS_OBJECT_NAME;
    }
};
