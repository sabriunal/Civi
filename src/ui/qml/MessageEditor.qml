import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.sabriunal.Civi

ColumnLayout {
    id: editor

    signal closeRequested

    spacing: 0

    /// What the bar needs when everything in it is below each other
    readonly property real minimumWidth: Math.max(options.firstColumn, options.secondColumn, buttons.implicitWidth) + 2 * Kirigami.Units.smallSpacing
    readonly property real barHeight: bar.height + 2 * Kirigami.Units.smallSpacing
    readonly property real barWidth: width - 2 * Kirigami.Units.smallSpacing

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

            objectName: "message"
            Accessible.name: i18n("Commit message")
            placeholderText: i18n("Commit message")
            background: null
            persistentSelection: true // also while the menu is open
            font: usesSystemFont ? Kirigami.Theme.fixedWidthFont : codeFont
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            // The highlighter reports a change while the area is still empty, and that is not to be kept.
            property bool isLoaded: false
            onTextChanged: {
                if (isLoaded) {
                    repository.message = text;
                }
            }
            Component.onCompleted: {
                text = repository.message;
                isLoaded = true;
                // The style marks a word while it is still written.
                Kirigami.SpellCheck.enabled = false;
            }
            Keys.onPressed: event => {
                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && event.modifiers & Qt.ControlModifier) {
                    repository.commit();
                    event.accepted = true;
                }
            }

            MessageHighlighter {
                id: highlighter

                textDocument: area.textDocument
                checksSpelling: checkSpelling
                language: spellingLanguage
                misspelledColor: Kirigami.Theme.negativeTextColor
                cursorPosition: area.activeFocus ? area.cursorPosition : -1
            }

            // In place of the menu of the style, which only knows its own spell checker
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                cursorShape: Qt.IBeamCursor
                onClicked: mouse => {
                    area.forceActiveFocus();
                    menu.wrong = highlighter.misspelledAt(area.positionAt(mouse.x, mouse.y));
                    menu.popup();
                }
            }

            QQC2.Menu {
                id: menu

                property var wrong: ({})
                readonly property bool isWrong: wrong.word !== undefined

                objectName: "messageMenu"

                Instantiator {
                    model: menu.wrong.suggestions ?? []
                    delegate: QQC2.MenuItem {
                        required property string modelData

                        objectName: "suggestion"
                        text: modelData
                        onTriggered: {
                            const wrong = menu.wrong;
                            area.remove(wrong.start, wrong.end);
                            area.insert(wrong.start, modelData);
                        }
                    }
                    onObjectAdded: (index, object) => menu.insertItem(index, object)
                    onObjectRemoved: (index, object) => menu.removeItem(object)
                }
                QQC2.MenuItem {
                    text: i18n("No suggestions")
                    enabled: false
                    visible: menu.isWrong && menu.wrong.suggestions.length === 0
                    height: visible ? implicitHeight : 0
                }
                QQC2.MenuSeparator {
                    visible: menu.isWrong
                    height: visible ? implicitHeight : 0
                }
                QQC2.MenuItem {
                    objectName: "addToDictionary"
                    text: i18n("Add to Dictionary")
                    visible: menu.isWrong
                    height: visible ? implicitHeight : 0
                    onTriggered: highlighter.accept(menu.wrong.word, true)
                }
                QQC2.MenuItem {
                    objectName: "ignoreWord"
                    text: i18n("Ignore Word")
                    visible: menu.isWrong
                    height: visible ? implicitHeight : 0
                    onTriggered: highlighter.accept(menu.wrong.word, false)
                }
                QQC2.MenuItem {
                    text: i18n("Check spelling")
                    checkable: true
                    checked: checkSpelling
                    onToggled: checkSpelling = checked
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: i18n("Undo")
                    icon.name: "edit-undo"
                    enabled: area.canUndo
                    onTriggered: area.undo()
                }
                QQC2.MenuItem {
                    text: i18n("Redo")
                    icon.name: "edit-redo"
                    enabled: area.canRedo
                    onTriggered: area.redo()
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: i18n("Cut")
                    icon.name: "edit-cut"
                    enabled: area.selectedText !== ""
                    onTriggered: area.cut()
                }
                QQC2.MenuItem {
                    text: i18n("Copy")
                    icon.name: "edit-copy"
                    enabled: area.selectedText !== ""
                    onTriggered: area.copy()
                }
                QQC2.MenuItem {
                    text: i18n("Paste")
                    icon.name: "edit-paste"
                    enabled: area.canPaste
                    onTriggered: area.paste()
                }
                QQC2.MenuItem {
                    text: i18n("Select All")
                    icon.name: "edit-select-all"
                    enabled: area.length > 0
                    onTriggered: area.selectAll()
                }
            }
        }
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    // The buttons go below the options if they would not fit beside them.
    GridLayout {
        id: bar

        Layout.margins: Kirigami.Units.smallSpacing
        columns: options.implicitWidth + columnSpacing + buttons.implicitWidth <= editor.barWidth ? 2 : 1
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.smallSpacing

        GridLayout {
            id: options

            readonly property real firstColumn: Math.max(amendBox.implicitWidth, signBox.implicitWidth)
            readonly property real secondColumn: Math.max(signOffBox.implicitWidth, hooksBox.implicitWidth)

            objectName: "commitOptions"
            columns: firstColumn + columnSpacing + secondColumn <= editor.barWidth ? 2 : 1
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: 0

            QQC2.CheckBox {
                id: amendBox

                objectName: "amend"
                text: i18n("Amend previous commit")
                enabled: repository.hasCommits
                checked: repository.amend
                onToggled: repository.amend = checked
            }
            QQC2.CheckBox {
                id: signOffBox

                objectName: "signOff"
                text: i18n("Add Signed-off-by signature")
                checked: repository.signOff
                onToggled: repository.signOff = checked
            }
            QQC2.CheckBox {
                id: signBox

                objectName: "sign"
                text: i18n("Add signature")
                checked: repository.sign
                onToggled: repository.sign = checked
            }
            QQC2.CheckBox {
                id: hooksBox

                objectName: "skipHooks"
                text: i18n("Skip commit hooks once")
                checked: repository.skipHooks
                onToggled: repository.skipHooks = checked
            }
        }
        RowLayout {
            id: buttons

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignBottom
            spacing: Kirigami.Units.largeSpacing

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
}
