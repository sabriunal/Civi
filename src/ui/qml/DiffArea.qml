import QtQuick
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The text of a diff, in the colors of its language. Not a TextArea, whose menu would copy
// the signs, too.
TextEdit {
    id: area

    /// A DiffSource
    required property var source
    /// 0 or 1 for the old or the new text alone, or -1 for the whole diff
    property int side: -1

    readonly property bool hasSelection: selectionStart !== selectionEnd
    readonly property string codeTheme: !highlightCode ? "none" : (dark ? darkCodeScheme : lightCodeScheme) || syntaxTheme
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    /// The colors have to be found again; call load().
    signal reloadRequested
    signal menuRequested

    onDarkChanged: Qt.callLater(reloadRequested)
    onCodeThemeChanged: Qt.callLater(reloadRequested)

    // The height of the lines depends on the font.
    readonly property string fontName: codeFontFamily + codeFontSize
    onFontNameChanged: Qt.callLater(startAnew)
    function startAnew(): void {
        clear();
        reloadRequested();
    }

    function load(): void {
        if (highlighter.prepare(source.diff, source.diffPath, codeTheme, dark, side)) {
            clear();
        }
        if (side < 0) {
            text = source.diff;
            return;
        }
        const sideText = source.sideText(side);
        if (text !== sideText) {
            clear();
            highlighter.evenLines();
            insert(0, sideText);
            cursorPosition = 0;
        }
    }

    function selectedCode(): string {
        return side < 0 ? source.code(selectionStart, selectionEnd) : source.sideCode(side, selectionStart, selectionEnd);
    }

    function copyPart(withSigns: bool): void {
        if (side < 0) {
            source.copy(selectionStart, selectionEnd, withSigns);
        } else {
            source.copySide(side, selectionStart, selectionEnd, withSigns);
        }
    }

    padding: Kirigami.Units.smallSpacing
    readOnly: true
    selectByMouse: true
    selectByKeyboard: true
    persistentSelection: true
    activeFocusOnTab: true
    textFormat: TextEdit.PlainText
    font: codeFontFamily ? codeFont : Kirigami.Theme.fixedWidthFont
    tabStopDistance: tabWidth * character.advanceWidth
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

    TextMetrics {
        id: character

        font: area.font
        text: "0"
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
