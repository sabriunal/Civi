import QtQuick
import org.kde.kirigami as Kirigami

// Says that a merge or a picked commit is not finished, or that files have conflicts for another reason.
Kirigami.InlineMessage {
    signal commitRequested

    objectName: "conflictMessage"
    type: Kirigami.MessageType.Warning
    position: Kirigami.InlineMessage.Position.Header
    visible: repository.isMerging || repository.conflictCount > 0
    text: {
        if (repository.isPicking) {
            if (repository.conflictCount > 0) {
                return i18n("A cherry-pick is not finished yet. Files with conflicts: {count}. Resolve them, then stage them.").replace("{count}", repository.conflictCount);
            }
            return repository.stagedCount > 0 ? i18n("A cherry-pick is not finished yet. There are no conflicts left; commit to finish it.") : i18n("A cherry-pick is not finished yet, but nothing is staged. Stage something, or abort.");
        }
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
            visible: repository.isMerging && repository.conflictCount === 0 && (!repository.isPicking || repository.stagedCount > 0)
            onTriggered: commitRequested()
        },
        Kirigami.Action {
            objectName: "abortMerge"
            text: repository.isPicking ? i18n("Abort Cherry-Pick…") : i18n("Abort Merge…")
            icon.name: "dialog-cancel"
            visible: repository.isMerging
            onTriggered: repository.abortMerge()
        }
    ]
}
