project(
  'civi',
  'cpp',
  version: '0.5.2',
  license: 'GPL-3.0-or-later',
  meson_version: '>= 1.3.0',
  default_options: ['cpp_std=c++23', 'warning_level=2', 'buildtype=debugoptimized'],
)

# GCC 16 warns about what a designated initializer leaves out, which is what they are for.
add_project_arguments('-Wno-missing-field-initializers', language: 'cpp')

app_id = 'io.github.sabriunal.Civi'
i18n = import('i18n')
qt = import('qt6')

qt_core = dependency('qt6', modules: ['Core', 'DBus'])
qt_ui = dependency('qt6', modules: ['Core', 'Concurrent', 'Gui', 'Network', 'Widgets', 'Qml', 'Quick'])
# KDE Frameworks only come with files for CMake.
kde = [
  dependency('KF6ColorScheme', method: 'cmake', modules: ['KF6::ColorScheme']),
  dependency('KF6Config', method: 'cmake', modules: ['KF6::ConfigCore']),
  dependency('KF6CoreAddons', method: 'cmake', modules: ['KF6::CoreAddons']),
  dependency('KF6Sonnet', method: 'cmake', modules: ['KF6::SonnetCore']),
  dependency('KF6SyntaxHighlighting', method: 'cmake', modules: ['KF6::SyntaxHighlighting']),
  dependency('KF6WidgetsAddons', method: 'cmake', modules: ['KF6::WidgetsAddons']),
]

# The color themes, a submodule of git
civit = subproject('civit').get_variable('civit_dep')

install_data('LICENSE', install_dir: get_option('datadir') / 'licenses' / 'civi')

subdir('data')
subdir('src')
subdir('tests')
subdir('po')
