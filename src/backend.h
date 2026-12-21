#pragma once

#include <QFutureWatcher>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QUrl>

#include "epub.h"

class CoverProvider;
class FilePicker;

struct LoadOutcome {
    bool ok = false;
    QString error;
    EpubBook book;
};

struct SaveOutcome {
    bool ok = false;
    QString error;
    QString path;
};

// Owns the open book, its edit history, and the save-copy workflow. File work
// runs on Qt's thread pool; results return to the GUI thread through watchers.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasBook READ hasBook NOTIFY documentChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY documentChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY documentChanged)
    Q_PROPERTY(QString packageVersion READ packageVersion NOTIFY documentChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY coverUrlChanged)
    Q_PROPERTY(bool hasCover READ hasCover NOTIFY coverUrlChanged)

    Q_PROPERTY(QString title READ title NOTIFY metadataChanged)
    Q_PROPERTY(QString titleSort READ titleSort NOTIFY metadataChanged)
    Q_PROPERTY(QVariantList creators READ creators NOTIFY metadataChanged)
    Q_PROPERTY(QString series READ series NOTIFY metadataChanged)
    Q_PROPERTY(QString seriesIndex READ seriesIndex NOTIFY metadataChanged)
    Q_PROPERTY(QString description READ description NOTIFY metadataChanged)
    Q_PROPERTY(QString publisher READ publisher NOTIFY metadataChanged)
    Q_PROPERTY(QString date READ date NOTIFY metadataChanged)
    Q_PROPERTY(QString type READ type NOTIFY metadataChanged)
    Q_PROPERTY(QString format READ format NOTIFY metadataChanged)
    Q_PROPERTY(QString identifier READ identifier NOTIFY metadataChanged)
    Q_PROPERTY(QString source READ source NOTIFY metadataChanged)
    Q_PROPERTY(QString language READ language NOTIFY metadataChanged)
    Q_PROPERTY(QString subjectsText READ subjectsText NOTIFY metadataChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, CoverProvider *coverProvider = nullptr, QObject *parent = nullptr);
    ~Backend() override;

    bool hasBook() const { return m_hasBook; }
    bool busy() const { return m_busy; }
    bool dirty() const { return m_hasBook && m_metadata != m_savedMetadata; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString fileName() const;
    QString filePath() const { return m_hasBook ? m_book.filePath : QString(); }
    QString packageVersion() const { return m_hasBook ? m_book.packageVersion : QString(); }
    QString errorMessage() const { return m_errorMessage; }
    QString statusMessage() const { return m_statusMessage; }
    QString coverUrl() const;
    bool hasCover() const { return !m_metadata.coverData.isEmpty(); }

    QString title() const { return m_metadata.title; }
    QString titleSort() const { return m_metadata.titleSort; }
    QVariantList creators() const;
    QString series() const { return m_metadata.series; }
    QString seriesIndex() const { return m_metadata.seriesIndex; }
    QString description() const { return m_metadata.description; }
    QString publisher() const { return m_metadata.publisher; }
    QString date() const { return m_metadata.date; }
    QString type() const { return m_metadata.type; }
    QString format() const { return m_metadata.format; }
    QString identifier() const { return m_metadata.identifier; }
    QString source() const { return m_metadata.source; }
    QString language() const { return m_metadata.language; }
    QString subjectsText() const { return m_metadata.subjects.join(QStringLiteral(", ")); }

    Q_INVOKABLE void chooseFile();
    Q_INVOKABLE void loadFile(const QString &path);
    Q_INVOKABLE void saveCopyDialog();
    Q_INVOKABLE void saveCopy(const QString &path);
    Q_INVOKABLE void chooseCover();
    Q_INVOKABLE void removeCover();

    Q_INVOKABLE void setTitle(const QString &value);
    Q_INVOKABLE void setTitleSort(const QString &value);
    Q_INVOKABLE void setCreatorField(int row, const QString &field, const QString &value);
    Q_INVOKABLE void addCreator();
    Q_INVOKABLE void removeCreator(int row);
    Q_INVOKABLE void setSeries(const QString &value);
    Q_INVOKABLE void setSeriesIndex(const QString &value);
    Q_INVOKABLE void setDescription(const QString &value);
    Q_INVOKABLE void setPublisher(const QString &value);
    Q_INVOKABLE void setDate(const QString &value);
    Q_INVOKABLE void setType(const QString &value);
    Q_INVOKABLE void setFormat(const QString &value);
    Q_INVOKABLE void setIdentifier(const QString &value);
    Q_INVOKABLE void setSource(const QString &value);
    Q_INVOKABLE void setLanguage(const QString &value);
    Q_INVOKABLE void setSubjectsText(const QString &value);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void dismissError();
    Q_INVOKABLE void clearStatus();

signals:
    void documentChanged();
    void busyChanged();
    void dirtyChanged();
    void historyChanged();
    void metadataChanged();
    void errorMessageChanged();
    void statusMessageChanged();
    void coverUrlChanged();
    // Emitted when undo, redo, or a document load changes fields wholesale.
    void revisionChanged();
    void loaded(const QString &path);
    void saved(const QString &path);

private:
    void wirePicker();
    void setBusy(bool busy);
    void setError(const QString &message);
    void setStatus(const QString &message);
    void applyEdit(const std::function<void(EpubMetadata &)> &mutate);
    void restore(const EpubMetadata &metadata);
    void updateCoverPreview();
    void resetDocument();
    void finishLoad(const LoadOutcome &outcome);
    void finishSave(const SaveOutcome &outcome);
    QUrl suggestedSaveUrl() const;

    FilePicker *m_picker = nullptr;
    CoverProvider *m_coverProvider = nullptr;
    QFutureWatcher<LoadOutcome> m_loadWatcher;
    QFutureWatcher<SaveOutcome> m_saveWatcher;

    bool m_hasBook = false;
    bool m_busy = false;
    EpubBook m_book;
    EpubMetadata m_metadata;
    EpubMetadata m_savedMetadata;
    QList<EpubMetadata> m_undo;
    QList<EpubMetadata> m_redo;
    QString m_errorMessage;
    QString m_statusMessage;
    int m_coverRevision = 0;
};
