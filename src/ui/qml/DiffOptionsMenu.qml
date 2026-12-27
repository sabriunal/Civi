import QtQuick
import QtQuick.Controls as QQC2

// How all changes are shown. These are settings, too.
QQC2.Menu {
    id: menu

    objectName: "diffOptions"

    component Context: QQC2.MenuItem {
        property int lines

        checkable: true
        autoExclusive: true
        checked: contextLines === lines
        onTriggered: contextLines = lines
    }
    component TabWidth: QQC2.MenuItem {
        property int columns

        text: columns
        checkable: true
        autoExclusive: true
        checked: tabWidth === columns
        onTriggered: tabWidth = columns
    }

    QQC2.MenuItem {
        objectName: "ignoreWhitespace"
        text: i18n("Ignore Whitespace")
        checkable: true
        checked: ignoreWhitespace
        onTriggered: ignoreWhitespace = checked
    }
    QQC2.Menu {
        title: i18n("Lines Around Changes")

        Context {
            text: "3"
            lines: 3
        }
        Context {
            text: "10"
            lines: 10
        }
        Context {
            text: "25"
            lines: 25
        }
        Context {
            text: i18n("Whole File")
            lines: -1
        }
    }
    QQC2.Menu {
        title: i18n("Tab Width")

        TabWidth {
            columns: 2
        }
        TabWidth {
            columns: 4
        }
        TabWidth {
            columns: 8
        }
    }
}
