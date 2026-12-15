project(
    'phosphor-buttons',
    'cpp',
    version: '1.0.0',
    meson_version: '>=1.1.1',
    default_options: ['warning_level=3', 'werror=true', 'cpp_std=c++23'],
)

conf_data = configuration_data()
conf_data.set_quoted(
    'POWER_DBUS_OBJECT_NAME',
    '/xyz/openbmc_project/Chassis/Buttons/Power0',
)
conf_data.set_quoted(
    'RESET_DBUS_OBJECT_NAME',
    '/xyz/openbmc_project/Chassis/Buttons/Reset0',
)
conf_data.set_quoted(
    'ID_DBUS_OBJECT_NAME',
    '/xyz/openbmc_project/Chassis/Buttons/ID0',
)
conf_data.set_quoted(
    'HS_DBUS_OBJECT_NAME',
    '/xyz/openbmc_project/Chassis/Buttons/HostSelector',
)
conf_data.set_quoted('GPIO_BASE_LABEL_NAME', '1e780000.gpio')
conf_data.set_quoted(
    'CHASSIS_STATE_OBJECT_NAME',
    '/xyz/openbmc_project/state/chassis',
)
conf_data.set_quoted(
    'CHASSISSYSTEM_STATE_OBJECT_NAME',
    '/xyz/openbmc_project/state/chassis_system',
)
conf_data.set_quoted('HOST_STATE_OBJECT_NAME', '/xyz/openbmc_project/state/host')
conf_data.set_quoted('ID_LED_GROUP', get_option('id-led-group'))

conf_data.set(
    'POWER_BUTTON_AUX_CYCLE_TIME_MS',
    get_option('power-button-aux-cycle-time-ms'),
)
conf_data.set_quoted(
    'ID_OFF_DBUS_OBJECT_NAME',
    '/xyz/openbmc_project/Chassis/Buttons/IDOff0',
)
conf_data.set('LONG_PRESS_TIME_MS', get_option('long-press-time-ms'))
conf_data.set('LOOKUP_GPIO_BASE', get_option('lookup-gpio-base').enabled())

uid_mode = get_option('uid-button-function')
uid_legacy = uid_mode == 'enabled' or (
    uid_mode == 'auto'
    and not get_option('auto_features').disabled()
)
uid_runtime = uid_mode == 'runtime'
uid_support = uid_legacy or uid_runtime

conf_data.set10('HAVE_UID_RESET_SUPPORT', uid_support)
conf_data.set10('UID_RESET_RUNTIME', uid_runtime)
if uid_runtime
    conf_data.set_quoted(
        'UID_RESET_POLICY_PATH',
        get_option('prefix') / get_option('datadir') / 'phosphor-buttons' / 'uid-reset.json',
    )
endif
uid_password_reset_time = get_option('uid-password-reset-time')
uid_factory_reset_time = get_option('uid-factory-reset-time')
uid_password_reset_hint_time = get_option('uid-password-reset-hint-ms')
uid_factory_reset_hint_time = get_option('uid-factory-reset-hint-ms')
if uid_support
    if uid_password_reset_time <= 0 or uid_factory_reset_time <= 0
        error('UID reset thresholds must be > 0 ms')
    endif
    if uid_password_reset_time >= uid_factory_reset_time
        error('uid-password-reset-time must be less than uid-factory-reset-time')
    endif
    if get_option('uid-reset-hint') == ''
        error('uid-reset-hint must be set when uid-button-function is enabled')
    endif
    if uid_password_reset_hint_time <= 0 or uid_factory_reset_hint_time <= 0
        error('UID reset hint durations must be > 0 ms')
    endif
endif
if uid_legacy
    if get_option('username') == ''
        error('username must be set for legacy UID recovery')
    endif
    if get_option('password') == ''
        error('password must be set for legacy UID recovery')
    endif
    # Keep legacy credentials out of compiler arguments and compile databases.
    conf_data.set_quoted('USERNAME', get_option('username'))
    conf_data.set_quoted('PASSWORD', get_option('password'))
    conf_data.set10('UID_RESET_EXPIRE_PASSWORD', get_option('expire-password'))
endif
conf_data.set('UID_PASSWORD_RESET_TIME_MSEC', uid_password_reset_time)
conf_data.set('UID_FACTORY_RESET_TIME_MSEC', uid_factory_reset_time)

# Blink rate comes from the group's Period in the platform led.yaml.
conf_data.set_quoted('UID_RESET_HINT_LED_GROUP', get_option('uid-reset-hint'))
conf_data.set('UID_PASSWORD_RESET_HINT_MSEC', uid_password_reset_hint_time)
conf_data.set('UID_FACTORY_RESET_HINT_MSEC', uid_factory_reset_hint_time)

configure_file(output: 'config.h', configuration: conf_data)

sdbusplus_dep = dependency('sdbusplus')
phosphor_dbus_interfaces_dep = dependency('phosphor-dbus-interfaces')
phosphor_logging_dep = dependency('phosphor-logging')
gpioplus_dep = dependency('gpioplus')
libgpiod_dep = dependency('libgpiodcxx')

cpp = meson.get_compiler('cpp')
if cpp.has_header_symbol(
    'nlohmann/json.hpp',
    'nlohmann::json::string_t',
    required: false,
)
    nlohmann_json_dep = declare_dependency()
else
    nlohmann_json_dep = dependency('nlohmann-json')
endif

deps = [
    sdbusplus_dep,
    phosphor_dbus_interfaces_dep,
    phosphor_logging_dep,
    nlohmann_json_dep,
    gpioplus_dep,
    libgpiod_dep,
]

sources_buttons = [
    'src/gpio.cpp',
    'src/hostSelector_switch.cpp',
    'src/id_button.cpp',
    'src/id_off_button.cpp',
    'src/main.cpp',
    'src/power_button.cpp',
    'src/reset_button.cpp',
]

sources_handler = ['src/button_handler_main.cpp', 'src/button_handler.cpp']

handler_deps = deps
if uid_support
    sources_buttons += ['src/uid_reset_policy.cpp']
    sources_handler += ['src/uid_reset_policy.cpp']
    handler_deps += dependency('pam', required: true)
endif

executable(
    'buttons',
    sources_buttons,
    implicit_include_directories: true,
    include_directories: ['inc'],
    dependencies: deps,
    install: true,
    install_dir: get_option('bindir'),
)

executable(
    'button-handler',
    sources_handler,
    implicit_include_directories: true,
    include_directories: ['inc'],
    dependencies: handler_deps,
    install: true,
    install_dir: get_option('bindir'),
)

systemd = dependency('systemd')
systemd_system_unit_dir = systemd.get_variable(
    pkgconfig: 'systemdsystemunitdir',
    pkgconfig_define: ['prefix', get_option('prefix')],
)

handler_service_config = configuration_data()
handler_service_config.set(
    'UID_RESET_CREDENTIAL',
    uid_runtime ? 'LoadCredential=uid-reset-password' : '',
)
configure_file(
    input: 'service_files/phosphor-button-handler.service.in',
    output: 'phosphor-button-handler.service',
    configuration: handler_service_config,
    install_dir: systemd_system_unit_dir,
)

configure_file(
    input: 'service_files/xyz.openbmc_project.Chassis.Buttons.service',
    output: 'xyz.openbmc_project.Chassis.Buttons.service',
    copy: true,
    install_dir: systemd_system_unit_dir,
)

# PAM stack used by the UID button password reset.
if uid_support
    install_data(
        'service_files/passwordreset',
        install_dir: get_option('sysconfdir') / 'pam.d',
    )
endif

if not meson.is_cross_build()
    test(
        'uid-hold',
        executable(
            'uid-hold-test',
            'test/uid_hold_test.cpp',
            include_directories: ['inc'],
        ),
    )
endif
