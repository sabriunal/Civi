import QtQuick
import org.kde.kirigami as Kirigami

// Says that a merge is not finished, or that files have conflicts for another reason.
Kirigami.InlineMessage {
    signal commitRequested

    objectName: "conflictMessage"
    type: Kirigami.MessageType.Warning
    position: Kirigami.InlineMessage.Position.Header
    visible: repository.isMerging || repository.conflictCount > 0
    text: {
        if (repository.conflictCount === 0) {
            return i18n("A merge is not finished yet. There are no conflicts left; commit to finish it.");
        }
        const text = repository.isMerging ? i18n("A merge is not finished yet. Files with conflicts: {count}. Resolve them, then stage them.") : i18n("Files with conflicts: {count}. Resolve them, then stage them.");
        return text.replace("{count}", repository.conflictCount);
    }
    actions: [
        Kirigami.Action {
            text: i18n("Commit…")
            icon.name: "vcs-commit"
            visible: repository.isMerging && repository.conflictCount === 0
            onTriggered: commitRequested()
        },
        Kirigami.Action {
            text: i18n("Abort Merge…")
            icon.name: "dialog-cancel"
            visible: repository.isMerging
            onTriggered: repository.abortMerge()
        }
    ]
}
