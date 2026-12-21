#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

// Serves the current cover to QML as image://cover/<revision>. Image loading
// happens on Qt's image thread, so the image is guarded by a mutex.
class CoverProvider : public QQuickImageProvider {
public:
    CoverProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

    void setCover(const QByteArray &bytes);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QMutex m_mutex;
    QImage m_image;
};
