#include "library.h"

#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQuickTextDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>

namespace {

constexpr qint64 largest = 5 * 1024 * 1024;

bool isScript(const QString &file) {
    const QString suffix = QFileInfo(file).suffix().toLower();
    return suffix == "md" || suffix == "txt" || suffix == "markdown";
}

// A title that can be a file name.
QString cleanTitle(QString title) {
    title.replace('/', '-');
    title.removeIf([](QChar c) { return c.category() == QChar::Other_Control; });
    title = title.trimmed();
    while (title.startsWith('.'))
        title.remove(0, 1);
    // File names hold 255 bytes; leave room for a number and the suffix.
    while (title.toUtf8().size() > 200)
        title.chop(1);
    return title.trimmed();
}

// The text with the line breaks the editor keeps. It would turn the others into
// these by itself, and opening a script would then count as changing it.
QString plainLines(QString text) {
    text.replace("\r\n", "\n");
    text.replace('\r', '\n');
    text.replace(QChar::ParagraphSeparator, '\n');
    return text;
}

} // namespace

QString Library::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Omaprompter";
}

Library::Library(const QString &folder, QObject *parent)
    : QObject(parent), m_folder(folder.isEmpty() ? defaultFolder() : folder) {
    m_save.setSingleShot(true);
    m_save.setInterval(600);
    connect(&m_save, &QTimer::timeout, this, &Library::flush);
    // Editors replace files in several steps; look once they are done.
    m_look.setSingleShot(true);
    m_look.setInterval(120);
    connect(&m_look, &QTimer::timeout, this, &Library::followDisk);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_look.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_look.start(); });
    refresh();
}

Library::~Library() {
    if (!saved())
        flush();
}

QString Library::title() const {
    return m_file.isEmpty() ? QString() : QFileInfo(m_file).completeBaseName();
}

bool Library::decode(const QByteArray &bytes, QString *text) {
    const auto marked = QStringConverter::encodingForData(bytes);
    QStringDecoder decoder(marked.value_or(QStringConverter::Utf8));
    *text = decoder(bytes);
    if (decoder.hasError()) {
        // Not UTF-8, so most likely an old Western text file.
        QStringDecoder latin(QStringConverter::Latin1);
        *text = latin(bytes);
    }
    return !text->contains(QChar(0));
}

bool Library::read(const QString &path, QString *text, QByteArray *bytes) {
    const QString name = QFileInfo(path).fileName();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit failed(tr("Couldn't open %1: %2").arg(name, file.errorString()));
        return false;
    }
    if (file.size() > largest) {
        emit failed(tr("%1 is too large to be a script.").arg(name));
        return false;
    }
    *bytes = file.readAll();
    if (!decode(*bytes, text)) {
        emit failed(tr("%1 isn't a text file.").arg(name));
        return false;
    }
    return true;
}

bool Library::write(const QString &path, const QString &text) {
    QString contents = text;
    if (m_windowsLines)
        contents.replace("\n", "\r\n");
    const QByteArray bytes = contents.toUtf8();
    QDir().mkpath(m_folder);
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        emit failed(tr("Couldn't save %1: %2").arg(QFileInfo(path).fileName(), file.errorString()));
        return false;
    }
    m_disk = bytes;
    return true;
}

QString Library::freeName(const QString &title, const QString &suffix) const {
    QString name = title + suffix;
    for (int n = 2; QFileInfo::exists(path(name)); ++n)
        name = QStringLiteral("%1 %2%3").arg(title).arg(n).arg(suffix);
    return name;
}

void Library::refresh() {
    QStringList files;
    for (const QString &file : QDir(m_folder).entryList(QDir::Files | QDir::Readable))
        if (isScript(file))
            files << file;
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), collator);
    QVariantList scripts;
    for (const QString &file : std::as_const(files))
        scripts << QVariantMap{{"file", file}, {"title", QFileInfo(file).completeBaseName()}};
    if (scripts != m_scripts) {
        m_scripts = scripts;
        emit scriptsChanged();
    }

    // Saving replaces the file, which drops it from the watch.
    if (QFileInfo::exists(m_folder) && !m_watcher.directories().contains(m_folder))
        m_watcher.addPath(m_folder);
    const QString current = m_file.isEmpty() ? QString() : path(m_file);
    for (const QString &watched : m_watcher.files())
        if (watched != current)
            m_watcher.removePath(watched);
    if (!current.isEmpty() && QFileInfo::exists(current) && !m_watcher.files().contains(current))
        m_watcher.addPath(current);
}

void Library::followDisk() {
    refresh();
    if (m_file.isEmpty())
        return;
    QFile file(path(m_file));
    // Unsaved typing is never replaced; saving sorts out who wins.
    if (!saved() || !file.exists() || !file.open(QIODevice::ReadOnly) || file.size() > largest)
        return;
    const QByteArray bytes = file.readAll();
    QString text;
    if (bytes == m_disk || !decode(bytes, &text))
        return;
    m_disk = bytes;
    m_windowsLines = text.contains("\r\n");
    m_text = m_savedText = plainLines(text);
    emit textChanged();
    emit changedOnDisk();
}

void Library::setOpen(const QString &file, const QString &text, const QByteArray &bytes) {
    m_save.stop();
    m_file = file;
    m_disk = bytes;
    m_windowsLines = text.contains("\r\n");
    m_text = m_savedText = plainLines(text);
    refresh();
    // Announced first, so the prompter starts the script from its top rather
    // than taking it for an edit of the one before.
    emit opened();
    emit fileChanged();
    emit textChanged();
    emit savedChanged();
}

void Library::begin(const QString &lastFile, const QString &language) {
    // Trashing the demo leaves the folder, so it doesn't come back.
    if (!language.isEmpty() && !QFileInfo::exists(m_folder) && addDemo(language))
        return;
    auto has = [this](const QString &file) {
        for (const QVariant &script : std::as_const(m_scripts))
            if (script.toMap().value("file") == file)
                return true;
        return false;
    };
    if (!lastFile.isEmpty() && has(lastFile) && open(lastFile))
        return;
    if (!m_scripts.isEmpty() && open(m_scripts.first().toMap().value("file").toString()))
        return;
    create();
}

void Library::attach(QQuickTextDocument *document) {
    if (m_document)
        m_document->disconnect(this);
    m_document = document ? document->textDocument() : nullptr;
    if (!m_document)
        return;
    connect(m_document, &QTextDocument::contentsChanged, this, [this] {
        // The raw text keeps characters, such as non-breaking spaces, that
        // the plain text would quietly replace.
        QString text = m_document->toRawText();
        text.replace(QChar::ParagraphSeparator, '\n');
        edit(text);
    });
}

void Library::edit(const QString &text) {
    if (text == m_text)
        return;
    const bool before = saved();
    m_text = text;
    if (saved())
        m_save.stop();
    else
        m_save.start();
    emit textChanged();
    if (before != saved())
        emit savedChanged();
}

bool Library::flush() {
    m_save.stop();
    if (saved())
        return true;
    // Nothing is written for a new script until there is something in it.
    if (m_file.isEmpty() && m_text.trimmed().isEmpty())
        return true;

    QString file = m_file;
    bool moved = false;
    if (file.isEmpty()) {
        file = freeName(tr("Untitled"), ".md");
        moved = true;
    } else {
        QFile current(path(file));
        if (current.open(QIODevice::ReadOnly) && current.readAll() != m_disk) {
            // Someone else saved it since. Keep both.
            const QFileInfo info(file);
            file = freeName(info.completeBaseName(), '.' + info.suffix());
            moved = true;
            emit failed(tr("%1 was changed by another program, so your version was saved as %2.").arg(m_file, file));
        }
    }
    if (!write(path(file), m_text))
        return false;
    m_savedText = m_text;
    m_file = file;
    refresh();
    if (moved)
        emit fileChanged();
    emit savedChanged();
    return true;
}

void Library::create() {
    emit leaving();
    if (!flush())
        return;
    setOpen({}, {}, {});
}

bool Library::open(const QString &file) {
    if (file == m_file && !file.isEmpty())
        return true;
    emit leaving();
    if (!flush())
        return false;
    QString text;
    QByteArray bytes;
    if (QFileInfo(file).fileName() != file || !read(path(file), &text, &bytes))
        return false;
    setOpen(file, text, bytes);
    return true;
}

bool Library::import(const QUrl &url) {
    const QFileInfo source(url.toLocalFile());
    if (source.dir().canonicalPath() == QDir(m_folder).canonicalPath() && isScript(source.fileName()))
        return open(source.fileName());
    emit leaving();
    if (!flush())
        return false;
    QString text;
    QByteArray bytes;
    if (!read(source.filePath(), &text, &bytes))
        return false;
    const QString title = cleanTitle(source.completeBaseName());
    return add(title.isEmpty() ? tr("Untitled") : title, source.suffix().toLower() == "txt" ? ".txt" : ".md", plainLines(text));
}

bool Library::addDemo(const QString &language) {
    QFile demo;
    for (const QString &code : {language, language.section('-', 0, 0), QStringLiteral("en")}) {
        demo.setFileName(":/demo/" + code + ".md");
        if (demo.open(QIODevice::ReadOnly))
            return add(tr("Demo"), ".md", QString::fromUtf8(demo.readAll()));
    }
    return false;
}

bool Library::add(const QString &title, const QString &suffix, const QString &text) {
    // Opening the same file again finds the copy made the first time.
    if (QFile copy(path(title + suffix)); copy.open(QIODevice::ReadOnly) && copy.readAll() == text.toUtf8())
        return open(title + suffix);
    const QString file = freeName(title, suffix);
    const bool windowsLines = std::exchange(m_windowsLines, false);
    if (!write(path(file), text)) {
        m_windowsLines = windowsLines;
        return false;
    }
    setOpen(file, text, text.toUtf8());
    return true;
}

bool Library::rename(const QString &title) {
    const QString clean = cleanTitle(title);
    if (clean.isEmpty() || clean == this->title())
        return true;
    if (m_file.isEmpty()) {
        // Naming a new script is reason enough to keep it.
        const QString file = freeName(clean, ".md");
        if (!write(path(file), m_text))
            return false;
        m_file = file;
        m_savedText = m_text;
        refresh();
        emit fileChanged();
        emit savedChanged();
        return true;
    }
    if (!flush())
        return false;
    const QString file = clean + '.' + QFileInfo(m_file).suffix();
    // A change of case only is the same file on some disks, never a clash.
    if (QFileInfo::exists(path(file)) && file.compare(m_file, Qt::CaseInsensitive) != 0) {
        emit failed(tr("There is already a script called %1.").arg(clean));
        return false;
    }
    QFile current(path(m_file));
    if (!current.rename(path(file))) {
        emit failed(tr("Couldn't rename %1: %2").arg(m_file, current.errorString()));
        return false;
    }
    m_file = file;
    refresh();
    emit fileChanged();
    return true;
}

bool Library::trash(const QString &file) {
    if (QFileInfo(file).fileName() != file)
        return false;
    const bool open = file == m_file;
    // What was just typed goes along, so it is all there when it's restored.
    if (open && !flush())
        return false;
    // Saving may have kept a second version next to one changed elsewhere.
    const QString target = open ? m_file : file;
    if (!QFile::moveToTrash(path(target))) {
        emit failed(tr("Couldn't move %1 to the trash.").arg(target));
        return false;
    }
    refresh();
    if (open) {
        m_file.clear();
        m_savedText = m_text;
        if (m_scripts.isEmpty() || !this->open(m_scripts.first().toMap().value("file").toString()))
            setOpen({}, {}, {});
    }
    return true;
}

void Library::openFolder() {
    QDir().mkpath(m_folder);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_folder));
}
