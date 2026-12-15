#include "config.h"

#include "button_handler.hpp"

#include <phosphor-logging/lg2.hpp>
#include <xyz/openbmc_project/State/Chassis/server.hpp>
#include <xyz/openbmc_project/State/Host/server.hpp>

#include <chrono>
#include <functional>
#include <utility>

#if HAVE_UID_RESET_SUPPORT
#include <security/pam_appl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <thread>
#if UID_RESET_RUNTIME
#include <filesystem>
#include <fstream>
#endif
#endif
namespace phosphor
{
namespace button
{
namespace sdbusRule = sdbusplus::bus::match::rules;
using namespace sdbusplus::xyz::openbmc_project::State::server;

constexpr auto chassisIface = "xyz.openbmc_project.State.Chassis";
constexpr auto hostIface = "xyz.openbmc_project.State.Host";
constexpr auto powerButtonIface = "xyz.openbmc_project.Chassis.Buttons.Power";
constexpr auto idButtonIface = "xyz.openbmc_project.Chassis.Buttons.ID";
#if HAVE_UID_RESET_SUPPORT
constexpr auto buttonsService = "xyz.openbmc_project.Chassis.Buttons";
#endif
constexpr auto resetButtonIface = "xyz.openbmc_project.Chassis.Buttons.Reset";
constexpr auto ledGroupIface = "xyz.openbmc_project.Led.Group";
constexpr auto ledGroupBasePath = "/xyz/openbmc_project/led/groups/";
constexpr auto hostSelectorIface =
    "xyz.openbmc_project.Chassis.Buttons.HostSelector";

constexpr auto propertyIface = "org.freedesktop.DBus.Properties";
constexpr auto mapperIface = "xyz.openbmc_project.ObjectMapper";

constexpr auto mapperObjPath = "/xyz/openbmc_project/object_mapper";
constexpr auto mapperService = "xyz.openbmc_project.ObjectMapper";
constexpr auto BMC_POSITION = 0;

Handler::Handler(sdbusplus::asio::connection& bus,
                 [[maybe_unused]] boost::asio::io_context& io) :
    bus(bus)
#if POWER_BUTTON_AUX_CYCLE_TIME_MS > 0
    ,
    powerHoldTimer(io)
#endif
#if HAVE_UID_RESET_SUPPORT
    ,
    passwordExpirySignals(io)
#endif
{
#if HAVE_UID_RESET_SUPPORT
    if (uidResetPolicy && uidResetPolicy->expireAfterReset)
    {
        passwordExpirySignals.add(SIGCHLD);
    }
#endif

    try
    {
        if (!getService(POWER_DBUS_OBJECT_NAME, powerButtonIface).empty())
        {
            lg2::info("Starting power button handler");
#if POWER_BUTTON_AUX_CYCLE_TIME_MS > 0
            powerButtonPressed = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("Pressed") +
                    sdbusRule::path(POWER_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(powerButtonIface),
                [this](auto&) { startPowerHold(); });
            // Cancel a pending hold if the button producer stops or restarts.
            buttonServiceChanged = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                "type='signal',sender='org.freedesktop.DBus',"
                "interface='org.freedesktop.DBus',member='NameOwnerChanged',"
                "arg0='xyz.openbmc_project.Chassis.Buttons'",
                [this](auto&) { cancelPowerHold(); });
#endif
            powerButtonReleased = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("Released") +
                    sdbusRule::path(POWER_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(powerButtonIface),
                std::bind(std::mem_fn(&Handler::powerReleased), this,
                          std::placeholders::_1));

            powerButtonLongPressed = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("PressedLong") +
                    sdbusRule::path(POWER_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(powerButtonIface),
                std::bind(std::mem_fn(&Handler::longPowerPressed), this,
                          std::placeholders::_1));
        }
    }
    catch (const sdbusplus::exception::exception& e)
    {
        // The button wasn't implemented
    }

    try
    {
        if (!getService(ID_DBUS_OBJECT_NAME, idButtonIface).empty())
        {
            lg2::info("Registering ID button handler");
            idButtonReleased = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("Released") +
                    sdbusRule::path(ID_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(idButtonIface),
                std::bind(std::mem_fn(&Handler::idReleased), this,
                          std::placeholders::_1));

#if HAVE_UID_RESET_SUPPORT
            if (uidResetPolicy)
            {
                idButtonLongPressed = std::make_unique<sdbusplus::bus::match_t>(
                    bus,
                    sdbusRule::type::signal() +
                        sdbusRule::sender(buttonsService) +
                        sdbusRule::member("PressedLong") +
                        sdbusRule::path(ID_DBUS_OBJECT_NAME) +
                        sdbusRule::interface(idButtonIface),
                    std::bind(std::mem_fn(&Handler::idPressedLong), this,
                              std::placeholders::_1));
            }
#endif
        }
    }
    catch (const sdbusplus::exception::exception& e)
    {
        // The button wasn't implemented
    }

    try
    {
        if (!getService(ID_OFF_DBUS_OBJECT_NAME, idButtonIface).empty())
        {
            lg2::info("Registering ID Off button handler");
            idOffButtonPressed = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("Pressed") +
                    sdbusRule::path(ID_OFF_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(idButtonIface),
                std::bind(std::mem_fn(&Handler::idOffPressed), this,
                          std::placeholders::_1));
        }
    }
    catch (const sdbusplus::exception::exception&)
    {
        // This platform does not implement the optional UID LED input.
    }

    try
    {
        if (!getService(RESET_DBUS_OBJECT_NAME, resetButtonIface).empty())
        {
            lg2::info("Registering reset button handler");
            resetButtonReleased = std::make_unique<sdbusplus::bus::match_t>(
                bus,
                sdbusRule::type::signal() + sdbusRule::member("Released") +
                    sdbusRule::path(RESET_DBUS_OBJECT_NAME) +
                    sdbusRule::interface(resetButtonIface),
                std::bind(std::mem_fn(&Handler::resetReleased), this,
                          std::placeholders::_1));
        }
    }
    catch (const sdbusplus::exception::exception& e)
    {
        // The button wasn't implemented
    }
}
bool Handler::isMultiHost()
{
    // return true in case host selector object is available
    bool ret = false;
    try
    {
        ret = (!getService(HS_DBUS_OBJECT_NAME, hostSelectorIface).empty());
    }
    // If ResourceNotFound, return false. Rethrow other exceptions
    catch (const sdbusplus::exception::exception& e)
    {
        if (std::string{e.what()}.find("ResourceNotFound") != std::string::npos)
        {
            return false;
        }
        throw;
    }
    return ret;
}
std::string Handler::getService(const std::string& path,
                                const std::string& interface) const
{
    auto method = bus.new_method_call(mapperService, mapperObjPath, mapperIface,
                                      "GetObject");
    method.append(path, std::vector{interface});
    auto result = bus.call(method);

    std::map<std::string, std::vector<std::string>> objectData;
    result.read(objectData);

    if (objectData.empty())
    {
        return {};
    }

    return objectData.begin()->first;
}
size_t Handler::getHostSelectorValue()
{
    auto HSService = getService(HS_DBUS_OBJECT_NAME, hostSelectorIface);

    if (HSService.empty())
    {
        lg2::info("Host Selector dbus object not available");
        throw std::invalid_argument("Host selector dbus object not available");
    }

    try
    {
        auto method = bus.new_method_call(
            HSService.c_str(), HS_DBUS_OBJECT_NAME, propertyIface, "Get");
        method.append(hostSelectorIface, "Position");
        auto result = bus.call(method);

        std::variant<size_t> HSPositionVariant;
        result.read(HSPositionVariant);

        auto position = std::get<size_t>(HSPositionVariant);
        return position;
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Error reading Host selector Position: {ERROR}", "ERROR", e);
        throw;
    }
}
bool Handler::poweredOn(size_t hostNumber) const
{
    auto chassisObjectName =
        CHASSIS_STATE_OBJECT_NAME + std::to_string(hostNumber);
    auto service = getService(chassisObjectName.c_str(), chassisIface);
    auto method = bus.new_method_call(
        service.c_str(), chassisObjectName.c_str(), propertyIface, "Get");
    method.append(chassisIface, "CurrentPowerState");
    auto result = bus.call(method);

    std::variant<std::string> state;
    result.read(state);

    return Chassis::PowerState::On ==
           Chassis::convertPowerStateFromString(std::get<std::string>(state));
}

void Handler::handlePowerEvent(PowerEvent powerEventType)
{
    std::string objPathName;
    std::string dbusIfaceName;
    std::string transitionName;
    std::variant<Host::Transition, Chassis::Transition> transition;

    size_t hostNumber = 0;
    auto isMultiHostSystem = isMultiHost();
    if (isMultiHostSystem)
    {
        hostNumber = getHostSelectorValue();
        lg2::info("Multi host system detected : {POSITION}", "POSITION",
                  hostNumber);
    }

    std::string hostNumStr = std::to_string(hostNumber);

    // ignore  power and reset button events if BMC is selected.
    if (isMultiHostSystem && (hostNumber == BMC_POSITION) &&
        (powerEventType != PowerEvent::longPowerPressed))
    {
        lg2::info(
            "handlePowerEvent : BMC selected on multihost system. ignoring power and reset button events...");
        return;
    }

    switch (powerEventType)
    {
        case PowerEvent::powerReleased:
        {
            objPathName = HOST_STATE_OBJECT_NAME + hostNumStr;
            dbusIfaceName = hostIface;
            transitionName = "RequestedHostTransition";

            transition = Host::Transition::On;

            if (poweredOn(hostNumber))
            {
                transition = Host::Transition::Off;
            }
            lg2::info("handlePowerEvent : handle power button press ");

            break;
        }
        case PowerEvent::longPowerPressed:
        {
            dbusIfaceName = chassisIface;
            transitionName = "RequestedPowerTransition";
            objPathName = CHASSIS_STATE_OBJECT_NAME + hostNumStr;
            transition = Chassis::Transition::Off;

            /*  multi host system :
                    hosts (1 to N) - host shutdown
                    bmc (0) - sled cycle
                single host system :
                    host(0) - host shutdown
            */
            if (isMultiHostSystem && (hostNumber == BMC_POSITION))
            {
#if CHASSIS_SYSTEM_RESET_ENABLED
                objPathName = CHASSISSYSTEM_STATE_OBJECT_NAME + hostNumStr;
                transition = Chassis::Transition::PowerCycle;
#else
                return;
#endif
            }
            else if (!poweredOn(hostNumber))
            {
                lg2::info("Power is off so ignoring long power button press");
                return;
            }
            lg2::info("handlePowerEvent : handle long power button press");

            break;
        }

        case PowerEvent::resetReleased:
        {
            objPathName = HOST_STATE_OBJECT_NAME + hostNumStr;
            dbusIfaceName = hostIface;
            transitionName = "RequestedHostTransition";

            if (!poweredOn(hostNumber))
            {
                lg2::info("Power is off so ignoring reset button press");
                return;
            }

            lg2::info("Handling reset button press");
            transition = Host::Transition::Reboot;
            break;
        }
        default:
        {
            lg2::error("{EVENT} is invalid power event. skipping...", "EVENT",
                       static_cast<std::underlying_type_t<PowerEvent>>(
                           powerEventType));

            return;
        }
    }
    auto service = getService(objPathName.c_str(), dbusIfaceName);
    auto method = bus.new_method_call(service.c_str(), objPathName.c_str(),
                                      propertyIface, "Set");
    method.append(dbusIfaceName, transitionName, transition);
    bus.call(method);
}
void Handler::powerReleased(sdbusplus::message_t& /* msg */)
{
    try
    {
#if POWER_BUTTON_AUX_CYCLE_TIME_MS > 0
        if (cancelPowerHold())
        {
            return;
        }
#endif
        handlePowerEvent(PowerEvent::powerReleased);
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Failed power state change on a power button press: {ERROR}",
                   "ERROR", e);
    }
}
void Handler::longPowerPressed(sdbusplus::message_t& /* msg */)
{
    try
    {
#if POWER_BUTTON_AUX_CYCLE_TIME_MS > 0
        if (cancelPowerHold())
        {
            return;
        }
#endif
        handlePowerEvent(PowerEvent::longPowerPressed);
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Failed powering off on long power button press: {ERROR}",
                   "ERROR", e);
    }
}

void Handler::resetReleased(sdbusplus::message_t& /* msg */)
{
    try
    {
        handlePowerEvent(PowerEvent::resetReleased);
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Failed power state change on a reset button press: {ERROR}",
                   "ERROR", e);
    }
}

#if POWER_BUTTON_AUX_CYCLE_TIME_MS > 0
void Handler::startPowerHold()
{
    if (powerButtonHeld)
    {
        return;
    }
    powerButtonHeld = true;
    powerHoldTimer.expires_after(
        std::chrono::milliseconds(POWER_BUTTON_AUX_CYCLE_TIME_MS));
    powerHoldTimer.async_wait([this](const boost::system::error_code& error) {
        if (error)
        {
            return;
        }
        requestAuxCycle();
    });
}

bool Handler::cancelPowerHold()
{
    if (!powerButtonHeld)
    {
        return false;
    }
    powerButtonHeld = false;
    // Zero means expiry already ran or its successful callback is queued.
    // Let that callback request AUX and suppress the normal release action.
    return powerHoldTimer.cancel() == 0;
}

namespace
{

void requestAuxCycleAfterLookup(
    sdbusplus::asio::connection& bus, const std::string& path,
    const boost::system::error_code& error,
    const std::map<std::string, std::vector<std::string>>& services)
{
    if (error)
    {
        lg2::error("Power-button AUX service lookup failed: {ERROR}", "ERROR",
                   error.message());
        return;
    }
    if (services.empty())
    {
        lg2::error("No chassis service for power-button AUX cycle");
        return;
    }
    try
    {
        bus.async_method_call(
            [](const boost::system::error_code& error) {
                if (error)
                {
                    lg2::error("Power-button AUX cycle request failed: {ERROR}",
                               "ERROR", error.message());
                }
            },
            services.begin()->first, path, propertyIface, "Set", chassisIface,
            "RequestedAuxPowerTransition",
            std::variant<std::string>(
                "xyz.openbmc_project.State.Chassis.Transition.AuxPowerCycle"));
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Power-button AUX cycle request failed: {ERROR}", "ERROR",
                   e.what());
    }
}

} // namespace

void Handler::requestAuxCycle()
{
    try
    {
        // Use the existing AUX sequencing and admission policy in
        // power-control, without blocking button dispatch on either reply.
        std::string path = std::string(CHASSIS_STATE_OBJECT_NAME) + "0";
        std::function<void(
            const boost::system::error_code&,
            const std::map<std::string, std::vector<std::string>>&)>
            callback = std::bind_front(requestAuxCycleAfterLookup,
                                       std::ref(bus), path);
        bus.async_method_call(std::move(callback), mapperService, mapperObjPath,
                              mapperIface, "GetObject", path,
                              std::vector<std::string>{chassisIface});
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Power-button AUX service lookup failed: {ERROR}", "ERROR",
                   e.what());
    }
}
#endif

void Handler::idOffPressed(sdbusplus::message_t& /* msg */)
{
    setLedGroupAsserted(ID_LED_GROUP, false);
}

void Handler::idReleased(sdbusplus::message_t& /* msg */)
{
    std::string groupPath{ledGroupBasePath};
    groupPath += ID_LED_GROUP;

    auto service = getService(groupPath, ledGroupIface);

    if (service.empty())
    {
        lg2::info("No found {GROUP} during ID button press:", "GROUP",
                  groupPath);
        return;
    }

    try
    {
        auto method = bus.new_method_call(service.c_str(), groupPath.c_str(),
                                          propertyIface, "Get");
        method.append(ledGroupIface, "Asserted");
        auto result = bus.call(method);

        std::variant<bool> state;
        result.read(state);

        state = !std::get<bool>(state);

        lg2::info(
            "Changing ID LED group state on ID LED press, GROUP = {GROUP}, STATE = {STATE}",
            "GROUP", groupPath, "STATE", std::get<bool>(state));

        method = bus.new_method_call(service.c_str(), groupPath.c_str(),
                                     propertyIface, "Set");

        method.append(ledGroupIface, "Asserted", state);
        result = bus.call(method);
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Error toggling ID LED group on ID button press: {ERROR}",
                   "ERROR", e);
    }
}

#if HAVE_UID_RESET_SUPPORT
namespace
{

void eventLog(sdbusplus::bus_t& bus, const std::string& message,
              const std::string& severity)
{
    try
    {
        auto method = bus.new_method_call(
            "xyz.openbmc_project.Logging", "/xyz/openbmc_project/logging",
            "xyz.openbmc_project.Logging.Create", "Create");
        std::map<std::string, std::string> additionalData;
        method.append(message, severity, additionalData);
        bus.call(method);
    }
    catch (const std::exception& e)
    {
        lg2::error("Failed to generate event log: {ERROR}", "ERROR", e.what());
    }
}

static void logPasswordResetEvent(sdbusplus::asio::connection& bus,
                                  const std::string& message,
                                  const std::string& severity)
{
    try
    {
        bus.async_method_call(
            [](const boost::system::error_code& ec) {
                if (ec)
                {
                    lg2::error("Failed to generate event log: {ERROR}", "ERROR",
                               ec.message());
                }
            },
            "xyz.openbmc_project.Logging", "/xyz/openbmc_project/logging",
            "xyz.openbmc_project.Logging.Create", "Create", message, severity,
            std::map<std::string, std::string>{});
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Failed to generate event log: {ERROR}", "ERROR", e.what());
    }
}

void factoryReset(sdbusplus::bus_t& bus)
{
    int val = std::system("fw_setenv openbmconce factory-reset");
    if (val == 0)
    {
        lg2::info("Factory Reset successfully using UID button press");
        eventLog(bus, "Factory Reset successfully using UID button press",
                 "xyz.openbmc_project.Logging.Entry.Level.Informational");
        auto ret = std::system("reboot");
        if (ret != 0)
        {
            lg2::error("Reboot failed after factory reset was armed");
            eventLog(bus, "Reboot failed after factory reset was armed",
                     "xyz.openbmc_project.Logging.Entry.Level.Error");
        }
    }
    else
    {
        lg2::error("Error during Factory Reset");
        eventLog(bus, "Error during Factory Reset",
                 "xyz.openbmc_project.Logging.Entry.Level.Error");
    }
}

// PAM conversation function used to feed the new password to the PAM stack.
int pamFunctionConversation(int numMsg, const struct pam_message** msg,
                            struct pam_response** resp, void* appdataPtr)
{
    if ((appdataPtr == nullptr) || (msg == nullptr) || (resp == nullptr))
    {
        return PAM_CONV_ERR;
    }

    if (numMsg <= 0 || numMsg >= PAM_MAX_NUM_MSG)
    {
        return PAM_CONV_ERR;
    }

    auto msgCount = static_cast<size_t>(numMsg);
    auto messages = std::span(msg, msgCount);

    for (size_t i = 0; i < msgCount; ++i)
    {
        /* Ignore all PAM messages except prompting for hidden input */
        if (messages[i]->msg_style != PAM_PROMPT_ECHO_OFF)
        {
            continue;
        }

        /* Assume PAM is only prompting for the password as hidden input */
        /* Allocate memory only when PAM_PROMPT_ECHO_OFF is encountered */

        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        char* appPass = reinterpret_cast<char*>(appdataPtr);
        // Buffer size including the trailing NUL terminator.
        size_t appPassSize = std::strlen(appPass) + 1;

        if (appPassSize > PAM_MAX_RESP_SIZE)
        {
            return PAM_CONV_ERR;
        }
        // Ideally we'd like to avoid using malloc here, but because we're
        // passing off ownership of this to a C application, there aren't a lot
        // of sane ways to avoid it.

        // NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
        void* passPtr = malloc(appPassSize);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        char* pass = reinterpret_cast<char*>(passPtr);
        if (pass == nullptr)
        {
            return PAM_BUF_ERR;
        }

        std::strncpy(pass, appPass, appPassSize);

        // NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
        void* ptr = calloc(msgCount, sizeof(struct pam_response));
        if (ptr == nullptr)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-no-malloc)
            free(pass);
            return PAM_BUF_ERR;
        }

        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        *resp = reinterpret_cast<pam_response*>(ptr);

        // Create the span only after *resp points at the freshly allocated
        // array, otherwise it would reference unallocated memory.
        auto responses = std::span(*resp, msgCount);
        responses[i].resp = pass;

        return PAM_SUCCESS;
    }

    return PAM_CONV_ERR;
}

int pamUpdatePassword(const std::string& username, const std::string& password)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    char* passStrNoConst = const_cast<char*>(password.c_str());
    const struct pam_conv localConversation = {pamFunctionConversation,
                                               passStrNoConst};
    pam_handle_t* localAuthHandle = nullptr; // this gets set by pam_start

    int retval = pam_start("passwordreset", username.c_str(),
                           &localConversation, &localAuthHandle);
    if (retval != PAM_SUCCESS)
    {
        return retval;
    }

    retval = pam_chauthtok(localAuthHandle, PAM_SILENT);
    if (retval != PAM_SUCCESS)
    {
        pam_end(localAuthHandle, retval);
        return retval;
    }

    return pam_end(localAuthHandle, PAM_SUCCESS);
}

static std::optional<std::string> loadUidResetPassword()
{
#if UID_RESET_RUNTIME
    const char* credentialsDirectory = std::getenv("CREDENTIALS_DIRECTORY");
    if (credentialsDirectory == nullptr || *credentialsDirectory == '\0')
    {
        return std::nullopt;
    }

    const auto path =
        std::filesystem::path(credentialsDirectory) / "uid-reset-password";
    std::ifstream input(path, std::ios::binary);
    std::string password(PAM_MAX_RESP_SIZE, '\0');
    input.read(password.data(), static_cast<std::streamsize>(password.size()));
    const auto size = input.gcount();
    if (input.bad() || size <= 0 || size >= PAM_MAX_RESP_SIZE)
    {
        return std::nullopt;
    }

    password.resize(static_cast<std::size_t>(size));
    if (password.find('\0') != std::string::npos)
    {
        return std::nullopt;
    }
    return password;
#else
    return std::string(PASSWORD);
#endif
}

static std::optional<pid_t> expirePassword(std::string account)
{
    char program[] = "passwd";
    char expire[] = "--expire";
    char endOptions[] = "--";
    char* const args[] = {program, expire, endOptions, account.data(), nullptr};

    pid_t child{};
    if (posix_spawnp(&child, program, nullptr, nullptr, args, environ) != 0)
    {
        return std::nullopt;
    }
    return child;
}

} // namespace
#endif

bool Handler::setLedGroupAsserted(const std::string& group, bool asserted)
{
    std::string groupPath{ledGroupBasePath};
    groupPath += group;

    std::string service;
    try
    {
        service = getService(groupPath, ledGroupIface);
    }
    catch (const sdbusplus::exception::exception&)
    {
        // Missing LED groups are optional on some platforms.
    }

    if (service.empty())
    {
        lg2::info("LED group {GROUP} not found, skipping", "GROUP", groupPath);
        return false;
    }

    try
    {
        auto method = bus.new_method_call(service.c_str(), groupPath.c_str(),
                                          propertyIface, "Set");
        method.append(ledGroupIface, "Asserted", std::variant<bool>(asserted));
        bus.call(method);
        return true;
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error(
            "Failed to set Asserted on LED group, GROUP = {GROUP}, STATE = {STATE}, ERROR = {ERROR}",
            "GROUP", groupPath, "STATE", asserted, "ERROR", e);
        return false;
    }
}

#if HAVE_UID_RESET_SUPPORT
void Handler::hintResetPending(std::chrono::milliseconds duration)
{
    lg2::info(
        "Hinting pending reset: turning off LED group {IDGROUP} and asserting {HINTGROUP}",
        "IDGROUP", std::string(ID_LED_GROUP), "HINTGROUP",
        std::string(UID_RESET_HINT_LED_GROUP));

    // led-manager skips Blink -> Blink, so identify must go first or the hint
    // silently keeps identify's period. Not restored afterwards.
    setLedGroupAsserted(ID_LED_GROUP, false);

    if (!setLedGroupAsserted(UID_RESET_HINT_LED_GROUP, true))
    {
        // No hint LED to show: don't delay the reset.
        return;
    }

    std::this_thread::sleep_for(duration);
    setLedGroupAsserted(UID_RESET_HINT_LED_GROUP, false);
}

void Handler::idPressedLong(sdbusplus::message_t& msg)
{
    if (!uidResetPolicy)
    {
        return;
    }

    try
    {
        const char* sender = msg.get_sender();
        if (sender == nullptr)
        {
            return;
        }

        uint64_t milliseconds = 0;
        msg.read(milliseconds);
        if (milliseconds < static_cast<uint64_t>(UID_PASSWORD_RESET_TIME_MSEC))
        {
            return;
        }

        // Directed signals can bypass the message bus match rule.
        std::function<void(const boost::system::error_code&,
                           const std::string&)>
            callback = std::bind_front(&Handler::uidOwnerResolved, this,
                                       std::string(sender), milliseconds);
        bus.async_method_call(std::move(callback), "org.freedesktop.DBus",
                              "/org/freedesktop/DBus", "org.freedesktop.DBus",
                              "GetNameOwner", buttonsService);
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Failed to read UID button long press: {ERROR}", "ERROR",
                   e.what());
    }
}

void Handler::uidOwnerResolved(const std::string& sender, uint64_t milliseconds,
                               const boost::system::error_code& ec,
                               const std::string& owner)
{
    if (ec)
    {
        lg2::error("Failed to verify UID button signal sender: {ERROR}",
                   "ERROR", ec.message());
        return;
    }
    if (owner == sender)
    {
        dispatchUidReset(milliseconds);
    }
}

void Handler::dispatchUidReset(uint64_t milliseconds)
{
    if (passwordExpiryChild != 0)
    {
        lg2::info("Ignoring UID reset while password expiry is pending");
        return;
    }

    try
    {
        if (milliseconds >= static_cast<uint64_t>(UID_FACTORY_RESET_TIME_MSEC))
        {
            lg2::info("UID button held {MSEC}ms: performing factory reset",
                      "MSEC", milliseconds);
            hintResetPending(
                std::chrono::milliseconds(UID_FACTORY_RESET_HINT_MSEC));
            factoryReset(bus);
        }
        else
        {
            const auto password = loadUidResetPassword();
            if (!password)
            {
                lg2::error(
                    "UID password reset credential is missing or invalid");
                logPasswordResetEvent(
                    bus, "UID password reset credential is missing or invalid",
                    "xyz.openbmc_project.Logging.Entry.Level.Error");
                return;
            }

            lg2::info("UID button held {MSEC}ms: performing password reset",
                      "MSEC", milliseconds);
            hintResetPending(
                std::chrono::milliseconds(UID_PASSWORD_RESET_HINT_MSEC));
            passwordReset(*password);
        }
    }
    catch (const sdbusplus::exception::exception& e)
    {
        lg2::error("Exception handling UID button long press: {ERROR}", "ERROR",
                   e.what());
    }
}

void Handler::passwordReset(const std::string& password)
{
    const int ret = pamUpdatePassword(uidResetPolicy->account, password);
    if (ret != PAM_SUCCESS)
    {
        lg2::error("Failed to reset password: {RET}", "RET", ret);
        logPasswordResetEvent(bus,
                              "Failed to reset password using UID button press",
                              "xyz.openbmc_project.Logging.Entry.Level.Error");
        return;
    }

    if (!uidResetPolicy->expireAfterReset)
    {
        reportPasswordResetSuccess();
        return;
    }

    const auto child = expirePassword(uidResetPolicy->account);
    if (!child)
    {
        reportPasswordExpiry(false);
        return;
    }

    passwordExpiryChild = *child;
    waitForPasswordExpiry();
}

void Handler::waitForPasswordExpiry()
{
    passwordExpirySignals.async_wait(
        std::bind_front(&Handler::passwordExpiryExited, this));
}

void Handler::passwordExpiryExited(const boost::system::error_code& ec,
                                   int /* signal */)
{
    if (ec)
    {
        lg2::error("Failed to receive password expiry status: {ERROR}", "ERROR",
                   ec.message());
        return;
    }

    int status{};
    pid_t waited{};
    do
    {
        waited = waitpid(passwordExpiryChild, &status, WNOHANG);
    } while (waited == -1 && errno == EINTR);

    if (waited == 0)
    {
        // SIGCHLD can also come from other subprocesses or a stopped child.
        waitForPasswordExpiry();
        return;
    }

    const bool expired = waited == passwordExpiryChild && WIFEXITED(status) &&
                         WEXITSTATUS(status) == 0;
    passwordExpiryChild = 0;
    reportPasswordExpiry(expired);
}

void Handler::reportPasswordExpiry(bool expired)
{
    if (!expired)
    {
        lg2::error("Password reset succeeded but password expiry failed");
        logPasswordResetEvent(
            bus, "Password reset succeeded but password expiry failed",
            "xyz.openbmc_project.Logging.Entry.Level.Error");
        return;
    }
    reportPasswordResetSuccess();
}

void Handler::reportPasswordResetSuccess()
{
    lg2::info("Password reset successfully using UID button press");
    logPasswordResetEvent(
        bus, "Password reset successfully using UID button press",
        "xyz.openbmc_project.Logging.Entry.Level.Informational");
}

#endif // HAVE_UID_RESET_SUPPORT
} // namespace button
} // namespace phosphor
