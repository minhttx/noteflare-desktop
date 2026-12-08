#include "markdown.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

namespace Markdown {

QString render(const QString &markdown, const QString &linkColor) {
    QTextDocument document;
    document.setMarkdown(markdown, QTextDocument::MarkdownDialectGitHub);
    // Qt's HTML export spells links in the platform palette's link colour, and
    // Omarchy's palette changes with the theme. Paint the anchors themselves so
    // the read view follows the accent whatever the desktop would have picked.
    if (!linkColor.isEmpty()) {
        for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                QTextCharFormat format = fragment.charFormat();
                if (!format.isAnchor())
                    continue;
                QTextCursor cursor(&document);
                cursor.setPosition(fragment.position());
                cursor.setPosition(fragment.position() + fragment.length(),
                                   QTextCursor::KeepAnchor);
                format.setForeground(QColor(linkColor));
                cursor.setCharFormat(format);
            }
        }
    }
    return document.toHtml();
}

} // namespace Markdown
