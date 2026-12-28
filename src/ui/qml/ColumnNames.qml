import QtQml

QtObject {
    /// What the user reads for one of the columns of the history
    function of(column: string): string {
        return ({
                subject: i18n("Subject"),
                author: i18n("Author"),
                time: i18n("Date"),
                committer: i18n("Committer"),
                commitTime: i18n("Commit Date"),
                hash: i18n("Hash")
            })[column];
    }
}
