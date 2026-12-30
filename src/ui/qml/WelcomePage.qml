import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates

Kirigami.ScrollablePage {
    id: page

    required property Kirigami.Action openAction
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
        tooltip: page.openAction.text
        icon.name: page.openAction.icon.name
        displayHint: page.actionHint
        onTriggered: page.openAction.trigger()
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
            list: list
            placeholderText: i18n("Find a repository…")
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

    ListView {
        id: list

        objectName: "recentRepositories"
        model: {
            const wanted = page.search.text.toLowerCase();
            return recentRepositories.filter(folder => shownPath(folder).toLowerCase().includes(wanted));
        }
        Accessible.name: page.title

        delegate: Delegates.RoundedItemDelegate {
            id: row

            required property string modelData

            text: modelData.slice(modelData.lastIndexOf("/") + 1)
            icon.name: "folder-git"
            onClicked: {
                if (isSandboxed && !canReach(modelData)) {
                    page.chooseRequested(modelData);
                } else {
                    repository.openPath(modelData);
                }
            }

            contentItem: Delegates.SubtitleContentItem {
                itemDelegate: row
                subtitle: shownPath(row.modelData)

                QQC2.ToolButton {
                    text: i18n("Remove from List")
                    icon.name: "edit-clear-history"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: forgetRepository(row.modelData)

                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: recentRepositories.length === 0
            icon.name: "folder-git"
            text: i18n("No repositories yet")
            explanation: i18n("Open a folder with a Git repository to begin.")
            helpfulAction: page.openAction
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
