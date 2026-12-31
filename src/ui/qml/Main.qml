import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

Kirigami.ApplicationWindow {
    id: root

    title: {
        if (!repository.isOpen) {
            return i18n("Civi");
        }
        return repository.branch
            ? i18n("{repository} on {branch}").replace("{repository}", () => repository.name).replace("{branch}", () => repository.branch)
            : repository.name;
    }
    width: Kirigami.Units.gridUnit * 80
    height: Kirigami.Units.gridUnit * 42
    minimumWidth: Kirigami.Units.gridUnit * 36
    minimumHeight: Kirigami.Units.gridUnit * 24

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.NoNavigationButtons

    // The repository may have changed in a terminal or an editor.
    onActiveChanged: {
        if (active) {
            repository.refresh();
            readRecentRepositories();
        }
    }

    KConfig.WindowStateSaver {
        configGroupName: "MainWindow"
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
        onActivatedAmbiguously: Qt.quit() // Each window has this shortcut.
    }
    Shortcut {
        sequences: [StandardKey.New]
        onActivated: newWindow()
    }
    Shortcut {
        sequence: "Ctrl+F1"
        onActivated: root.shortcutsAction.trigger()
    }

    // Not in the action, since the menu would show it. The same goes for refreshing in CommitPage.
    Shortcut {
        sequences: [StandardKey.Open]
        onActivated: root.openAction.trigger()
    }

    property Kirigami.Action openAction: Kirigami.Action {
        objectName: "openAction"
        text: i18n("Open Repository…")
        icon.name: "document-open-folder"
        onTriggered: folderDialog.open()
    }

    FolderDialog {
        id: folderDialog

        title: i18n("Open Repository")
        onAccepted: repository.open(selectedFolder)
    }

    property Kirigami.Action addAction: Kirigami.Action {
        text: i18n("Add Repository…")
        tooltip: i18n("Add a repository, or several from the folder that they are in")
        icon.name: "document-open-folder"
        onTriggered: addDialog.open()
    }

    FolderDialog {
        id: addDialog

        title: i18n("Choose a Repository or a Folder with Several")
        onAccepted: repository.add(selectedFolder)
    }

    // Not in the pages: one that was replaced lives for another second, and two shortcuts with the
    // same key do nothing.
    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: root.pageStack.currentItem?.search.show()
    }

    Shortcut {
        sequences: [StandardKey.Preferences]
        onActivated: root.settingsAction.trigger()
    }

    property Kirigami.Action newWindowAction: Kirigami.Action {
        objectName: "newWindowAction"
        text: i18n("New Window")
        icon.name: "window-new"
        onTriggered: newWindow()
    }

    // In the menu of each page
    property Kirigami.Action authorAction: Kirigami.Action {
        objectName: "authorAction"
        text: i18n("Author Details…")
        icon.name: "user"
        onTriggered: authorDialog.ask()
    }
    property Kirigami.Action shortcutsAction: Kirigami.Action {
        objectName: "shortcutsAction"
        text: i18n("Keyboard Shortcuts")
        icon.name: "input-keyboard"
        onTriggered: root.openDialog(shortcutsPage, 40)
    }
    property Kirigami.Action settingsAction: Kirigami.Action {
        objectName: "settingsAction"
        text: i18n("Settings")
        icon.name: "settings-configure"
        onTriggered: root.openDialog(settingsPage, 43, 36)
    }
    property Kirigami.Action aboutAction: Kirigami.Action {
        objectName: "aboutAction"
        text: i18n("About Civi")
        icon.name: "help-about"
        onTriggered: root.openDialog(aboutPage, 32)
    }

    function openDialog(component: Component, height: int, width = 30): void {
        // Kirigami would create the page outside of any window and Qt warns
        // about that, so it gets a finished page.
        const page = component.createObject(root.pageStack);
        root.pageStack.pushDialogLayer(page, {}, {
            width: Kirigami.Units.gridUnit * width,
            height: Kirigami.Units.gridUnit * height
        });
        page.dialog.closing.connect(() => page.destroy(1000));
    }

    /// 1: the changes, 2: the history, 3: the files, as in Backend::StartView
    property int view: 1

    /// What the user has chosen is remembered.
    function show(which: int): void {
        view = which;
        lastView = which;
    }

    Connections {
        target: repository
        function onRepositoryChanged(): void {
            root.view = startView || lastView;
        }
        function onSeveralFound(folders: list<string>): void {
            addSeveralDialog.ask(folders);
        }
        function onNoticed(text: string): void {
            root.showPassiveNotification(text);
        }
    }
    Shortcut {
        sequence: "Ctrl+1"
        enabled: repository.isOpen
        onActivated: root.show(1)
    }
    Shortcut {
        sequence: "Ctrl+2"
        enabled: repository.isOpen
        onActivated: root.show(2)
    }
    Shortcut {
        sequence: "Ctrl+3"
        enabled: repository.isOpen
        onActivated: root.show(3)
    }

    Component {
        id: settingsPage

        SettingsPage {}
    }
    Component {
        id: shortcutsPage

        ShortcutsPage {}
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

    // Above the bar with the buttons, or what is being done over the network
    ErrorMessage {
        parent: root.contentItem
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: remoteMessage.visible ? remoteMessage.height + 2 * Kirigami.Units.largeSpacing : Kirigami.Units.gridUnit * 3 + (requestMessage.visible ? requestMessage.height + Kirigami.Units.largeSpacing : 0)
        }
    }
    RemoteMessage {
        id: remoteMessage

        parent: root.contentItem
        z: 1000
        anchors {
            right: parent.right
            bottom: parent.bottom
            margins: Kirigami.Units.largeSpacing
        }
        width: Math.min(Kirigami.Units.gridUnit * 24, parent.width - Kirigami.Units.largeSpacing * 2)
    }

    // It may stay for long, so not over the button to commit
    RequestMessage {
        id: requestMessage

        parent: root.contentItem
        z: 1000
        anchors {
            right: parent.right
            bottom: parent.bottom
            rightMargin: Kirigami.Units.largeSpacing
            bottomMargin: Kirigami.Units.gridUnit * 3
        }
        width: Math.min(Kirigami.Units.gridUnit * 32, parent.width - Kirigami.Units.largeSpacing * 2)
    }

    QuestionDialog {}
    AuthorDialog {
        id: authorDialog
    }
    CloneDialog {
        id: cloneDialog
    }
    AddDialog {
        id: addSeveralDialog
    }
    property Kirigami.Action cloneAction: Kirigami.Action {
        text: i18n("Clone Repository…")
        icon.name: "download"
        enabled: !remote.busy
        onTriggered: cloneDialog.open()
    }

    readonly property bool showsRepository: repository.isOpen
    onShowsRepositoryChanged: showPage()
    Component.onCompleted: {
        // It may have been opened before the window.
        if (showsRepository) {
            view = startView || lastView;
        }
        showPage();
    }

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
            addAction: root.addAction
            cloneAction: root.cloneAction
            onChooseRequested: folder => {
                folderDialog.currentFolder = "file://" + folder.split("/").map(encodeURIComponent).join("/");
                folderDialog.open();
            }
            newWindowAction: root.newWindowAction
            authorAction: root.authorAction
            shortcutsAction: root.shortcutsAction
            settingsAction: root.settingsAction
            aboutAction: root.aboutAction
        }
    }
    Component {
        id: commitPage

        CommitPage {
            openAction: root.openAction
            authorAction: root.authorAction
            shortcutsAction: root.shortcutsAction
            settingsAction: root.settingsAction
            aboutAction: root.aboutAction
            view: root.view
            onViewRequested: which => root.show(which)
            onConflictsRequested: root.view = 1
        }
    }
}
