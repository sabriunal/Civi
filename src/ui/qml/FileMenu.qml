import QtQuick
import QtQuick.Controls as QQC2

// What can be done with the name of a file or folder in the history or the tree
QQC2.Menu {
    id: menu

    objectName: "fileMenu"
    required property string path
    /// Where the path is in the folder of the open repository, with a slash at the end; for that of a submodule
    property string folder: ""
    property bool hasHistory: true

    signal historyRequested(path: string)

    property bool isThere: false
    onAboutToShow: isThere = repository.hasFile(folder + path)

    QQC2.MenuItem {
        objectName: "openFile"
        text: i18n("Open File")
        icon.name: "document-open"
        // As it is now, which may be after it was deleted or renamed
        enabled: menu.isThere
        onTriggered: repository.openFileAt(menu.folder + menu.path)
    }
    QQC2.MenuItem {
        objectName: "openFolderOf"
        text: i18n("Open Containing Folder")
        icon.name: "folder-open"
        onTriggered: repository.openFolderOf(menu.folder + menu.path)
    }
    QQC2.MenuSeparator {}
    QQC2.MenuItem {
        objectName: "copyPath"
        text: i18n("Copy File Path")
        icon.name: "edit-copy"
        onTriggered: repository.copyText(menu.path)
    }
    QQC2.MenuItem {
        text: i18n("Show History of File")
        visible: menu.hasHistory
        height: visible ? implicitHeight : 0
        icon.name: "view-history"
        onTriggered: menu.historyRequested(menu.path)
    }
}
