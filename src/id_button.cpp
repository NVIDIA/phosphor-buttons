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

#include "id_button.hpp"

#if HAVE_UID_RESET_SUPPORT
#include "uid_hold.hpp"
#endif

// add the button iface class to registry
static ButtonIFRegister<IDButton> buttonRegister;

void IDButton::simPress()
{
    pressed();
}

void IDButton::handleEvent(bool asserted, std::string /* gpio_name */)
{
    if (asserted)
    {
        phosphor::logging::log<phosphor::logging::level::DEBUG>(
            (getFormFactorType() + " : pressed").c_str());
#if HAVE_UID_RESET_SUPPORT
        if (uidRecoveryEnabled)
        {
            pressedAt = std::chrono::steady_clock::now();
        }
#endif
        pressed();
        return;
    }

    phosphor::logging::log<phosphor::logging::level::DEBUG>(
        (getFormFactorType() + " : released").c_str());

#if HAVE_UID_RESET_SUPPORT
    if (uidRecoveryEnabled)
    {
        phosphor::button::dispatchUidRelease(
            pressedAt, std::chrono::steady_clock::now(),
            std::chrono::milliseconds(UID_PASSWORD_RESET_TIME_MSEC),
            [this] { released(); },
            [this](std::chrono::milliseconds duration) {
                pressedLong(static_cast<uint64_t>(duration.count()));
            });
        return;
    }
#endif

    released();
}
