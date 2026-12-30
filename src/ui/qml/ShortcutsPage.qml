import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

// Every shortcut of Civi. They are set where they are used, so a new one has to be added here, too.
FormCard.FormCardPage {
    id: page

    readonly property var dialog: QQC2.ApplicationWindow.window

    objectName: "shortcutsPage"
    title: i18n("Keyboard Shortcuts")

    component Keys: FormCard.FormTextDelegate {
        id: entry

        required property var keys

        // Not every desktop has keys for each of the standard ones.
        visible: label.text !== ""
        trailing: QQC2.Label {
            id: label

            text: shortcutText(entry.keys)
            color: Kirigami.Theme.disabledTextColor
        }
    }

    FormCard.FormHeader {
        title: i18n("General")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("New Window")
            keys: StandardKey.New
        }
        Keys {
            text: i18n("Open Repository…")
            keys: StandardKey.Open
        }
        Keys {
            text: i18n("Settings")
            keys: StandardKey.Preferences
        }
        Keys {
            text: i18n("Keyboard Shortcuts")
            keys: "Ctrl+F1"
        }
        Keys {
            text: i18n("Quit")
            keys: StandardKey.Quit
        }
    }

    FormCard.FormHeader {
        title: i18n("Repository")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("Changes")
            keys: "Ctrl+1"
        }
        Keys {
            text: i18n("History")
            keys: "Ctrl+2"
        }
        Keys {
            text: i18n("Files")
            keys: "Ctrl+3"
        }
        Keys {
            text: i18n("Search")
            keys: StandardKey.Find
        }
        Keys {
            text: i18n("Refresh")
            keys: StandardKey.Refresh
        }
        Keys {
            text: i18n("Commit…")
            keys: "Ctrl+Return"
        }
        Keys {
            text: i18n("Previous File")
            keys: "Ctrl+PgUp"
        }
        Keys {
            text: i18n("Next File")
            keys: "Ctrl+PgDown"
        }
    }

    FormCard.FormHeader {
        title: i18n("Changes")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("Stage or unstage the file")
            keys: "Space"
        }
        Keys {
            text: i18n("Show the changes of all files in the group")
            keys: StandardKey.SelectAll
        }
        Keys {
            text: i18n("Stage or unstage the hunk or the selected lines")
            keys: "Ctrl+Shift+S"
        }
        Keys {
            text: i18n("Previous Hunk")
            keys: "Ctrl+Up"
        }
        Keys {
            text: i18n("Next Hunk")
            keys: "Ctrl+Down"
        }
        Keys {
            text: i18n("Add to Message")
            keys: "Ctrl+Shift+M"
        }
    }

    FormCard.FormHeader {
        title: i18n("Window with the message")
    }
    FormCard.FormCard {
        Keys {
            text: i18n("Commit")
            keys: "Ctrl+Return"
        }
        Keys {
            text: i18n("Previous Messages")
            keys: "Ctrl+H"
        }
        Keys {
            text: i18n("Earlier Message")
            keys: "Ctrl+Shift+PgUp"
        }
        Keys {
            text: i18n("Later Message")
            keys: "Ctrl+Shift+PgDown"
        }
        Keys {
            text: i18n("Close")
            keys: StandardKey.Cancel
        }
    }
}
