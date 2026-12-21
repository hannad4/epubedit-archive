#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

// One EPUB creator, with the optional MARC role and sort name.
struct Creator {
    QString name;
    QString fileAs;
    QString role;

    bool operator==(const Creator &other) const {
        return name == other.name && fileAs == other.fileAs && role == other.role;
    }
    bool operator!=(const Creator &other) const { return !(*this == other); }
};

// The editable metadata of an EPUB. The cover bytes are part of it so that
// undo, the dirty check, and saving all compare the same snapshot.
struct EpubMetadata {
    QString title;
    QString titleSort;
    QList<Creator> creators;
    QString series;
    QString seriesIndex;
    QString description;
    QString publisher;
    QString date;
    QString type;
    QString format;
    QString identifier;
    QString source;
    QString language;
    QStringList subjects;
    QByteArray coverData;
    QString coverMime;

    bool operator==(const EpubMetadata &other) const;
    bool operator!=(const EpubMetadata &other) const { return !(*this == other); }
};

// What was read from the EPUB archive. Kept unchanged while the user edits, so
// a save copy can be made from the original file and cover.
struct EpubBook {
    QString filePath;
    QString opfPath;
    QString packageVersion;
    EpubMetadata metadata;
    QByteArray originalOpf;
    QString coverZipPath;
    QString coverHref;
    QString coverItemId;
    QString coverMediaType;
    QStringList zipEntries;
    qint64 fileSize = 0;
    QDateTime modified;
};

struct EpubReadResult {
    bool ok = false;
    QString error;
    EpubBook book;
};

namespace Epub {

// Reads the package document and cover from an EPUB without changing it.
EpubReadResult read(const QString &path);

// Writes a new EPUB at outputPath. The opened original is never changed.
// Returns an empty string on success, otherwise a message for the user.
QString writeCopy(const EpubBook &book, const EpubMetadata &metadata, const QString &outputPath);

} // namespace Epub
