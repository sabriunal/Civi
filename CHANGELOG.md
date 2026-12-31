# Changelog

What changed for the people who use Civi, newest version first.

## Unreleased

- “Unified” and “Split” in the window with the message only change that window, and are remembered for it
- “Commit…”, “Stage Selection” and “Discard Selection…” below a change always have text, and no icons
- The headings of the staged, unstaged and untracked files have no lines beside them
- The buttons for the history and the changes have the icons of gitg: a list and a floppy disk
- The names of branches, remote branches and tags in the history have strong colors of their own, and HEAD is shown before the current branch
- The commit below or beside the history can be hidden by moving the line above it to the edge, as in gitg. The line or a double click on a commit brings it back
- “Mainline” in the menu of a branch or tag always shows its line in the history, at the left. The choice is the one of gitg, `gitg.mainline`
- Delete a remote branch on its server from its menu, after a question. If somebody else has pushed to it meanwhile, it is kept
- Choose the upstream branch of a local branch from its menu
- The menus, dialogs and settings use the words of gitg, such as “Checkout”, “Create Branch…” and “Upstream”
- “Fetch” in the menu of a branch names the remote and fetches from this one alone
- Remote branches are grouped by their remote. Each remote can be folded and has a menu to fetch from it, change its address or remove it; a button beside “Remotes” adds one
- The names of many branches of a commit no longer lie over the author and the date; those without room are counted

## 0.5.2 – 2026-12-31

- Adding or cloning a repository only puts it into the list, and no longer opens it at once
- Add several repositories at once: choose the folder that they are in, and then which of them
- The list keeps up to 200 repositories instead of 12
- Whole lines are selected in the changes: click on one, or drag over several. Shift extends the selection
- Searching the repositories selects the first result: Return opens it, and the arrow keys go to the others
- The repository used last is at the top of the list, also if it was opened from a file manager
- Select several files with Ctrl or Shift, to see their changes together and to stage, unstage or discard them at once
- A submodule at another commit is among the unstaged files; “Submodules” only has those with changed files in them
- Selecting a changed submodule shows its new commits, of which any can be staged, or what has changed in its files
- After pushing a branch, a button leads to the page for a pull request, if the server names one
- “Stage Selection” also works for pictures and other files without lines, and stages the whole file
- After a file is staged or unstaged, the next one of the same group is selected
- The options of a commit, such as signing it, are boxes below the message and no longer in a menu
- Say why nothing can be committed if no changes are staged
- All buttons above the message have their text, which some lost although there was room
- Errors are shown at the bottom, over the window, and no longer move everything down
- “Add Selection to Message” is gone, to save room; copy and paste instead
- The buttons and shortcuts to go to the previous and next hunk are gone

## 0.5.0 – 2026-12-31

The first release of Civi.

- Stage, unstage and discard files, hunks and selected lines; new files go to the trash
- Write the commit message in a window of its own, with the staged changes beside it to
  browse and to copy from
- Use the message of an earlier commit again, from a list with a search or one after the other
- Add selected text to the message
- The code of a change has the colors of its language
- Filter the changed files by name, in a field above them
- New files and submodules have groups of their own beside the staged and unstaged files
- Click on the name of a group, such as "Staged", to see the changes of all these files at once
- Browse the history with the lines of its branches, search it by message, hash, author or
  file. The message and the change of each file unfold, and can be copied
- Changes unified, or split with the old text beside the new one
- Commits of a certain time
- Browse all files of a branch, a tag or a commit, find one by its name, and see the commit that
  changed it last
- Blame: see beside each line of a file who changed it last, when and with which commit, show
  that commit, and go back to the file as it was before
- Create, rename and delete branches, create and delete tags, and switch to a branch
- Open a file of a commit, or the folder it is in, and copy its path, from its menu in the history
- See how many commits the current branch is ahead of or behind the one it follows, and compare a merge with
  any of its parents
- Merge branches and resolve conflicts, and stash changes
- Civi says what to do if the SSH agent has no key
- Fetch, pull, push and clone, and add, change and remove remote repositories
- Cherry-pick commits, and save them as patches
- Pictures are compared side by side, on top of each other, or by showing only where they differ
- Ignore whitespace, show more lines around changes, and choose the width of tabs
- Submodules: see which commits are new in them, open and update them
- Settings with the color themes of Caki, which also color the code, and buttons at the top of
  the menu to follow the system or to be light or dark, with the theme of this kind chosen last
- Commit, amend the previous commit, sign off, sign, and skip the hooks once
- An unfinished message is kept for each repository
- Remove a repository from the list, or move its folder to the trash, from its menu
- The list of repositories shows the programming language of each, and stays in the middle of a wide window, in a frame
- A list of the repositories opened last, with a search, and a button to go back to it. After "Show History of
  File" and the like, it goes back to where you were first
- A repository opens with the view that was used last, or always with its changes, its
  history or its files
- Started in the folder of a repository, Civi opens it at once. The Flatpak needs access to the folder for that
- Several windows, the name and e-mail address for commits, a list of the keyboard shortcuts,
  and the folder of a repository in the file manager
- The Flatpak only sees the repositories that you open, not all of your files
- Changes that other programs make with Git appear by themselves
- Reset the settings
- Choose the font of the code in the dialog of KDE, and its colors, or no colors
- Choose the columns of the history and their order: also the committer, the date of the commit and the hash
- Show the commit beside the history, and pictures of the authors from Gravatar
- Settings for the history: what is shown first, the order of the branches and commits, the remote
  branch together with the local one, the current branch always at the left, and lines that are
  cut where nothing happens on them for long
- The first line of the message is bold. The spelling is checked after a pause and never in the word that is
  being written, and a button above the message turns it off
- Check the spelling of the message, and mark the columns where its lines should end
- Choose how many messages of earlier commits are kept, and how dates are written
- Choose the language, and whether the buttons have text beside their icons
