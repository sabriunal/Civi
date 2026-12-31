# Development notes

Notes for everyone who works on Civi, people and coding agents alike. Civi follows the
structure and conventions of its sibling Caki. Update this file when a change makes a line untrue.

## Decisions to keep

- C++ and Qt 6 with **Kirigami** and Kirigami Addons, built with Meson. Never use PySide.
- The source language is English; every visible string is translatable. The name is "Civi" in
  English and "Çivi" in Turkish. Do not go back to the former name, "chivi".
- The message is written in a **window of its own**, so that there is room for a long one. The
  **staged changes are in the same window**, to look at and to copy from. This is what Civi
  is for. (The message was below the change in the main window at first; do not go back.)
- Messages of earlier commits can be used again: `pastMessages` has those committed with Civi,
  also if the commit is gone, and those of the user's other commits on the branch.
- There is **no sidebar**. The branches are a pane of the history. Repositories are only listed on
  the first page, to which the button "Back" leads. Settings and About are in the menu of each page,
  and nowhere else. (There was a sidebar like that of Caki with all of these; do not go back.)
- A repository opens with the view that was used last, or always with the same one if the user
  sets that. A change of the view that Civi makes itself is not remembered.
- A window has its own `Backend` and engine, all in one process (`Windows`); in the sandbox, a
  second process would end with the first. `shareSettings()` keeps their settings the same.
- The settings have tabs, because the color themes made one page too long: General, Changes, Commits, History, and one
  tab each for the dark and the light themes. The choice between the system, light and dark is only in
  the menu; light and dark are the theme of this kind chosen last (`Themes::mode()`). Breeze itself is the
  first one on each tab.
- The translations of Kirigami are loaded before the interface (`loadLibraryTranslations()`), or the first
  window has English tooltips and menus.
- The language can be chosen in the settings (`ui/language.cpp`). It is set before Qt starts, so changing
  it needs a restart. The manifest has `separate-locales: false`, or only the languages of the
  desktop would be installed.
- `MessageHighlighter` checks the spelling (Sonnet) and makes the first line bold: two highlighters would
  overwrite each other. The checker of the style is off, because it marks a word while it is still written, and
  so is its context menu, which only knows that one. The dictionaries are those of the runtime. The lines at certain columns of the
  message are off by default, because nobody knew what they are.
- Times are shown with `formatTime(time, dateFormat)`, never with a format of their own.
- Every shortcut is listed in `ShortcutsPage`; add new ones there. The menu shows none, so its entries
  have theirs in a `Shortcut` and not in the action.
- There are three views, in this order: Changes, History and Files. Files is **a section of its own**,
  inspired by GitHub: a branch or tag is chosen above the tree, and the file is shown beside it with
  the commit that changed it last. It starts with the README. It shows what is committed, and not
  what is in the folder. A commit in the history only shows its changes; "Browse Files" in its menu
  leads to all files as they were then. (Files was a way to show a commit at first; do not go back.)
- The kinds of branches and tags fold. Remote branches and tags are folded at first, because
  there may be hundreds. Remote branches are below their remote, which folds too (unfolded at
  first), and `origin` has a check mark, as in gitg. Only the kinds and remotes have an icon, the arrow; what is in them is indented, as in gitg,
  and the current branch has a check mark. There is no "All Branches", because it showed nearly the same as "All Commits".
  All kinds are always there, also if they are empty, but without numbers: a new branch,
  fetching remotes, and stashing are in the menus of their headings. Only “Remotes” has a button, to add one, as in gitg.
- The list of changed files is as in gitg: its filter is always there (`SearchBar.pinned`), as in the files, so the
  toolbar only has a search for the history, and "Staged", "Unstaged" and
  "Untracked" are always there, with a note if they have no files, and "Submodules" if the repository has any.
  A submodule at another commit can be staged, so it is with the unstaged files; "Submodules" only has those in which
  files have changed, which are committed there first.
  As in gitg, the first shows the new commits of the submodule (`HistoryView`, with the `HistoryController` of `SubmoduleController`)
  and the second its changed files. `HistoryView` and what is in it use their own property `history`, not that of the context.
  A file is in the first group of `FileChange::group()` that fits; each group has its own "Stage All", and no line beside its name.
  The folder stands before the name in one line; below the name it took too much room and was overlooked. A click
  on one shows the changes of all its files (`ChangesOverview`, `overview` of the controller) until a file is
  selected. Parts can only be staged in `DiffView`. Several files can be selected (`choose()`), but never staged and
  unstaged ones together; the overview then shows these, and its buttons are about all that are selected and shown. The files have no boxes to
  check, also as in gitg: a double click, Space or the menu stages one. (There were boxes; do not go back.)
- The first page has "Clone…" and "Add…" on the left and search and the menu on the right, as in gitg. Its list is
  only so wide, in the middle. What is added or cloned there is only put into the list, and not opened; "Open Repository…"
  (Ctrl+O) opens one. The dialog of KDE chooses a single folder, whatever the portal is asked for, so several are added
  by choosing the folder that they are in; `AddDialog` then asks which. The language of a repository is that of its DOAP file, as in gitg, or else the one of
  most files (`core/languages.cpp`), because few repositories have such a file.
  The one used last is at the top. Each `flatpak run`, such as from a file manager, is a process of its own, so the list
  is read again before it is changed and when the window becomes active. While searching, the first result is selected,
  the arrow keys choose another one and Return opens it, all without leaving the field.
  Its menu removes a repository from the list, or moves its folder to the trash after a question. Never delete one
  for good, and the portal for the trash refuses folders (`sandbox::trashFolder()`).
- Search and the views (history, changes, files; the order that the user chose) are buttons at the right end of the toolbar; only
  **the menu is to the right of them**. The toolbar is the
  `titleDelegate` of `CommitPage`, with the way back to the repositories. Any other search field takes no
  place until it is wanted, and closing it ends the search, so that nothing is hidden unnoticed.
- History and Changes have icons like those of gitg, a list (`view-list-details`) and a floppy disk (`document-save`), as
  it was in the GTK 3 version.
- The repository and its branch are only in the title of the window, not in the toolbar too.
- The toolbar has nothing else than these, because more was too crowded. Fetch, pull and push are in the menu
  of a branch, as in gitg; "Commit…" is at the right end of the bar below the change; going from file to file has
  only shortcuts.
- What is done over the network, and what went wrong, is shown in cards that float at the bottom (`RemoteMessage`,
  `ErrorMessage`).
  Nothing may move when it comes and goes.
- The buttons of the toolbars have text beside their icons by default, as in Caki; that is a
  setting. The menu is an action of our own, because the one that Kirigami makes of what has no
  room cannot have a text. All actions are `KeepVisible`, so they lose their text instead.
- Staging has the icon + (`value-increase`) and unstaging − (`value-decrease`), everywhere. In Breeze,
  `list-remove` is a red cross, which looks like deleting. Arrows are only for going to another file.
- What has happened to a file is shown with symbolic icons in the color of the text, as in gitg: a pencil, a bin,
  + for a new file, and that of a merge for a conflict. The colored ones of Breeze (`vcs-added` and the like) were too loud; do not go back.
- "Stage Selection" and "Discard Selection…" have the words of gitg, also when nothing is selected and they are about
  the marked hunk; their tooltip says so. For a picture or another file without lines, staging is about the whole file.
  Names of files are not added to the message; they can be copied.
- In the changes, whole lines are selected (`DiffArea.wholeLines`), as in gitg, because only these can be staged. In the
  window for the message and in the history a part of a line can be selected, to copy it. (There was a button to add
  the selection to the message; it took room, and copying does the same. Do not go back.)
- The buttons for a hunk or the selection are below the change, as in gitg, on the right, then "Commit…" at the edge.
  They
  only have text, whatever the setting for the toolbars is, and wrap if there is no room (`ChangeButtons`).
  There were buttons and keys to go to another hunk, which nobody needed; do not go back. A click marks a hunk.
- The options of a commit are boxes below the message, as in gitg, and not in a menu, where nobody found them.
- The bars of the window for the message take another line if something does not fit (`GridLayout`), so that
  all buttons keep their text and never lie over the changes beside them.
- If nothing is staged, the window for the message says so above it (`nothingToCommit`).
- Changes can be seen unified or split everywhere. The window for the message has a choice of its own (`splitStagedDiff`), so
  that the main window is not drawn again behind it. In the split view, a line that only one side
  has stands beside a filler, which is never copied. A selection there stages only the removed or
  only the added lines. Both texts need lines of the same height: `DiffHighlighter::evenLines()`.
- `FileDiff::setContent()` shows a file as one hunk without changes, so that colors, numbers and
  copying are those of a change.
- Links between the views, such as "Show History of File", go through `follow()` of `CommitPage`, so
  that "Back" returns to what was shown, before it leads to the repositories. Choosing a view with its
  button or shortcut forgets that.
- Blame is a column of the file in Files, whose lines have to stay level with those of the text
  (`lineHeight` of `SplitDiff`). Only the blocks in view are items. It runs in a thread of its own
  and is cancelled when another file is chosen, because git may need long for it.
- In the list of commits, the names of branches and tags only take the room that the subject leaves. The others are counted
  (`moreRefs`), with a tooltip that names them; the first one, which may be HEAD, is always there and shortened if it has to be.
  Nothing may lie over the next column. Their colors are fixed: blue for branches, green for remote ones, orange for tags, as in
  gitg. The pale backgrounds of the color themes could hardly be told apart; do not go back.
- `CommitView` is hidden by moving the handle of the `SplitView` to the edge (`hideCommit()`), as in gitg, and has no button
  for that. Whatever leads to a commit, such as "Show Commit", brings it back.
- "Mainline" is `gitg.mainline` in the configuration of the repository, or the branch of `init.defaultBranch`
  without it, both as in gitg. These are shown with every branch, but not in a search, and have the first lanes.
- `Repository::lastChange()` does not use `log()`, whose order needs the whole history first.
- The history is filtered by the day on which a commit was written, because the list shows that
  one. `git log --since` is about the last change to the commit, so `Repository::log()` compares.
- Whatever cannot be undone asks first, through `requestDiscard()`. Before a branch or tag is
  deleted, `commitsOnlyIn()` counts what would be lost; "not merged", as git says it, is less clear.
- Switching to a branch never forces. Git keeps changes that are not committed, or refuses.
- A merge asks first, because Civi cannot take a commit back. With conflicts, `ConflictMessage`
  stays until the merge is committed or aborted, also for one that was started in a terminal.
  The message of git replaces a draft only after that was put among the previous messages.
- A file that still has the marks of a conflict is not staged without a question.
- A stash is found by its hash, because its number changes, and is kept if it has conflicts.
- `git stash` needs `--no-literal-pathspecs`; otherwise new files are stashed and stay, too.
- Pushing asks first and never forces. If the remote branch has more commits, it says to pull.
  Pulling is fetching and then the same merge as from the menu; `pull.rebase` is not followed.
- Deleting a remote branch deletes it on the server, so `deleteBranch()` says that others are affected. It uses
  `--force-with-lease` with the commit that the user knows, which here only makes git refuse more.
- After pushing, `requestLinkIn()` looks for the page for a pull request in what the server wrote. Never make up such an
  address: each server has its own. `RequestMessage` shows it, and only the user opens it.
- Cherry-picking ends like a merge if there are conflicts: `isMerging` of the controller is true for
  both. If the branch has the changes already, it is aborted and Civi says so.
- While whitespace is ignored, parts cannot be staged or discarded, because the diff is no patch.
  It is therefore not remembered, unlike the lines around changes and the width of tabs.
- Pictures are found by the name of the file and decoded in the background. They come from what git
  has stored, never through a filter, because a filter is a program that the repository names.
- A submodule can be opened as a repository, and all of them brought to their commits. Changes to
  files in it cannot be staged here, so Civi says that instead of doing nothing.
- What needs the network runs in a thread of `RemoteController`, can be cancelled, and stops when
  the repository is closed. Tests must not use the network: a folder can be a remote, and
  `core.sshCommand` a script that asks for a password.
- The Flatpak does not see the files of SSH keys, only the agent. If that is empty, `RemoteController::explained()`
  says so. Do not give the Flatpak the keys instead.
- git and ssh ask for passwords by starting Civi again, see `askpass.h`. Answers are never kept,
  logged or put into an error. Someone who wants them kept can set `credential.helper`.
- Copying from a change gives the code alone, without signs and headers; the menu also offers
  the text with signs.
- Civi runs the `git` program instead of using libgit2, so that hooks, signing, filters and the
  user's configuration work as in a terminal. The KDE runtime has no git, so the Flatpak
  bundles it.
- The Turkish translation uses the terms of gitg's: *işle/işleme* (commit), *hazırlama alanı*
  (staging area), *Hazır* / *Hazırlık Dışı* (staged/unstaged), *hazırlık dışı tut* (unstage),
  *gözden çıkar* (discard), *düzelt* (amend), *kanca* (hook), *teslim al* (checkout), *ana kaynak* (upstream),
  *anahat* (mainline), *atıf* (reference). A hunk is a *parça*.
- Civi is for people who used gitg. The English and Turkish strings are therefore as near to those of gitg as
  possible; only the capital letters of menus and titles are those of KDE. If a word of gitg needs an explanation, put
  it into the description or the tooltip. Look at the `po/tr.po` of gitg before you choose a word.
- The branch menu has no "Create Patch…", unlike that of gitg: it is in the menu of a commit.
- Nothing is discarded without asking, and new files go to the trash, because git has no copy.
- gitg is an inspiration for features only. Do not copy its code: it accepts no code written
  with AI, and Civi is to stay independent of it.

## Changelog

Add every change that users notice to `CHANGELOG.md`, under a heading `## Unreleased` at the top.

## Layout

| Path | Contents |
| --- | --- |
| `src/core/git.cpp` | Runs git; the environment it gets is decided here |
| `src/core/status.cpp` | Reads `git status --porcelain=v2 -z` |
| `src/core/diff.cpp` | The text of a diff, what is copied of it, and patches with some of its lines |
| `src/core/repository.cpp` | `Repository`: every git command that Civi uses |
| `src/core/sandbox.cpp` | What is different in a Flatpak that only sees chosen folders |
| `src/core/history.cpp` | Commits, branches and tags, and the lanes of the lines between commits |
| `src/ui/repositorycontroller.cpp` | `RepositoryController`, `repository` in QML: state, background work |
| `src/ui/historycontroller.cpp` | `HistoryController`, `history` in QML; `commitmodel.cpp` is its list |
| `src/ui/submodulecontroller.cpp` | `SubmoduleController`, `submodule` in QML: what is in the submodule that is selected |
| `src/ui/commitgraph.cpp` | Paints the lines and the dot of one commit |
| `src/ui/diffsource.cpp` | `DiffSource`: what `DiffView` shows and copies, the base of `RepositoryController` and `FileDiff` |
| `src/ui/diffhighlighter.cpp` | Colors the code of a diff with KSyntaxHighlighting |
| `subprojects/civit/` | Color themes, with `ThemeAction` (the top of the menus) and `ThemeGrid` (the cards of the settings) |
| `src/ui/filebrowser.cpp` | `FileBrowser`, `browser` in QML: the files of a branch, tag or commit |
| `src/ui/committreemodel.cpp` | Its tree; folders are read when they unfold |
| `src/ui/remotecontroller.cpp` | Fetch, pull, push and clone |
| `src/ui/askpass.cpp` | Questions of git and ssh, such as for a password |
| `src/ui/filemodel.cpp` | The list of changed files; `filefilter.cpp` is what one list shows of it |
| `src/ui/images.cpp` | Reads the pictures of a change; `imageview.cpp` paints one, `ImageDiff.qml` compares them |
| `src/ui/difflines.cpp` | Line numbers and colors of the lines of a diff |
| `src/ui/backend.cpp` | `Backend`, the context object of QML |
| `src/ui/qml/CommitPage.qml` | The main window's page: `FileList` and `DiffView`, `HistoryView`, or `FilesView` |
| `src/ui/qml/CommitWindow.qml` | `MessageEditor`, `MessageHistory`, and the two above for staged files only |
| `src/ui/qml/` | also `Main` (the window), `RefList` (the branches), `WelcomePage`, `SettingsPage`, `ErrorMessage`; the split view is `SplitDiff` with two `SplitSide` |
| `data/flatpak/` | Templates of the web page, `.flatpakref` and `.flatpakrepo` |
| `data/screenshots/` | The pictures of the README, the metainfo and the web page |
| `tools/` | Scripts for a release, its Flatpak repository and the screenshots |
| `tests/` | `coretest` uses real repositories; `uitest` drives the real QML; `potest` checks `po/` |

`src/core/` has no interface and only needs Qt Core and Qt DBus. The version is only in `meson.build`.

## Building and testing

The color themes are in the submodule `subprojects/civit`, which Civi, Caki and Sancar share. A clone
needs `git submodule update --init`. Change a theme, the round buttons or the cards there: its README tells how to
work on it and to take a change over. Push Civit before the application, or GitHub does not find the commit.

```sh
flatpak run --filesystem="$PWD" --command=bash --devel org.kde.Sdk//6.12
meson setup build -Dui_tests=true
meson compile -C build
meson test -C build
```

`CIVI_SCREENSHOT=/some/file.png build/tests/uitest screenshot` saves a picture of the window;
set the environment that `tests/meson.build` sets, too.

The SDK does not have `appstreamcli`, so the test of the metainfo is left out there. Run
`flatpak run --filesystem="$PWD":ro org.freedesktop.appstream.cli validate --no-net --explain FILE`.

As a Flatpak:

```sh
flatpak-builder --user --install --force-clean build-dir io.github.sabriunal.Civi.yml
flatpak run io.github.sabriunal.Civi
```

## How it works

- Every git command runs in one background thread, in the order of the calls. Results for a
  repository that was closed meanwhile are dropped (`m_generation`), and so are old diffs.
- `RepositoryController::look()` compares `Repository::stamp()` every two seconds, because the document portal
  does not pass on what QFileSystemWatcher needs. Changed files alone are only noticed when the window is
  activated. Tests turn it off.
- A new option also goes into `Backend::resetSettings()`, with its key, and into `Backend::shareSettings()`.
- Pictures of authors come from Gravatar, which gets the hash of each address. They are therefore **off by
  default**, and tests use a server of their own (`AuthorPicture::setServer()`).
- The options of the history and their defaults are those of gitg. Its "Filter unknown references" is missing,
  because `Repository::refs()` only reads branches, remote branches, tags and the stash. A line that is cut
  (`Graph::Options::collapseAfter`) gives its lane away, and may come back in another one.
- The history has a thread and a controller of its own, and is only read while it is shown.
  It asks git for hashes, not names, so that all pages of the list belong together.
- The selected commit is one page that scrolls (`CommitView`), with a body and files that fold,
  as in gitg. Do not go back to separate panes for message, files and change.
- "Expand All" is remembered for the commits that are selected next. Files beyond
  `MaxExpandedLines` stay folded then, so that the window does not stop.
- Each file of a commit has a `DiffSource` of its own, `FileDiff`, read when it is unfolded.
- Merges and stashes are compared with their first parent, until another one is chosen: `HistoryController` then
  puts that one first in `m_shown.parents`, which is all that `Repository` looks at.
- The state is read again when the window becomes active and after each change.
- Paths go to git through stdin and are never patterns (`GIT_LITERAL_PATHSPECS`).
- An unfinished message is in the settings under `drafts/`, but never that of an amended commit.
- Both windows share the selected file, `currentIndex`. When it leaves its group, such as by staging it, the next one
  of this group is selected (`successor()`), and not what has its number then.
- `DiffView` shows some characters differently, such as `␍` for a carriage return. Each keeps its
  position, and `copy()` reads the original text.

## Pitfalls

- `git reset` without a path ends a merge. `Repository::unstage()` always gives paths.
- `diff::patchOf()` works on the bytes that git wrote. The text on the screen has lost those
  that are not UTF-8, and would change them in the index.
- `Repository::diff()` sets prefixes and context itself, because `diff.noprefix` and
  `diff.context` of the user would make patches that `git apply` refuses or puts elsewhere.
- Do not use shortcuts with Alt. KDE underlines the letters of all buttons while it is held,
  which looks as if the keys were for these. The keys are those of Kompare: Ctrl+PgUp/PgDown
  for files.
- Qt must not keep compiled QML (`QML_DISK_CACHE` in `setupStyle()`). Files in a Flatpak all have
  the same time, so an update would run with some QML of the version before.
- Hidden views keep their shortcuts, and a key that two actions have does nothing. Enable them
  only while `view.visible`. `SearchField` always has Ctrl+F; set `focusSequences`, not `focusSequence`.
- `CommitWindow` has no `transientParent`. Qt takes a window as active while one that belongs to
  it is, so the shortcuts of the main window would run in both.
- A page that was replaced lives for another second, with its shortcuts, and a second one with the same key would
  block both. What `WelcomePage` and `CommitPage` both have, such as Ctrl+F, is therefore in `Main`.
- An action must not do nothing without a sign: disable it, or let it work on the current hunk.
- Coloring text that is already in a document takes quadratic time for long text.
  `DiffHighlighter::prepare()` finds the colors before `DiffView` sets the text.
  Longer changes than `MaxCharacters` have no colors, so that the window does not stop.
- "Stage All" works on what the filter shows. It must never touch a hidden file.
- `DiffLines` is a picture: never make it as high as a long diff, only as what is seen of it.
- `DiffArea` is a `TextEdit`, because the menu of `TextArea` would copy the signs.
- In the sandbox `XDG_CONFIG_HOME` is a folder of our own; `git.cpp` gives git the real one.
- The Flatpak has no `--filesystem=host`; do not bring it back. A folder that the user chooses is
  at `/run/flatpak/doc/<id>/<name>`, for good, and nothing around it can be seen. So a worktree, or
  a folder inside of a repository, cannot be opened. Show paths with `shownPath()`.
- What the portals cannot do is in `src/core/sandbox.cpp`: git gets a global configuration of our
  own that includes that of the user, and new files go to `discarded` in the data folder of Civi,
  because the trash portal (1.22) refuses all files in chosen folders. It is tried first.
- The portal gives files other inode numbers, hence `core.checkStat=minimal`: without it, git reads
  all files again for each status.
- Without an argument, `main.cpp` opens the repository of the current folder. Flatpak only keeps that
  folder if the sandbox can see it, and starts in the home folder otherwise, with no sign of the real one. So
  this needs `flatpak override --user --filesystem=FOLDER`, which is up to the user and not in the manifest.
  In such a folder `QFile::moveToTrash()` makes a `.Trash-UID` that the desktop does not show, so
  `sandbox::discard()` asks the trash portal first.
- The repository to start with is opened before the window is made (`Windows::open()`), or the list of
  repositories would be seen for a moment.
- The home folder in the sandbox is empty and lost at the end. Never offer it to save something.
- An `actions` list in QML either defines all its actions or names them all.

## Releases

The source is at <https://github.com/sabriunal/Civi>, the Flatpak repository and its page at
<https://sabriunal.github.io/Civi/>. The path is case-sensitive. Users install Civi from there, and get
updates with `flatpak update`:

```sh
flatpak install --user https://sabriunal.github.io/Civi/io.github.sabriunal.Civi.flatpakref
```

The tags up to `0.4.0` were never released; the first release is `0.5.0`.

If the last number of the version is odd, such as in `0.5.3`, it is a development version, which is never released.
Releases have an even one. After each even version, the next odd one is set in `meson.build`. `0.5.2` was
only pushed, without a tag or a release, so the notes of the next release have to include what the changelog has for it.

1. Add a `<release>` of today with the main points to the metainfo, run `po/update.sh` and translate it.
2. Run `tools/release.sh prepare VERSION`. It sets the version in `meson.build` and `CHANGELOG.md`, builds, runs
   all tests, and takes the screenshots if the version ends with `.0`. `--screenshots` and
   `--no-screenshots` decide otherwise.
3. Look at the changes and pictures, then run `tools/release.sh publish VERSION`. It commits, signs the tag with
   the GPG key of the maintainer, pushes, and publishes the release with the text from `CHANGELOG.md`.
   The tag is the version alone.

`.github/workflows/release.yml` then runs `tools/flatpak-release.sh`, which builds and signs the repository and
makes the page. It needs GitHub Pages set to "GitHub Actions", the armoured private key in the secret
`FLATPAK_GPG_PRIVATE_KEY`, and an environment `github-pages` that allows tags, because a release runs on its tag.
Never commit the key. The script works in `_release/`, and can be tried with a `file://` URL and a temporary key.

`tools/screenshots.sh BUILD` takes the pictures in `data/screenshots/` in a hidden KWin and in both languages, from
the example repository in `tests/screenshots.cpp`. BUILD is made with `--prefix=/app -Dui_tests=true` in the SDK.
`tools/screenshots.sh BUILD FOLDER cards` takes those of the README of Civit.

### The web page

`data/flatpak/index.html.in` is the whole page, without anything from other servers. Every text is there twice, in
elements with `lang="en"` and `lang="tr"`; `?lang=tr` in the address picks a language. It is only published with a
release, because a site of GitHub Pages is replaced as a whole: a workflow for the page alone would delete the
Flatpak repository.

## Translating

After changing strings run `po/update.sh`, then translate the new ones. New files with strings go
to `po/POTFILES`, sorted by name.
