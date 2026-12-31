import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates
import io.github.sabriunal.civit

Kirigami.ScrollablePage {
    id: page

    required property Kirigami.Action addAction
    required property Kirigami.Action cloneAction
    required property Kirigami.Action newWindowAction
    required property Kirigami.Action authorAction
    required property Kirigami.Action shortcutsAction
    required property Kirigami.Action settingsAction
    required property Kirigami.Action aboutAction

    readonly property int actionHint: Kirigami.DisplayHint.KeepVisible | (showActionText ? 0 : Kirigami.DisplayHint.IconOnly)

    /// Civi may not use this folder until the user has chosen it.
    signal chooseRequested(folder: string)

    readonly property SearchBar search: searchBar

    // Without this, the buttons would be far away from the names in a wide window.
    readonly property real sideSpace: Math.max(Kirigami.Units.largeSpacing * 2, (width - Kirigami.Units.gridUnit * 36) / 2)

    onVisibleChanged: {
        if (visible) {
            loadLanguages();
        }
    }
    Component.onCompleted: {
        lastCount = count;
        loadLanguages();
    }

    // What was added is at the top of the list, and must not be hidden by the search.
    function showAdded(): void {
        page.search.close();
        list.positionViewAtBeginning();
        loadLanguages();
    }
    readonly property int count: recentRepositories.length
    property int lastCount: -1 // until the page is complete

    onCountChanged: {
        if (lastCount >= 0) {
            if (count > lastCount) {
                showAdded();
            }
            lastCount = count;
        }
    }
    Connections {
        target: repository

        function onAdded(): void {
            page.showAdded(); // also one that was there already
        }
    }

    objectName: "welcomePage"
    title: i18n("Repositories")

    // As in gitg: what adds a repository on the left, the rest on the right.
    titleDelegate: RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: page.width
        spacing: Kirigami.Units.smallSpacing

        // Both sides are equally wide, so that the title is in the middle.
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            alignment: Qt.AlignLeft
            actions: [cloneButton, addButton]
        }
        Kirigami.Heading {
            text: page.title
            level: 2
        }
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            alignment: Qt.AlignRight
            actions: [searchAction, menuAction]
        }
    }

    Kirigami.Action {
        id: cloneButton

        objectName: "cloneButton"
        text: i18n("Clone…")
        tooltip: page.cloneAction.text
        icon.name: page.cloneAction.icon.name
        displayHint: page.actionHint
        enabled: page.cloneAction.enabled
        onTriggered: page.cloneAction.trigger()
    }
    Kirigami.Action {
        id: addButton

        objectName: "addButton"
        text: i18n("Add…")
        tooltip: page.addAction.tooltip
        icon.name: page.addAction.icon.name
        displayHint: page.actionHint
        onTriggered: page.addAction.trigger()
    }
    HeaderAction {
        id: searchAction

        objectName: "searchRepositories"
        text: i18n("Search")
        tooltip: i18n("Find a repository")
        icon.name: "search"
        displayHint: page.actionHint
        active: page.search.open
        onWanted: page.search.open ? page.search.close() : page.search.show()
    }

    header: ColumnLayout {
        spacing: 0

        SearchBar {
            id: searchBar

            fieldName: "repositorySearch"
            Layout.leftMargin: page.sideSpace + Kirigami.Units.smallSpacing
            Layout.rightMargin: Layout.leftMargin
            list: list
            choosesResults: true
            placeholderText: i18n("Find a repository…")
            onChosen: list.currentItem?.open()
            onTextChanged: list.chooseFirst()
        }
    }

    Kirigami.Action {
        id: menuAction

        objectName: "welcomeMenu"
        text: i18n("Menu")
        icon.name: "application-menu"
        displayHint: page.actionHint | Kirigami.DisplayHint.HideChildIndicator
        children: [themeAction, themeSeparator, page.newWindowAction, page.authorAction, menuSeparator, page.settingsAction, page.shortcutsAction, page.aboutAction]
    }
    ThemeAction {
        id: themeAction

        themes: colorThemes
    }
    Kirigami.Action {
        id: themeSeparator

        separator: true
        visible: themeAction.visible
    }
    Kirigami.Action {
        id: menuSeparator

        separator: true
    }

    QQC2.Menu {
        id: repositoryMenu

        property string folder

        objectName: "repositoryMenu"
        QQC2.MenuItem {
            objectName: "forgetRepository"
            text: i18n("Remove from List")
            icon.name: "edit-clear-history"
            onTriggered: forgetRepository(repositoryMenu.folder)
        }
        QQC2.MenuItem {
            objectName: "deleteSources"
            text: i18n("Delete Sources…")
            icon.name: "edit-delete"
            enabled: repositoryMenu.visible && canReach(repositoryMenu.folder)
            onTriggered: {
                deleteDialog.folder = repositoryMenu.folder;
                deleteDialog.open();
            }
        }
    }
    Kirigami.PromptDialog {
        id: deleteDialog

        property string folder

        objectName: "deleteSourcesDialog"
        title: i18n("Delete Sources")
        subtitle: [i18n("Do you want to move this folder with all its files to the trash? That includes the history, and commits and changes that are nowhere else."), folder === "" || showsTrashOf(folder) ? "" : i18n("Civi cannot reach the trash of the desktop here. The folder goes to a hidden one, “.Trash-…”, on the same disk, and takes up room until you delete it there."), shownPath(folder)].filter(part => part !== "").join("\n\n")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18n("Move to Trash")
            icon.name: "user-trash"
            onTriggered: {
                trashRepository(deleteDialog.folder);
                deleteDialog.close();
            }
        }
    }

    ListView {
        id: list

        objectName: "recentRepositories"
        model: {
            const wanted = page.search.text.toLowerCase();
            return recentRepositories.filter(folder => shownPath(folder).toLowerCase().includes(wanted));
        }
        Accessible.name: page.title
        // While searching, the first result is always the one that Return opens.
        onModelChanged: chooseFirst()
        function chooseFirst(): void {
            if (page.search.text !== "" && count > 0) {
                currentIndex = 0;
                positionViewAtBeginning();
            }
        }

        // Space above and below the frame
        header: Item {
            implicitHeight: Kirigami.Units.gridUnit * 2
        }
        footer: Item {
            implicitHeight: Kirigami.Units.gridUnit * 2
        }
        Rectangle {
            objectName: "repositoryFrame"
            parent: list.contentItem
            z: -1
            visible: list.count > 0
            x: page.sideSpace
            y: list.originY + (list.headerItem?.height ?? 0)
            width: list.width - 2 * x
            height: list.contentHeight - (list.headerItem?.height ?? 0) - (list.footerItem?.height ?? 0)
            radius: Kirigami.Units.cornerRadius
            color: "transparent"
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
        }

        // The list places its entries itself, so what is in the middle has to be inside of one.
        delegate: FocusScope {
            id: entry

            required property string modelData
            required property int index

            function open(): void {
                if (isSandboxed && !canReach(modelData)) {
                    page.chooseRequested(modelData);
                } else {
                    repository.openPath(modelData);
                }
            }

            width: ListView.view.width
            implicitHeight: row.implicitHeight + 2 * Kirigami.Units.smallSpacing

            Rectangle {
                visible: entry.index > 0
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - 2 * page.sideSpace
                height: 1
                color: Qt.alpha(Kirigami.Theme.textColor, 0.12)
            }
            Delegates.RoundedItemDelegate {
                id: row

                focus: true
                listView: entry.ListView
                anchors.centerIn: parent
                width: parent.width - 2 * page.sideSpace
                objectName: "repositoryEntry"
                text: entry.modelData.slice(entry.modelData.lastIndexOf("/") + 1)
                icon.name: "folder-git"
                onClicked: entry.open()

                function showMenu(): void {
                    repositoryMenu.folder = entry.modelData;
                    repositoryMenu.popup();
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: row.showMenu()
                }
                Keys.onMenuPressed: showMenu()

                contentItem: Delegates.SubtitleContentItem {
                    itemDelegate: row
                    subtitle: shownPath(entry.modelData)

                    Repeater {
                        model: repositoryLanguages[entry.modelData] ?? []

                        QQC2.Label {
                            required property string modelData

                            objectName: "repositoryLanguage"
                            text: modelData
                            textFormat: Text.PlainText
                            font: Kirigami.Theme.smallFont
                            leftPadding: Kirigami.Units.largeSpacing
                            rightPadding: Kirigami.Units.largeSpacing
                            topPadding: Kirigami.Units.smallSpacing
                            bottomPadding: Kirigami.Units.smallSpacing
                            Accessible.description: i18n("Programming language")

                            background: Rectangle {
                                radius: Kirigami.Units.cornerRadius
                                color: Qt.alpha(Kirigami.Theme.textColor, 0.08)
                                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
                            }
                        }
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: recentRepositories.length === 0
            icon.name: "folder-git"
            text: i18n("No repositories yet")
            explanation: i18n("Add a folder with a Git repository to begin.")
            helpfulAction: page.addAction
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && recentRepositories.length > 0
            icon.name: "search"
            text: i18n("No repositories found")
        }
    }
}
