import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

Kirigami.ApplicationWindow {
    id: root

    title: repository.isOpen ? repository.name : i18n("Civi")
    width: Kirigami.Units.gridUnit * 80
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
        onActivated: root.settingsAction.trigger()
    }

    // In the menu of each page
    property Kirigami.Action settingsAction: Kirigami.Action {
        objectName: "settingsAction"
        text: i18n("Settings")
        icon.name: "settings-configure"
        onTriggered: root.openDialog(settingsPage, 36)
    }
    property Kirigami.Action aboutAction: Kirigami.Action {
        objectName: "aboutAction"
        text: i18n("About Civi")
        icon.name: "help-about"
        onTriggered: root.openDialog(aboutPage, 32)
    }

    function openDialog(component: Component, height: int): void {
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

    /// What the user has chosen is remembered.
    function show(history: bool): void {
        showsHistory = history;
        lastViewIsHistory = history;
    }

    Connections {
        target: repository
        function onRepositoryChanged(): void {
            root.showsHistory = startView === 0 ? lastViewIsHistory : startView === 2;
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

            width: root.width
            spacing: 0

            ErrorMessage {
                Layout.fillWidth: true
            }
        }
    }
    RemoteMessage {
        parent: root.contentItem
        z: 1000
        anchors {
            right: parent.right
            bottom: parent.bottom
            margins: Kirigami.Units.largeSpacing
        }
        width: Math.min(Kirigami.Units.gridUnit * 24, parent.width - Kirigami.Units.largeSpacing * 2)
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
            settingsAction: root.settingsAction
            aboutAction: root.aboutAction
        }
    }
    Component {
        id: commitPage

        CommitPage {
            openAction: root.openAction
            settingsAction: root.settingsAction
            aboutAction: root.aboutAction
            showsHistory: root.showsHistory
            onViewRequested: history => root.show(history)
            onConflictsRequested: root.showsHistory = false
        }
    }
}
