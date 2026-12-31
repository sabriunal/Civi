import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Asks for the name of a new branch, tag, stash or remote, for another name of a branch,
// for another address of a remote, or which remote branch a branch follows. It stays open until git has accepted it.
Kirigami.Dialog {
    id: dialog

    /// "branch", "tag", "stash", "remote", "address", "upstream" or "rename"
    property string task
    /// Where the new one starts, or the branch or remote that is changed
    property string subject
    property bool busy: false

    function ask(task: string, subject: string): void {
        dialog.task = task;
        dialog.subject = subject;
        busy = false;
        problem.text = "";
        message.clear();
        address.clear();
        nameField.text = task === "rename" || task === "address" || task === "upstream" ? subject : task === "remote" && repository.remotes.length === 0 ? "origin" : "";
        open();
        nameField.forceActiveFocus();
        nameField.selectAll();
    }
    function changeAddress(name: string, url: string): void {
        ask("address", name);
        address.text = url;
        address.forceActiveFocus();
        address.selectAll();
    }

    function chooseUpstream(branch: string, current: string): void {
        ask("upstream", branch);
        const branches = history.remoteBranches;
        upstreams.model = [{
                id: "",
                name: i18n("None")
            }, ...branches];
        // At first the one that it follows, or else one with the same name
        const place = branches.findIndex(ref => current !== "" ? ref.id === current : ref.name.endsWith("/" + branch));
        upstreams.currentIndex = place + 1;
        upstreams.forceActiveFocus();
    }

    function submit(): void {
        const name = nameField.text.trim();
        if (busy || (name === "" && task !== "stash")) {
            return;
        }
        busy = true;
        if (task === "branch") {
            repository.createBranch(name, subject, switchBox.checked);
        } else if (task === "tag") {
            repository.createTag(name, subject, message.text);
        } else if (task === "remote") {
            repository.addRemote(name, address.text);
        } else if (task === "address") {
            repository.setRemoteUrl(subject, address.text);
        } else if (task === "upstream") {
            repository.setUpstream(subject, upstreams.currentValue);
        } else if (task === "stash") {
            repository.stash(name, untrackedBox.checked);
        } else {
            repository.renameBranch(subject, name);
        }
    }

    objectName: "refDialog"
    title: ({
            branch: i18n("Create Branch"),
            tag: i18n("Create Tag"),
            stash: i18n("Stash Changes"),
            remote: i18n("Add Remote Repository"),
            address: i18n("Change Address"),
            upstream: i18n("Set Upstream Branch")
        })[task] ?? i18n("Rename Branch")
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: ({
                rename: i18n("Rename"),
                stash: i18n("Stash Away"),
                remote: i18n("Add"),
                address: i18n("Change Address"),
                upstream: i18n("Set Upstream")
            })[dialog.task] ?? i18n("Create")
        icon.name: "dialog-ok-apply"
        enabled: !dialog.busy && (nameField.text.trim() !== "" || dialog.task === "stash")
        onTriggered: dialog.submit()
    }

    // A menu that opened this and goes away meanwhile would take the focus.
    onOpened: (task === "address" ? address : task === "upstream" ? upstreams : nameField).forceActiveFocus()

    Connections {
        target: repository
        enabled: dialog.busy
        function onNamed(error: string): void {
            dialog.busy = false;
            problem.text = error;
            if (error === "") {
                dialog.close();
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: problem.text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor

            QtObject {
                id: problem

                property string text
            }
        }
        QQC2.Label {
            id: nameLabel

            text: dialog.task === "stash" ? i18n("Message (optional):") : dialog.task === "upstream" ? i18n("Local branch name:") : i18n("Name:")
        }
        QQC2.TextField {
            id: nameField

            objectName: "refName"
            Layout.fillWidth: true
            enabled: dialog.task !== "address" && dialog.task !== "upstream"
            Accessible.name: nameLabel.text
            onAccepted: dialog.submit()
        }
        QQC2.Label {
            visible: upstreams.visible
            text: i18n("Remote branch:")
        }
        QQC2.ComboBox {
            id: upstreams

            objectName: "upstreamBranch"
            Layout.fillWidth: true
            visible: dialog.task === "upstream"
            textRole: "name"
            valueRole: "id"
            Accessible.name: i18n("Remote branch:")
        }
        QQC2.Label {
            visible: address.visible
            text: i18n("Address:")
        }
        QQC2.TextField {
            id: address

            objectName: "remoteAddress"
            Layout.fillWidth: true
            visible: dialog.task === "remote" || dialog.task === "address"
            placeholderText: "https://…"
            Accessible.name: i18n("Address:")
            onAccepted: dialog.submit()
        }
        QQC2.Label {
            visible: message.visible
            text: i18n("Message (optional):")
        }
        QQC2.TextArea {
            id: message

            objectName: "tagMessage"
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 5
            visible: dialog.task === "tag"
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            Accessible.name: i18n("Message (optional):")
        }
        QQC2.CheckBox {
            id: switchBox

            objectName: "switchToBranch"
            visible: dialog.task === "branch"
            text: i18n("Checkout the created branch")
            checked: true
        }
        QQC2.CheckBox {
            id: untrackedBox

            objectName: "stashUntracked"
            visible: dialog.task === "stash"
            text: i18n("New files, too")
            checked: true
        }
    }
}
