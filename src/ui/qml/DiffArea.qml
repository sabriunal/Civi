import QtQuick
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The text of a diff, in the colors of its language. Not a TextArea, whose menu would copy
// the signs, too.
TextEdit {
    id: area

    /// A DiffSource
    required property var source

    readonly property bool hasSelection: selectionStart !== selectionEnd
    readonly property string codeTheme: syntaxTheme
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    /// The colors have to be found again; call load().
    signal reloadRequested
    signal menuRequested

    onDarkChanged: Qt.callLater(reloadRequested)
    onCodeThemeChanged: Qt.callLater(reloadRequested)

    function load(): void {
        if (highlighter.prepare(source.diff, source.diffPath, codeTheme, dark)) {
            clear();
        }
        text = source.diff;
    }

    function copyPart(withSigns: bool): void {
        source.copy(selectionStart, selectionEnd, withSigns);
    }

    padding: Kirigami.Units.smallSpacing
    readOnly: true
    selectByMouse: true
    selectByKeyboard: true
    persistentSelection: true
    activeFocusOnTab: true
    textFormat: TextEdit.PlainText
    font: Kirigami.Theme.fixedWidthFont
    color: Kirigami.Theme.textColor
    selectionColor: Kirigami.Theme.highlightColor
    selectedTextColor: Kirigami.Theme.highlightedTextColor
    Accessible.name: i18n("Change")

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy)) {
            copyPart(false);
            event.accepted = true;
        }
    }

    DiffHighlighter {
        id: highlighter

        textDocument: area.textDocument
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: point => {
            // Without a selection, the menu is about the hunk under the mouse.
            if (!area.hasSelection) {
                area.cursorPosition = area.positionAt(point.position.x, point.position.y);
            }
            area.menuRequested();
        }
    }
}
