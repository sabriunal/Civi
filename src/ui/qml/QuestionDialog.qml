import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Asks what git or ssh wants to know, such as a password. The answer is not kept.
Kirigami.Dialog {
    id: dialog

    readonly property bool wantsText: remote.questionKind < 2
    property bool answered: false

    function submit(): void {
        const text = wantsText ? field.text : "yes";
        answered = true;
        field.clear();
        remote.answer(text);
    }

    objectName: "questionDialog"
    title: wantsText ? i18n("Sign In") : i18n("Remote Repository")
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    closePolicy: QQC2.Popup.CloseOnEscape
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: dialog.wantsText ? i18n("OK") : i18n("Continue")
        icon.name: "dialog-ok-apply"
        visible: remote.questionKind !== 3
        onTriggered: dialog.submit()
    }
    // A question that comes while the last one goes away would lose the focus again.
    onOpened: {
        if (wantsText) {
            field.forceActiveFocus();
        }
    }
    onClosed: {
        field.clear();
        if (!answered && remote.question !== "") {
            remote.refuse();
        }
    }

    Connections {
        target: remote
        function onQuestionChanged(): void {
            if (remote.question === "") {
                dialog.answered = true;
                dialog.close();
                return;
            }
            dialog.answered = false;
            field.clear();
            dialog.open();
            if (dialog.wantsText) {
                field.forceActiveFocus();
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.SelectableLabel {
            objectName: "question"
            Layout.fillWidth: true
            text: remote.question
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
        }
        QQC2.TextField {
            id: field

            objectName: "answer"
            Layout.fillWidth: true
            visible: dialog.wantsText
            echoMode: remote.questionKind === 1 ? TextInput.Password : TextInput.Normal
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase
            Accessible.name: remote.question
            onAccepted: dialog.submit()
        }
    }
}
