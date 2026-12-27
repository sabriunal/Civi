import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kirigamiaddons.formcard as FormCard

Kirigami.ApplicationWindow {
    id: root

    title: repository.isOpen ? repository.name : i18n("Civi")
    width: Kirigami.Units.gridUnit * 72
    height: Kirigami.Units.gridUnit * 42
    minimumWidth: Kirigami.Units.gridUnit * 36
    minimumHeight: Kirigami.Units.gridUnit * 24

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.NoNavigationButtons

    // The window with the message must not stay alone.
    onClosing: Qt.quit()

    // The repository may have changed in a terminal or an editor.
    onActiveChanged: {
        if (active) {
            repository.refresh();
        }
    }

    KConfig.WindowStateSaver {
        configGroupName: "MainWindow"
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
    }

    property Kirigami.Action openAction: Kirigami.Action {
        text: i18n("Open Repository…")
        icon.name: "document-open-folder"
        shortcut: StandardKey.Open
        onTriggered: folderDialog.open()
    }

    FolderDialog {
        id: folderDialog

        title: i18n("Open Repository")
        onAccepted: repository.open(selectedFolder)
    }

    Shortcut {
        sequences: [StandardKey.Preferences]
        onActivated: root.openDialog(settingsPage, 36)
    }

    function openDialog(component: Component, height: int): void {
        if (sidebar.modal) {
            sidebar.close();
        }
        // Kirigami would create the page outside of any window and Qt warns
        // about that, so it gets a finished page.
        const page = component.createObject(root.pageStack);
        root.pageStack.pushDialogLayer(page, {}, {
            width: Kirigami.Units.gridUnit * 30,
            height: Kirigami.Units.gridUnit * height
        });
        page.dialog.closing.connect(() => page.destroy(1000));
    }

    property bool showsHistory: false

    function show(history: bool): void {
        showsHistory = history;
        if (sidebar.modal) {
            sidebar.close();
        }
    }

    Connections {
        target: repository
        function onRepositoryChanged(): void {
            root.showsHistory = false;
        }
        function onNoticed(text: string): void {
            root.showPassiveNotification(text);
        }
    }
    Shortcut {
        sequence: "Ctrl+1"
        enabled: repository.isOpen
        onActivated: root.show(false)
    }
    Shortcut {
        sequence: "Ctrl+2"
        enabled: repository.isOpen
        onActivated: root.show(true)
    }

    // The same as in Caki, with the settings and the page about Civi at the bottom
    globalDrawer: Kirigami.OverlayDrawer {
        id: sidebar

        edge: Qt.application.layoutDirection === Qt.RightToLeft ? Qt.RightEdge : Qt.LeftEdge
        modal: !root.wideScreen
        onModalChanged: drawerOpen = !modal
        drawerOpen: root.wideScreen
        handleVisible: modal
        width: Kirigami.Units.gridUnit * 13

        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0

        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false

        contentItem: ColumnLayout {
            spacing: 0

            Kirigami.AbstractApplicationHeader {
                Layout.fillWidth: true
                Kirigami.Heading {
                    anchors.fill: parent
                    leftPadding: Kirigami.Units.largeSpacing
                    verticalAlignment: Text.AlignVCenter
                    text: i18n("Civi")
                }
            }

            Kirigami.ListSectionHeader {
                Layout.fillWidth: true
                visible: repositories.visible
                text: i18n("Repositories")
            }
            QQC2.ScrollView {
                id: repositories

                Layout.fillWidth: true
                Layout.fillHeight: true
                // The welcome page has the same list.
                visible: repository.isOpen && !root.showsHistory
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    objectName: "sidebarRepositories"
                    model: recentRepositories
                    clip: true
                    Accessible.name: i18n("Repositories")

                    delegate: Delegates.RoundedItemDelegate {
                        required property string modelData

                        text: modelData.slice(modelData.lastIndexOf("/") + 1)
                        icon.name: "folder-git"
                        highlighted: modelData === repository.folder
                        onClicked: {
                            if (!highlighted) {
                                repository.openPath(modelData);
                            }
                        }

                        QQC2.ToolTip.text: modelData
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }
            }
            RefList {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: repository.isOpen && root.showsHistory
            }
            Item {
                Layout.fillHeight: true
                visible: !repository.isOpen
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }
            Delegates.RoundedItemDelegate {
                objectName: "settingsButton"
                Layout.fillWidth: true
                text: i18n("Settings")
                icon.name: "settings-configure"
                onClicked: root.openDialog(settingsPage, 36)
            }
            Delegates.RoundedItemDelegate {
                objectName: "aboutButton"
                Layout.fillWidth: true
                text: i18n("About Civi")
                icon.name: "help-about"
                onClicked: root.openDialog(aboutPage, 32)
            }
        }
    }

    Component {
        id: settingsPage

        SettingsPage {}
    }

    readonly property var about: aboutData
    Component {
        id: aboutPage

        FormCard.AboutPage {
            readonly property var dialog: QQC2.ApplicationWindow.window

            objectName: "aboutPage"
            aboutData: root.about
        }
    }

    header: Item {
        id: messages

        implicitHeight: messageColumn.implicitHeight

        ColumnLayout {
            id: messageColumn

            // Kirigami moves the header to the left by the width of the sidebar.
            x: -messages.x
            width: root.width
            spacing: 0

            ErrorMessage {
                Layout.fillWidth: true
            }
            RemoteMessage {
                Layout.fillWidth: true
            }
        }
    }

    QuestionDialog {}
    CloneDialog {
        id: cloneDialog
    }
    property Kirigami.Action cloneAction: Kirigami.Action {
        text: i18n("Clone Repository…")
        icon.name: "download"
        enabled: !remote.busy
        onTriggered: cloneDialog.open()
    }

    readonly property bool showsRepository: repository.isOpen
    onShowsRepositoryChanged: showPage()
    Component.onCompleted: showPage()

    function showPage(): void {
        // A finished page, for the same reason as in openDialog()
        const old = pageStack.currentItem;
        pageStack.clear();
        pageStack.push((showsRepository ? commitPage : welcomePage).createObject(pageStack));
        old?.destroy(1000);
    }

    Component {
        id: welcomePage

        WelcomePage {
            openAction: root.openAction
            cloneAction: root.cloneAction
        }
    }
    Component {
        id: commitPage

        CommitPage {
            openAction: root.openAction
            showsHistory: root.showsHistory
            onViewRequested: history => root.show(history)
        }
    }
}
