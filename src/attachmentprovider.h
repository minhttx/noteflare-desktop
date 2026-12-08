#pragma once

#include <QQuickImageProvider>

class Backend;

// Serves decrypted attachment images to the Markdown preview from memory.
// Nothing decrypted is ever written to disk.
class AttachmentImageProvider : public QQuickImageProvider {
public:
    explicit AttachmentImageProvider(Backend *backend);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    Backend *m_backend;
};
