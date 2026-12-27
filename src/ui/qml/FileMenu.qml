import QtQuick
import QtQuick.Controls as QQC2

// What can be done with the name of a file or folder in the history
QQC2.Menu {
    id: menu

    required property string path

    signal insertRequested(text: string)

    QQC2.MenuItem {
        text: i18n("Copy Name")
        icon.name: "edit-copy"
        onTriggered: repository.copyText(menu.path)
    }
    QQC2.MenuItem {
        text: i18n("Add Name to Message")
        icon.name: "insert-text"
        onTriggered: menu.insertRequested(menu.path)
    }
    QQC2.MenuItem {
        text: i18n("Show History of File")
        icon.name: "view-history"
        onTriggered: {
            history.searchField = 2;
            history.searchText = menu.path;
        }
    }
}
