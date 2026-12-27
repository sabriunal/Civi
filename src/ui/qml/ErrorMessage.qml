import org.kde.kirigami as Kirigami

// What went wrong last; every window shows it.
Kirigami.InlineMessage {
    objectName: "errorMessage"
    type: Kirigami.MessageType.Error
    position: Kirigami.InlineMessage.Position.Header
    // The message is read as HTML, but git writes plain text.
    text: repository.error.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/\n/g, "<br>")
    visible: repository.error !== ""
    actions: Kirigami.Action {
        text: i18n("Close")
        icon.name: "dialog-close"
        onTriggered: repository.clearError()
    }
}
