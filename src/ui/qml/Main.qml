import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

Kirigami.ApplicationWindow {
    id: root

    title: repository.isOpen ? repository.name : i18n("Civi")
    width: Kirigami.Units.gridUnit * 64
    height: Kirigami.Units.gridUnit * 42
    minimumWidth: Kirigami.Units.gridUnit * 36
    minimumHeight: Kirigami.Units.gridUnit * 24

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.NoNavigationButtons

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
    property Kirigami.Action aboutAction: Kirigami.Action {
        text: i18n("About Civi")
        icon.name: "help-about"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: root.openAbout()
    }

    FolderDialog {
        id: folderDialog

        title: i18n("Open Repository")
        onAccepted: repository.open(selectedFolder)
    }

    function openAbout(): void {
        // Kirigami would create the page outside of any window and Qt warns
        // about that, so it gets a finished page.
        const page = aboutPage.createObject(root.pageStack);
        root.pageStack.pushDialogLayer(page, {}, {
            width: Kirigami.Units.gridUnit * 30,
            height: Kirigami.Units.gridUnit * 32
        });
        page.dialog.closing.connect(() => page.destroy(1000));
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

    header: Kirigami.InlineMessage {
        objectName: "errorMessage"
        type: Kirigami.MessageType.Error
        position: Kirigami.InlineMessage.Position.Header
        // The message is read as HTML, but git writes plain text.
        text: repository.error.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/\n/g, "<br>")
        visible: repository.error !== ""
        actions: Kirigami.Action {
            text: i18n("Close")
            icon.name: "dialog-close"
            onTriggered: repository.clearError()
        }
    }

    readonly property bool showsRepository: repository.isOpen
    onShowsRepositoryChanged: showPage()
    Component.onCompleted: showPage()

    function showPage(): void {
        // A finished page, for the same reason as in openAbout()
        const old = pageStack.currentItem;
        pageStack.clear();
        pageStack.push((showsRepository ? commitPage : welcomePage).createObject(pageStack));
        old?.destroy(1000);
    }

    Component {
        id: welcomePage

        WelcomePage {
            openAction: root.openAction
            aboutAction: root.aboutAction
        }
    }
    Component {
        id: commitPage

        CommitPage {
            openAction: root.openAction
            aboutAction: root.aboutAction
        }
    }
}
