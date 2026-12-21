#include "backend.h"

#include <QBuffer>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include "coverprovider.h"
#include "filepicker.h"
#include "portalfilepicker.h"

namespace {

constexpr int MaxHistory = 100;
constexpr qint64 MaxCoverFileBytes = 64 * 1024 * 1024;

} // namespace

Backend::Backend(FilePicker *picker, CoverProvider *coverProvider, QObject *parent)
    : QObject(parent), m_picker(picker), m_coverProvider(coverProvider) {
    if (!m_picker)
        m_picker = new PortalFilePicker(this);
    // An injected picker belongs to its caller (tests put it on the stack).
    wirePicker();
    connect(&m_loadWatcher, &QFutureWatcher<LoadOutcome>::finished, this, [this] {
        finishLoad(m_loadWatcher.result());
    });
    connect(&m_saveWatcher, &QFutureWatcher<SaveOutcome>::finished, this, [this] {
        finishSave(m_saveWatcher.result());
    });
}

Backend::~Backend() {
    // The workers hold a QEventLoopLocker and finish on their own.
    m_loadWatcher.disconnect(this);
    m_saveWatcher.disconnect(this);
}

void Backend::wirePicker() {
    connect(m_picker, &FilePicker::epubSelected, this, [this](const QUrl &url) {
        if (url.isLocalFile())
            loadFile(url.toLocalFile());
    });
    connect(m_picker, &FilePicker::saveTargetSelected, this, [this](const QUrl &url) {
        if (url.isLocalFile())
            saveCopy(url.toLocalFile());
    });
    connect(m_picker, &FilePicker::coverSelected, this, [this](const QUrl &url) {
        if (!url.isLocalFile())
            return;
        const QString path = url.toLocalFile();
        const QFileInfo info(path);
        if (!info.exists() || info.size() > MaxCoverFileBytes) {
            setError(tr("The selected image is missing or too large."));
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            setError(tr("Could not read the selected image: %1").arg(file.errorString()));
            return;
        }
        const QByteArray raw = file.readAll();
        QBuffer buffer;
        buffer.setData(raw);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        reader.setDecideFormatFromContent(true);
        const QString format = reader.format().toLower();
        if (format != QStringLiteral("jpeg") && format != QStringLiteral("jpg")
            && format != QStringLiteral("png") && format != QStringLiteral("gif")
            && format != QStringLiteral("webp")) {
            setError(tr("Choose a JPEG, PNG, GIF, or WebP image for the cover."));
            return;
        }
        applyEdit([&](EpubMetadata &metadata) {
            metadata.coverData = raw;
            if (format == QStringLiteral("jpeg") || format == QStringLiteral("jpg"))
                metadata.coverMime = QStringLiteral("image/jpeg");
            else if (format == QStringLiteral("png"))
                metadata.coverMime = QStringLiteral("image/png");
            else if (format == QStringLiteral("gif"))
                metadata.coverMime = QStringLiteral("image/gif");
            else
                metadata.coverMime = QStringLiteral("image/webp");
        });
        setStatus(tr("Cover changed. The new image is written when you save a copy."));
    });
    connect(m_picker, &FilePicker::failed, this, &Backend::setError);
}

void Backend::setBusy(bool value) {
    if (m_busy == value)
        return;
    m_busy = value;
    emit busyChanged();
}

void Backend::setError(const QString &message) {
    if (m_errorMessage == message)
        return;
    m_errorMessage = message;
    emit errorMessageChanged();
}

void Backend::setStatus(const QString &message) {
    if (m_statusMessage == message)
        return;
    m_statusMessage = message;
    emit statusMessageChanged();
}

void Backend::dismissError() {
    setError({});
}

void Backend::clearStatus() {
    setStatus({});
}

QString Backend::fileName() const {
    return m_hasBook ? QFileInfo(m_book.filePath).fileName() : QString();
}

QString Backend::coverUrl() const {
    return hasCover() ? QStringLiteral("image://cover/%1").arg(m_coverRevision) : QString();
}

QVariantList Backend::creators() const {
    QVariantList list;
    for (const Creator &creator : m_metadata.creators)
        list.append(QVariantMap{{QStringLiteral("name"), creator.name},
                                {QStringLiteral("fileAs"), creator.fileAs},
                                {QStringLiteral("role"), creator.role}});
    return list;
}

QUrl Backend::suggestedSaveUrl() const {
    const QFileInfo info(m_book.filePath);
    const QString stem = info.completeBaseName() + QStringLiteral("-edited");
    return QUrl::fromLocalFile(info.absoluteDir().filePath(stem + QStringLiteral(".epub")));
}

void Backend::resetDocument() {
    m_hasBook = false;
    m_book = {};
    m_metadata = {};
    m_savedMetadata = {};
    m_undo.clear();
    m_redo.clear();
    updateCoverPreview();
    emit documentChanged();
    emit metadataChanged();
    emit dirtyChanged();
    emit historyChanged();
    emit revisionChanged();
    emit coverUrlChanged();
}

void Backend::chooseFile() {
    if (m_busy)
        return;
    m_picker->openEpub();
}

void Backend::loadFile(const QString &path) {
    if (m_busy || path.isEmpty())
        return;
    setError({});
    setStatus({});
    setBusy(true);
    const QString absolute = QFileInfo(path).absoluteFilePath();
    m_loadWatcher.setFuture(QtConcurrent::run([absolute] {
        QEventLoopLocker locker;
        const EpubReadResult read = Epub::read(absolute);
        LoadOutcome outcome;
        outcome.ok = read.ok;
        outcome.error = read.error;
        outcome.book = read.book;
        return outcome;
    }));
}

void Backend::finishLoad(const LoadOutcome &outcome) {
    setBusy(false);
    if (!outcome.ok) {
        setError(tr("Could not open the book: %1").arg(outcome.error));
        return;
    }
    m_book = outcome.book;
    m_metadata = m_book.metadata;
    m_savedMetadata = m_metadata;
    m_hasBook = true;
    m_undo.clear();
    m_redo.clear();
    m_coverRevision++;
    updateCoverPreview();
    emit documentChanged();
    emit metadataChanged();
    emit dirtyChanged();
    emit historyChanged();
    emit revisionChanged();
    emit coverUrlChanged();
    setStatus(tr("Opened %1").arg(fileName()));
    emit loaded(m_book.filePath);
}

void Backend::saveCopyDialog() {
    if (m_busy || !m_hasBook)
        return;
    m_picker->saveEpub(suggestedSaveUrl());
}

void Backend::saveCopy(const QString &path) {
    if (m_busy || !m_hasBook || path.isEmpty())
        return;
    setError({});
    setStatus({});
    setBusy(true);
    const EpubBook book = m_book;
    const EpubMetadata metadata = m_metadata;
    const QString absolute = QFileInfo(path).absoluteFilePath();
    m_saveWatcher.setFuture(QtConcurrent::run([book, metadata, absolute] {
        QEventLoopLocker locker;
        SaveOutcome outcome;
        const QString error = Epub::writeCopy(book, metadata, absolute);
        outcome.ok = error.isEmpty();
        outcome.error = error;
        outcome.path = absolute;
        return outcome;
    }));
}

void Backend::finishSave(const SaveOutcome &outcome) {
    setBusy(false);
    if (!outcome.ok) {
        setError(tr("Could not save the copy: %1").arg(outcome.error));
        return;
    }
    // The archive still comes from the opened original; only the saved
    // snapshot changes, so later edits are again marked unsaved.
    m_savedMetadata = m_metadata;
    emit dirtyChanged();
    setStatus(tr("Saved a copy to %1").arg(QDir::toNativeSeparators(outcome.path)));
    emit saved(outcome.path);
}

void Backend::chooseCover() {
    if (m_busy || !m_hasBook)
        return;
    m_picker->openCover();
}

void Backend::removeCover() {
    if (m_busy || !m_hasBook || m_metadata.coverData.isEmpty())
        return;
    applyEdit([](EpubMetadata &metadata) {
        metadata.coverData.clear();
        metadata.coverMime.clear();
    });
    setStatus(tr("Cover removed. Save a copy to write the change."));
}

void Backend::updateCoverPreview() {
    if (m_coverProvider)
        m_coverProvider->setCover(m_metadata.coverData);
}

void Backend::applyEdit(const std::function<void(EpubMetadata &)> &mutate) {
    if (m_busy || !m_hasBook)
        return;
    EpubMetadata next = m_metadata;
    mutate(next);
    if (next == m_metadata)
        return;
    m_undo.append(m_metadata);
    if (m_undo.size() > MaxHistory)
        m_undo.removeFirst();
    m_redo.clear();
    m_metadata = next;
    m_coverRevision++;
    updateCoverPreview();
    emit metadataChanged();
    emit dirtyChanged();
    emit historyChanged();
    emit coverUrlChanged();
}

void Backend::restore(const EpubMetadata &metadata) {
    m_metadata = metadata;
    m_coverRevision++;
    updateCoverPreview();
    emit metadataChanged();
    emit dirtyChanged();
    emit historyChanged();
    emit coverUrlChanged();
    emit revisionChanged();
}

void Backend::undo() {
    if (m_busy || m_undo.isEmpty())
        return;
    m_redo.append(m_metadata);
    const EpubMetadata previous = m_undo.takeLast();
    restore(previous);
}

void Backend::redo() {
    if (m_busy || m_redo.isEmpty())
        return;
    m_undo.append(m_metadata);
    const EpubMetadata next = m_redo.takeLast();
    restore(next);
}

void Backend::setTitle(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.title = value; });
}

void Backend::setTitleSort(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.titleSort = value; });
}

void Backend::setCreatorField(int row, const QString &field, const QString &value) {
    if (row < 0 || row >= m_metadata.creators.size())
        return;
    applyEdit([&](EpubMetadata &metadata) {
        if (row >= metadata.creators.size())
            return;
        Creator &creator = metadata.creators[row];
        if (field == QStringLiteral("name"))
            creator.name = value;
        else if (field == QStringLiteral("fileAs"))
            creator.fileAs = value;
        else if (field == QStringLiteral("role"))
            creator.role = value;
    });
}

void Backend::addCreator() {
    if (!m_hasBook)
        return;
    applyEdit([](EpubMetadata &metadata) {
        metadata.creators.append(Creator{{}, {}, QStringLiteral("aut")});
    });
}

void Backend::removeCreator(int row) {
    if (row < 0 || row >= m_metadata.creators.size())
        return;
    applyEdit([&](EpubMetadata &metadata) {
        if (row < metadata.creators.size())
            metadata.creators.removeAt(row);
    });
}

void Backend::setSeries(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.series = value; });
}

void Backend::setSeriesIndex(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.seriesIndex = value; });
}

void Backend::setDescription(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.description = value; });
}

void Backend::setPublisher(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.publisher = value; });
}

void Backend::setDate(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.date = value; });
}

void Backend::setType(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.type = value; });
}

void Backend::setFormat(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.format = value; });
}

void Backend::setIdentifier(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.identifier = value; });
}

void Backend::setSource(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.source = value; });
}

void Backend::setLanguage(const QString &value) {
    applyEdit([&](EpubMetadata &metadata) { metadata.language = value; });
}

void Backend::setSubjectsText(const QString &value) {
    QStringList subjects;
    for (const QString &part : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            subjects.append(trimmed);
    }
    applyEdit([&](EpubMetadata &metadata) { metadata.subjects = subjects; });
}
