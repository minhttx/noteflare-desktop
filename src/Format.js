.pragma library

// Qt's locale-aware short formats, so dates follow the Omarchy language.
// Callers pass translator.language only to make the binding notice a switch.
function dateTime(ms, language) {
    if (!ms)
        return ""
    return Qt.formatDateTime(new Date(ms))
}

function date(ms, language) {
    if (!ms)
        return ""
    return Qt.formatDate(new Date(ms))
}

function time(ms, language) {
    if (!ms)
        return ""
    return Qt.formatTime(new Date(ms))
}
