// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES.

#include "id_off_button.hpp"

static ButtonIFRegister<IDOffButton> buttonRegister;

void IDOffButton::simPress()
{
    pressed();
}

void IDOffButton::handleEvent(bool asserted, std::string /* gpioName */)
{
    if (asserted)
    {
        phosphor::logging::log<phosphor::logging::level::DEBUG>(
            (getFormFactorType() + " : pressed").c_str());
        pressed();
    }
    else
    {
        phosphor::logging::log<phosphor::logging::level::DEBUG>(
            (getFormFactorType() + " : released").c_str());
        released();
    }
}
