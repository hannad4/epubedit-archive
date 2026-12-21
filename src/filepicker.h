#pragma once

#include <QObject>
#include <QUrl>

// The file dialogs the app needs. Tests inject a fake so no desktop portal is
// required to exercise open and save.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openEpub() = 0;
    virtual void saveEpub(const QUrl &suggestedUrl) = 0;
    virtual void openCover() = 0;

signals:
    void epubSelected(const QUrl &url);
    void saveTargetSelected(const QUrl &url);
    void coverSelected(const QUrl &url);
    void failed(const QString &message);
};
