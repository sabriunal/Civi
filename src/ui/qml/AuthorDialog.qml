import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The name and e-mail address in new commits: for all repositories, or only for the open one
Kirigami.Dialog {
    id: dialog

    property bool wasOnlyHere: false
    readonly property bool canSave: name.text.trim() !== "" && email.text.trim() !== ""

    function ask(): void {
        const own = repository.author(true);
        wasOnlyHere = repository.isOpen && (own.name !== "" || own.email !== "");
        onlyHere.checked = wasOnlyHere;
        problem.text = "";
        fill();
        open();
    }
    /// What is missing in the repository is taken from the details for all, as git does.
    function fill(): void {
        const all = repository.author(false);
        const own = onlyHere.checked ? repository.author(true) : all;
        name.text = own.name || all.name;
        email.text = own.email || all.email;
    }
    function submit(): void {
        if (canSave) {
            problem.text = repository.setAuthor(name.text, email.text, onlyHere.checked);
            if (problem.text === "") {
                close();
            }
        }
    }

    objectName: "authorDialog"
    title: i18n("Author Details")
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: i18n("Save")
        icon.name: "document-save"
        enabled: dialog.canSave
        onTriggered: dialog.submit()
    }
    onOpened: name.forceActiveFocus()

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.CheckBox {
            id: onlyHere

            objectName: "authorOnlyHere"
            Layout.fillWidth: true
            visible: repository.isOpen
            text: i18n("Use other details in “{name}”").replace("{name}", () => repository.name)
            onToggled: dialog.fill()
        }
        QQC2.Label {
            text: i18n("Name:")
        }
        QQC2.TextField {
            id: name

            objectName: "authorName"
            Layout.fillWidth: true
            Accessible.name: i18n("Name:")
            onAccepted: dialog.submit()
        }
        QQC2.Label {
            text: i18n("E-mail:")
        }
        QQC2.TextField {
            id: email

            objectName: "authorEmail"
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhEmailCharactersOnly
            Accessible.name: i18n("E-mail:")
            onAccepted: dialog.submit()
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: {
                if (isSandboxed && !onlyHere.checked) {
                    return dialog.wasOnlyHere ? i18n("Civi uses these in all repositories. The other details of this repository are removed. Git in a terminal keeps its own.") : i18n("Civi uses these in all repositories without details of their own. Git in a terminal keeps its own.");
                }
                if (onlyHere.checked) {
                    return i18n("These are only used in this repository.");
                }
                return dialog.wasOnlyHere ? i18n("These are used in all repositories. The other details of this repository are removed.") : i18n("These are used in all repositories without details of their own.");
            }
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        QQC2.Label {
            id: problem

            objectName: "authorProblem"
            Layout.fillWidth: true
            visible: text !== ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
        }
    }
}
