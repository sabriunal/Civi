test_core = dependency('qt6', modules: ['Test'])
# The user's own configuration must not matter, and git wants an author.
test_env = {
  'LANGUAGE': 'en',
  'GIT_CONFIG_GLOBAL': '/dev/null',
  'GIT_CONFIG_NOSYSTEM': '1',
  'GIT_AUTHOR_NAME': 'Test',
  'GIT_AUTHOR_EMAIL': 'test@example.org',
  'GIT_COMMITTER_NAME': 'Test',
  'GIT_COMMITTER_EMAIL': 'test@example.org',
}

foreach name : ['coretest', 'potest']
  source = name + '.cpp'
  program = executable(
    name,
    source,
    qt.compile_moc(sources: source, dependencies: test_core, include_directories: source_dir),
    cpp_args: '-DSOURCE_ROOT="@0@"'.format(meson.project_source_root()),
    dependencies: [core_dep, test_core],
  )
  test(name, program, env: test_env)
endforeach

if get_option('ui_tests')
  uitest = executable(
    'uitest',
    'uitest.cpp',
    qt.compile_moc(sources: 'uitest.cpp', dependencies: test_core, include_directories: source_dir),
    dependencies: [ui_dep, test_core],
  )
  ui_env = test_env + {'QT_QPA_PLATFORM': 'offscreen', 'QT_QUICK_BACKEND': 'software'}
  # Each in a process of its own, so that they run beside each other
  foreach name : [
    'browsingWhileWriting',
    'copying',
    'filteringFiles',
    'coloringCode',
    'coloringLongChanges',
    'stagingLines',
    'copyingToTheMessage',
    'selectingLines',
    'selectingSeveralFiles',
    'selectingWithTheMouse',
    'shortcutsOfTheMenu',
    'shortcutsAfterTheMenu',
    'messagesOfEarlierCommits',
    'drafts',
    'stagingAndCommitting',
    'stagingOneAfterTheOther',
    'failedCommitKeepsTheMessage',
    'history',
    'browsingFiles',
    'blame',
    'periodOfTheHistory',
    'filesStayUnfolded',
    'goingToTheLastFile',
    'longHistory',
    'splitView',
    'aheadAndBehind',
    'branchesOfRemotes',
    'upstreamAndRemoteDeletion',
    'branches',
    'mergeWithConflicts',
    'cherryPick',
    'parentsOfAMerge',
    'remotes',
    'stash',
    'missingSshKeys',
    'remoteWithPassword',
    'pullRequestAfterPushing',
    'pullAndClone',
    'optionsForChanges',
    'pictures',
    'submodules',
    'changesBesideTheMessageAreRemembered',
    'linesBesideTheMessage',
    'spelling',
    'limitsOfEarlierMessages',
    'datesAsChosen',
    'optionsOfTheHistory',
    'colorsAndFontOfTheCode',
    'changesOfOtherPrograms',
    'picturesOfAuthors',
    'columnsOfTheHistory',
    'manyBranchesOfACommit',
    'hidingTheCommit',
    'mainlineAndHead',
    'splitInTheWindowOfTheMessage',
    'commitBesideTheList',
    'settingsAreReset',
    'languageFromTheSettings',
    'toolBar',
    'buttonsBelowTheDiff',
    'themesInWelcomeMenu',
    'backAndDefaultView',
    'dialogs',
    'authorDetails',
    'severalWindows',
    'startingWithARepository',
    'noChangesOnlyWhenRead',
    'allChangesOfAGroup',
    'openingTheFolder',
    'recentRepositories',
    'searchingRepositories',
    'barBelowTheMessage',
    'toolBarOfTheMessage',
    'nothingToCommit',
    'screenshot',
  ]
    # It measures time, and Meson fills all freed memory, which takes long with glibc 2.44.
    more_env = name == 'coloringLongChanges' ? {'MALLOC_PERTURB_': '0'} : {}
    test('uitest ' + name, uitest, args: name, env: ui_env + more_env, timeout: 60)
  endforeach
  test('uitest textsOfTheLibraries', uitest, args: 'textsOfTheLibraries', env: ui_env + {'LANGUAGE': 'tr', 'LANG': 'tr_TR.UTF-8'}, timeout: 60)

  # tools/screenshots.sh runs it.
  executable('screenshots', 'screenshots.cpp', dependencies: [ui_dep, test_core, dependency('qt6', modules: ['DBus'])])
endif
