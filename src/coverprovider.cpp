#include "coverprovider.h"

#include <QBuffer>
#include <QImageReader>
#include <QMutexLocker>

void CoverProvider::setCover(const QByteArray &bytes) {
    QImage image;
    if (!bytes.isEmpty()) {
        QBuffer buffer;
        buffer.setData(bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        reader.setDecideFormatFromContent(true);
        image = reader.read();
    }
    QMutexLocker locker(&m_mutex);
    m_image = image;
}

QImage CoverProvider::requestImage(const QString &, QSize *size, const QSize &requestedSize) {
    QMutexLocker locker(&m_mutex);
    if (m_image.isNull())
        return {};
    QImage image = m_image;
    if (requestedSize.isValid() && !requestedSize.isEmpty())
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (size)
        *size = image.size();
    return image;
}
