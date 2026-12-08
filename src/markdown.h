#pragma once

#include <QString>

// Turns a note's Markdown into HTML for the read view. Qt's own Markdown
// parser (GitHub dialect) does the work, so headings, lists, tables, code and
// task lists all render the way Qt's rich text engine expects. The caller
// passes the desktop accent so links follow the theme instead of Qt's blue.
namespace Markdown {

QString render(const QString &markdown, const QString &linkColor = {});

} // namespace Markdown
