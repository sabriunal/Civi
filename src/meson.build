add_project_arguments(
  '-DAPP_ID="@0@"'.format(app_id),
  '-DVERSION="@0@"'.format(meson.project_version()),
  '-DLOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')),
  '-DQT_NO_KEYWORDS',
  '-DQT_NO_CAST_FROM_BYTEARRAY',
  language: 'cpp',
)

source_dir = include_directories('.')
resources = qt.compile_resources(sources: 'civi.qrc')

# Everything that needs no interface
core = static_library(
  'civi-core',
  'core/diff.cpp',
  'core/git.cpp',
  'core/history.cpp',
  'core/i18n.cpp',
  'core/languages.cpp',
  'core/repository.cpp',
  'core/sandbox.cpp',
  'core/status.cpp',
  dependencies: qt_core,
)
core_dep = declare_dependency(link_with: core, include_directories: source_dir, dependencies: qt_core)

ui = static_library(
  'civi-ui',
  'ui/application.cpp',
  'ui/askpass.cpp',
  'ui/authorpicture.cpp',
  'ui/backend.cpp',
  'ui/commitfilemodel.cpp',
  'ui/commitgraph.cpp',
  'ui/commitmodel.cpp',
  'ui/committreemodel.cpp',
  'ui/diffhighlighter.cpp',
  'ui/difflines.cpp',
  'ui/diffsource.cpp',
  'ui/filebrowser.cpp',
  'ui/filefilter.cpp',
  'ui/filemodel.cpp',
  'ui/historycontroller.cpp',
  'ui/submodulecontroller.cpp',
  'ui/images.cpp',
  'ui/imageview.cpp',
  'ui/language.cpp',
  'ui/messagehighlighter.cpp',
  'ui/remotecontroller.cpp',
  'ui/repositorycontroller.cpp',
  'ui/spelling.cpp',
  qt.compile_moc(
    headers: [
      'ui/askpass.h',
      'ui/authorpicture.h',
      'ui/backend.h',
      'ui/commitfilemodel.h',
      'ui/commitgraph.h',
      'ui/commitmodel.h',
      'ui/committreemodel.h',
      'ui/diffhighlighter.h',
      'ui/difflines.h',
      'ui/diffsource.h',
      'ui/filebrowser.h',
      'ui/filefilter.h',
      'ui/filemodel.h',
      'ui/historycontroller.h',
      'ui/submodulecontroller.h',
      'ui/imageview.h',
      'ui/messagehighlighter.h',
      'ui/remotecontroller.h',
      'ui/repositorycontroller.h',
    ],
    dependencies: qt_ui,
    include_directories: source_dir,
  ),
  include_directories: source_dir,
  dependencies: [qt_ui, kde, civit],
)
ui_dep = declare_dependency(link_with: ui, sources: resources, dependencies: [core_dep, qt_ui, kde, civit])

executable('civi', 'main.cpp', dependencies: ui_dep, install: true)
