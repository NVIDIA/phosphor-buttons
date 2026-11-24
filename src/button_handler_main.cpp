#include "button_handler.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/asio/connection.hpp>

#include <cstdlib>
#include <exception>
#include <memory>

int main(void)
try
{
    boost::asio::io_context io;
    auto bus = std::make_shared<sdbusplus::asio::connection>(io);
    phosphor::button::Handler handler{*bus, io};
    io.run();
    return 0;
}
catch (const std::exception& e)
{
    lg2::error("button-handler terminated by exception: {ERR}", "ERR",
               e.what());
    return EXIT_FAILURE;
}
catch (...)
{
    lg2::error("button-handler terminated by unknown non-std exception");
    return EXIT_FAILURE;
}
