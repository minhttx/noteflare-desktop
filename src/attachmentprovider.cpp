#include "attachmentprovider.h"

#include "backend.h"

#include <QImage>

AttachmentImageProvider::AttachmentImageProvider(Backend *backend)
    : QQuickImageProvider(QQuickImageProvider::Image), m_backend(backend) {}

QImage AttachmentImageProvider::requestImage(const QString &id, QSize *size,
                                             const QSize &requestedSize) {
    // The QML text item keeps the cache-busting query in the id; the backend
    // knows it by the plain attachment id.
    QImage image = m_backend->attachmentImage(id);
    if (size)
        *size = image.size();
    if (!image.isNull() && requestedSize.isValid())
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}
