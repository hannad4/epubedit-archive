#pragma once

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>

#include <zip.h>

#include "backend.h"
#include "coverprovider.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

using Entries = QList<QPair<QString, QByteArray>>;

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray readAll(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool addZipEntry(zip_t *archive, const QString &name, const QByteArray &data, QList<QByteArray> *storage,
                 bool stored = false) {
    storage->append(data);
    zip_source_t *source = zip_source_buffer(archive, storage->last().constData(),
                                             static_cast<zip_uint64_t>(storage->last().size()), 0);
    if (!source)
        return false;
    const zip_int64_t index = zip_file_add(archive, name.toUtf8().constData(), source, ZIP_FL_ENC_UTF_8);
    if (index < 0) {
        zip_source_free(source);
        return false;
    }
    if (stored && zip_set_file_compression(archive, static_cast<zip_uint64_t>(index), ZIP_CM_STORE, 0) != 0)
        return false;
    return true;
}

// Writes an archive with the mimetype first and stored, like a proper EPUB.
bool writeArchive(const QString &path, const Entries &entries, bool withMimetype = true, bool mimetypeFirst = true) {
    int error = 0;
    zip_t *archive = zip_open(QFile::encodeName(path).constData(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (!archive)
        return false;
    QList<QByteArray> storage;
    bool ok = true;
    if (withMimetype && mimetypeFirst)
        ok = addZipEntry(archive, QStringLiteral("mimetype"), QByteArray("application/epub+zip"), &storage, true);
    for (const auto &entry : entries) {
        if (!ok)
            break;
        if (entry.first == QStringLiteral("mimetype") && withMimetype)
            continue;
        ok = addZipEntry(archive, entry.first, entry.second, &storage, entry.first == QStringLiteral("mimetype"));
    }
    if (ok && withMimetype && !mimetypeFirst)
        ok = addZipEntry(archive, QStringLiteral("mimetype"), QByteArray("application/epub+zip"), &storage, true);
    if (zip_close(archive) != 0)
        ok = false;
    return ok;
}

QByteArray zipEntry(const QString &path, const QString &name) {
    int error = 0;
    zip_t *archive = zip_open(QFile::encodeName(path).constData(), ZIP_RDONLY, &error);
    if (!archive)
        return {};
    QByteArray result;
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS, &stat) == 0) {
        zip_file_t *file = zip_fopen(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS);
        if (file) {
            result.resize(static_cast<qsizetype>(stat.size));
            qsizetype offset = 0;
            while (offset < result.size()) {
                const zip_int64_t got = zip_fread(file, result.data() + offset,
                                                  static_cast<zip_uint64_t>(result.size() - offset));
                if (got <= 0)
                    break;
                offset += static_cast<qsizetype>(got);
            }
            zip_fclose(file);
        }
    }
    zip_close(archive);
    return result;
}

QStringList zipNames(const QString &path) {
    QStringList names;
    int error = 0;
    zip_t *archive = zip_open(QFile::encodeName(path).constData(), ZIP_RDONLY, &error);
    if (!archive)
        return names;
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count; ++i)
        if (const char *name = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0))
            names.append(QString::fromUtf8(name));
    zip_close(archive);
    return names;
}

int zipCompression(const QString &path, const QString &name) {
    int error = 0;
    zip_t *archive = zip_open(QFile::encodeName(path).constData(), ZIP_RDONLY, &error);
    if (!archive)
        return -1;
    int method = -1;
    const zip_int64_t index = zip_name_locate(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS);
    if (index >= 0) {
        zip_stat_t stat;
        zip_stat_init(&stat);
        if (zip_stat_index(archive, static_cast<zip_uint64_t>(index), 0, &stat) == 0)
            method = stat.comp_method;
    }
    zip_close(archive);
    return method;
}

bool parseXmlOk(const QByteArray &xml) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd())
        reader.readNext();
    return !reader.hasError();
}

QByteArray pngBytes(const QColor &color) {
    QImage image(96, 144, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

QString containerXml(const QString &opfPath) {
    return QStringLiteral(R"(<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="%1" media-type="application/oebps-package+xml"/>
  </rootfiles>
</container>
)").arg(opfPath);
}

QByteArray epub2Opf() {
    return QByteArrayLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" unique-identifier="BookId" version="2.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:opf="http://www.idpf.org/2007/opf">
    <dc:title opf:file-as="Minds, Meeting of">Meeting of Minds</dc:title>
    <dc:creator opf:file-as="Chenoweth, Ben" opf:role="aut">Ben Chenoweth</dc:creator>
    <dc:subject>Science fiction</dc:subject>
    <dc:subject>Philosophy</dc:subject>
    <dc:description>A story about minds.</dc:description>
    <dc:publisher>Small Press</dc:publisher>
    <dc:date>1994</dc:date>
    <dc:type>Text</dc:type>
    <dc:format>application/epub+zip</dc:format>
    <dc:identifier id="BookId" opf:scheme="UUID">urn:uuid:11111111-2222-3333-4444-555555555555</dc:identifier>
    <dc:source>Original edition</dc:source>
    <dc:language>en</dc:language>
    <meta name="cover" content="cover-img"/>
    <meta name="calibre:series" content="Old Series"/>
    <meta name="calibre:series_index" content="2"/>
    <meta name="calibre:title_sort" content="Minds, Meeting of"/>
    <meta name="custom:keep" content="yes"/>
  </metadata>
  <manifest>
    <item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>
    <item id="cover-img" href="images/cover.png" media-type="image/png"/>
    <item id="chap1" href="text/chapter1.xhtml" media-type="application/xhtml+xml"/>
  </manifest>
  <spine toc="ncx">
    <itemref idref="chap1"/>
  </spine>
  <guide>
    <reference type="text" href="text/chapter1.xhtml" title="Start"/>
  </guide>
</package>
)");
}

QByteArray epub3Opf() {
    return QByteArrayLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<package xmlns="http://www.idpf.org/2007/opf" unique-identifier="uid" version="3.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:identifier id="uid">urn:isbn:9780000000001</dc:identifier>
    <dc:title id="title">The Third Book</dc:title>
    <meta refines="#title" property="file-as">Third Book, The</meta>
    <dc:creator id="creator1">Ada Lovelace</dc:creator>
    <meta refines="#creator1" property="role" scheme="marc:relators">aut</meta>
    <meta refines="#creator1" property="file-as">Lovelace, Ada</meta>
    <dc:creator id="creator2">Grace Hopper</dc:creator>
    <meta refines="#creator2" property="role" scheme="marc:relators">edt</meta>
    <dc:language>en</dc:language>
    <dc:subject>Computing</dc:subject>
    <dc:subject>History</dc:subject>
    <dc:description>Notes &amp; essays.</dc:description>
    <meta property="belongs-to-collection" id="c01">Computing Lives</meta>
    <meta refines="#c01" property="collection-type">series</meta>
    <meta refines="#c01" property="group-position">3</meta>
    <meta property="dcterms:modified">2026-01-01T00:00:00Z</meta>
    <meta name="custom:keep" content="yes"/>
  </metadata>
  <manifest>
    <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
    <item id="img" href="img/cover%20art.png" media-type="image/png" properties="cover-image"/>
    <item id="c1" href="c1.xhtml" media-type="application/xhtml+xml"/>
  </manifest>
  <spine>
    <itemref idref="c1"/>
  </spine>
</package>
)");
}

QString makeEpub2(const QString &directory, const QString &name = QStringLiteral("book2.epub"),
                  const QByteArray &cover = pngBytes(QColor("#3366cc"))) {
    const QString path = directory + "/" + name;
    Entries entries{
        {QStringLiteral("META-INF/container.xml"), containerXml(QStringLiteral("OEBPS/content.opf")).toUtf8()},
        {QStringLiteral("OEBPS/content.opf"), epub2Opf()},
        {QStringLiteral("OEBPS/toc.ncx"), QByteArrayLiteral("<ncx/>")},
        {QStringLiteral("OEBPS/text/chapter1.xhtml"), QByteArrayLiteral("<html><body>Hello</body></html>")},
        {QStringLiteral("OEBPS/extra/kept.dat"), QByteArrayLiteral("kept bytes")},
    };
    if (!cover.isEmpty())
        entries.append({QStringLiteral("OEBPS/images/cover.png"), cover});
    return writeArchive(path, entries) ? path : QString();
}

QString makeEpub3(const QString &directory, const QString &name = QStringLiteral("book3.epub"),
                  const QByteArray &cover = pngBytes(QColor("#aa5533"))) {
    const QString path = directory + "/" + name;
    Entries entries{
        {QStringLiteral("META-INF/container.xml"), containerXml(QStringLiteral("OEBPS/package.opf")).toUtf8()},
        {QStringLiteral("OEBPS/package.opf"), epub3Opf()},
        {QStringLiteral("OEBPS/nav.xhtml"), QByteArrayLiteral("<html><body><nav epub:type=\"toc\"/></body></html>")},
        {QStringLiteral("OEBPS/c1.xhtml"), QByteArrayLiteral("<html><body>Chapter</body></html>")},
    };
    if (!cover.isEmpty())
        entries.append({QStringLiteral("OEBPS/img/cover art.png"), cover});
    return writeArchive(path, entries) ? path : QString();
}

QByteArray bareOpfXml() {
    return QByteArrayLiteral(R"(<?xml version="1.0"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>Bare</dc:title>
  </metadata>
  <manifest><item id="c1" href="c1.xhtml" media-type="application/xhtml+xml"/></manifest>
  <spine><itemref idref="c1"/></spine>
</package>
)");
}

class FakePicker : public FilePicker {
public:
    using FilePicker::FilePicker;
    int openCalls = 0;
    int coverCalls = 0;
    int saveCalls = 0;
    QUrl lastSaveSuggestion;
    QUrl nextUrl;
    bool answerSaveImmediately = false;

    void openEpub() override { ++openCalls; }
    void openCover() override { ++coverCalls; }
    void saveEpub(const QUrl &suggestedUrl) override {
        ++saveCalls;
        lastSaveSuggestion = suggestedUrl;
        if (answerSaveImmediately)
            emit saveTargetSelected(nextUrl);
    }
};

// The window's item with this objectName. Items made by a Repeater, ListView
// or Loader are not QObject children of the window, so walk the item tree.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

