import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

ColumnLayout {
    id: editor

    signal closeRequested

    spacing: 0

    // Which of the past messages is shown; -1 for the new one, which is kept meanwhile
    property int past: -1
    property string newText

    function usePast(index: int): void {
        if (past < 0) {
            newText = area.text;
        }
        past = index;
        // Not by setting the text, so that undo brings back what was there.
        area.remove(0, area.length);
        area.insert(0, index < 0 ? newText : repository.pastMessages[index].text);
        area.cursorPosition = 0;
        focusText();
    }

    function focusText(): void {
        area.forceActiveFocus();
    }

    readonly property int subjectLength: area.text.split("\n", 1)[0].length

    /// Puts text where the cursor is, in place of what is selected.
    function insert(text: string): void {
        area.remove(area.selectionStart, area.selectionEnd);
        // Whole lines end with a line break, which is rarely wanted in a sentence.
        area.insert(area.cursorPosition, text.replace(/\r/g, "").replace(/\n$/, ""));
        area.forceActiveFocus();
    }

    Connections {
        target: repository
        function onPastMessagesChanged(): void {
            editor.past = -1; // The places have changed.
        }
        function onMessageChanged(): void {
            if (area.text !== repository.message) {
                area.text = repository.message;
            }
        }
    }

    readonly property bool checksSpelling: checkSpelling
    readonly property string dictionary: spellingLanguage
    onChecksSpellingChanged: area.updateSpelling()
    onDictionaryChanged: {
        // It is only read at the start.
        area.restartsSpelling = true;
        area.Kirigami.SpellCheck.enabled = false;
        area.restartsSpelling = false;
        area.updateSpelling();
    }

    TextMetrics {
        id: subjectColumns

        font: area.font
        text: "0".repeat(subjectColumn)
    }
    TextMetrics {
        id: bodyColumns

        font: area.font
        text: "0".repeat(bodyColumn)
    }

    QQC2.ScrollView {
        id: scroll

        Layout.fillWidth: true
        Layout.fillHeight: true
        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false
        background: Rectangle {
            color: Kirigami.Theme.backgroundColor
            clip: true

            // Where the first line should end, and where the others should be broken
            Rectangle {
                objectName: "subjectGuide"
                visible: showSubjectGuide
                x: area.leftPadding + subjectColumns.advanceWidth
                y: area.topPadding - scroll.contentItem.contentY
                width: 1
                height: subjectColumns.height
                color: Kirigami.Theme.disabledTextColor
            }
            Rectangle {
                objectName: "bodyGuide"
                visible: showBodyGuide
                x: area.leftPadding + bodyColumns.advanceWidth
                width: 1
                height: parent.height
                color: Kirigami.Theme.disabledTextColor
                opacity: 0.4
            }
        }

        QQC2.TextArea {
            id: area

            // The style checks the spelling, and its context menu can also turn that on and off.
            function updateSpelling(): void {
                Kirigami.SpellCheck.enabled = checkSpelling;
            }
            Kirigami.SpellCheck.onEnabledChanged: {
                if (!restartsSpelling) {
                    checkSpelling = Kirigami.SpellCheck.enabled;
                }
            }
            property bool restartsSpelling: false

            objectName: "message"
            Accessible.name: i18n("Commit message")
            placeholderText: i18n("Commit message")
            background: null
            font: codeFontFamily ? codeFont : Kirigami.Theme.fixedWidthFont
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            onTextChanged: repository.message = text
            Component.onCompleted: {
                text = repository.message;
                updateSpelling();
            }
            Keys.onPressed: event => {
                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && event.modifiers & Qt.ControlModifier) {
                    repository.commit();
                    event.accepted = true;
                }
            }
        }
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    RowLayout {
        Layout.margins: Kirigami.Units.smallSpacing
        spacing: Kirigami.Units.largeSpacing

        QQC2.CheckBox {
            objectName: "amend"
            text: i18n("Amend previous commit")
            enabled: repository.hasCommits
            checked: repository.amend
            onToggled: repository.amend = checked
        }
        QQC2.ToolButton {
            objectName: "commitOptions"
            text: i18n("Options")
            icon.name: "configure"
            down: pressed || options.visible
            onClicked: options.popup(this, 0, -options.height)

            QQC2.Menu {
                id: options

                QQC2.MenuItem {
                    text: i18n("Add Signed-off-by signature")
                    checkable: true
                    checked: repository.signOff
                    onToggled: repository.signOff = checked
                }
                QQC2.MenuItem {
                    text: i18n("Add signature")
                    checkable: true
                    checked: repository.sign
                    onToggled: repository.sign = checked
                }
                QQC2.MenuItem {
                    text: i18n("Skip commit hooks once")
                    checkable: true
                    checked: repository.skipHooks
                    onToggled: repository.skipHooks = checked
                }
            }
        }
        Item {
            Layout.fillWidth: true
        }
        QQC2.Label {
            objectName: "subjectLength"
            text: editor.subjectLength
            visible: editor.subjectLength > 0
            color: editor.subjectLength > 72 ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.disabledTextColor
            Accessible.name: i18n("Length of the first line")

            HoverHandler {
                id: hover
            }
            QQC2.ToolTip.text: i18n("Length of the first line; up to 72 is common")
            QQC2.ToolTip.visible: hover.hovered
        }
        QQC2.Button {
            text: i18n("Close")
            icon.name: "dialog-close"
            onClicked: editor.closeRequested()

            QQC2.ToolTip.text: i18n("The message is kept")
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        QQC2.Button {
            objectName: "commit"
            text: i18n("Commit")
            icon.name: "vcs-commit"
            enabled: repository.canCommit
            onClicked: repository.commit()
        }
    }
}
