test(
    'uid-hold',
    executable(
        'uid-hold-test',
        'uid_hold_test.cpp',
        include_directories: ['../inc'],
    ),
)

# Exercise UID recovery even when the native build uses the disabled default.
uid_test_config = configuration_data()
uid_test_config.set(
    'GPIO_BASE_LABEL_NAME',
    conf_data.get('GPIO_BASE_LABEL_NAME'),
)
uid_test_config.set('ID_DBUS_OBJECT_NAME', conf_data.get('ID_DBUS_OBJECT_NAME'))
uid_test_config.set('LOOKUP_GPIO_BASE', conf_data.get('LOOKUP_GPIO_BASE'))
uid_test_config.set('UID_PASSWORD_RESET_TIME_MSEC', 30000)
uid_test_config.set10('HAVE_UID_RESET_SUPPORT', true)
configure_file(output: 'config.h', configuration: uid_test_config)

dbus_run_session = find_program('dbus-run-session')
id_button_test = executable(
    'id-button-test',
    'id_button_test.cpp',
    '../src/gpio.cpp',
    '../src/id_button.cpp',
    include_directories: ['../inc'],
    dependencies: deps,
)

test('id-button-signals', dbus_run_session, args: ['--', id_button_test])
