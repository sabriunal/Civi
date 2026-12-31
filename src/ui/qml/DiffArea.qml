import QtQuick
import io.github.sabriunal.Civi
import org.kde.kirigami as Kirigami

// The text of a diff, in the colors of its language. Not a TextArea, whose menu would copy
// the signs, too.
TextEdit {
    id: area

    /// A DiffSource
    required property var source
    /// 0 or 1 for the old or the new text alone, or -1 for the whole diff
    property int side: -1

    /// Whether the mouse and the keys select whole lines, as wanted for staging. DiffLines paints them then.
    property bool wholeLines: false
    // Where the selection of lines started, and its other end
    property int anchorLine: 0
    property int headLine: 0

    readonly property bool hasSelection: selectionStart !== selectionEnd
    readonly property string codeTheme: !highlightCode ? "none" : (dark ? darkCodeScheme : lightCodeScheme) || colorThemes.syntaxTheme
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    /// The colors have to be found again; call load().
    signal reloadRequested
    signal menuRequested

    onDarkChanged: Qt.callLater(reloadRequested)
    onCodeThemeChanged: Qt.callLater(reloadRequested)

    // The height of the lines depends on the font.
    readonly property string usedFont: fontName(font)
    onUsedFontChanged: Qt.callLater(startAnew)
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

    /// Selects the lines from one position to another.
    function selectLines(from: int, to: int): void {
        anchorLine = from;
        headLine = to;
        const start = source.lineStart(side, Math.min(from, to));
        // An empty line is selected with its line break.
        const end = Math.max(start + 1, source.lineEnd(side, Math.max(from, to)));
        if (to < from) {
            select(end, start);
        } else {
            select(start, end);
        }
    }

    /// Only a line that has changed is selected; on others a click just marks the hunk.
    function clickLine(position: int): void {
        const start = source.lineStart(side, position);
        const isOnly = hasSelection && source.lineStart(side, selectionStart) === start && source.lineStart(side, selectionEnd - 1) === start;
        anchorLine = position;
        headLine = position;
        if (!isOnly && source.isChange(side, position)) {
            selectLines(position, position);
        } else {
            deselect();
            cursorPosition = start;
        }
    }

    function extendLines(step: int): void {
        if (!hasSelection) {
            selectLines(cursorPosition, cursorPosition);
            return;
        }
        const next = step < 0 ? source.lineStart(side, headLine) - 1 : source.lineEnd(side, headLine) + 1;
        if (next >= 0 && next < length) {
            selectLines(anchorLine, next);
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
    selectByMouse: !wholeLines
    selectByKeyboard: true
    persistentSelection: true
    activeFocusOnTab: true
    textFormat: TextEdit.PlainText
    font: usesSystemFont ? Kirigami.Theme.fixedWidthFont : codeFont
    tabStopDistance: tabWidth * character.advanceWidth
    color: Kirigami.Theme.textColor
    selectionColor: Kirigami.Theme.highlightColor
    selectedTextColor: Kirigami.Theme.highlightedTextColor
    Accessible.name: i18n("Change")

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy)) {
            copyPart(false);
            event.accepted = true;
        } else if (wholeLines && event.modifiers & Qt.ShiftModifier && [Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right, Qt.Key_Home, Qt.Key_End].includes(event.key)) {
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                extendLines(event.key === Qt.Key_Up ? -1 : 1);
            }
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

    MouseArea {
        anchors.fill: parent
        enabled: area.wholeLines
        preventStealing: true
        cursorShape: enabled ? Qt.ArrowCursor : Qt.IBeamCursor
        onPressed: mouse => {
            area.forceActiveFocus();
            const position = area.positionAt(mouse.x, mouse.y);
            if (mouse.modifiers & Qt.ShiftModifier) {
                area.selectLines(area.hasSelection ? area.anchorLine : area.cursorPosition, position);
            } else {
                area.clickLine(position);
            }
        }
        onPositionChanged: mouse => {
            const position = area.positionAt(mouse.x, mouse.y);
            if (area.source.lineStart(area.side, position) !== area.source.lineStart(area.side, area.headLine)) {
                area.selectLines(area.anchorLine, position);
            }
        }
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
