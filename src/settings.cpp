#include "settings.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>

namespace {

struct Range {
    double low, high;
};

const QHash<QString, Range> &ranges() {
    static const QHash<QString, Range> ranges{
        {"textSize", {4, 30}},   {"lineSpacing", {.9, 2.5}}, {"margin", {0, 35}},
        {"readingLine", {5, 95}}, {"countdown", {0, 15}},     {"speed", {40, 400}},
        {"voiceLead", {-1, 2}},
    };
    return ranges;
}

const QHash<QString, QStringList> &choices() {
    static const QHash<QString, QStringList> choices{
        {"align", {"left", "center"}},
        {"pageKeys", {"sections", "play"}},
        {"voiceModel", {"fastconformer", "nemotron"}},
    };
    return choices;
}

} // namespace

QVariantMap Settings::defaults() {
    return {
        // Percent of the prompter's shorter side, so a look carries over from
        // one monitor to another.
        {"textSize", 12.0},
        {"lineSpacing", 1.25},
        {"margin", 8.0},
        {"font", QString()},
        {"align", QStringLiteral("left")},
        // White on black whatever the theme: a prompter's glass shows black
        // as clear, and anything lighter as haze in front of the camera.
        {"textColor", QStringLiteral("#ffffff")},
        {"backgroundColor", QStringLiteral("#000000")},
        {"cueColor", QStringLiteral("#ffd60a")},
        {"readingLine", 35.0},
        {"showReadingLine", true},
        {"showProgress", true},
        {"mirrorHorizontal", false},
        {"mirrorVertical", false},
        {"countdown", 3.0},
        {"speed", 140.0},
        {"followVoice", false},
        {"voiceModel", QStringLiteral("fastconformer")},
        // Lines, as the eyes are ahead of the voice, and not everyone's as far.
        {"voiceLead", .25},
        {"pageKeys", QStringLiteral("sections")},
        {"monitor", QVariantMap()},
        {"lastScript", QString()},
    };
}

QVariant Settings::checked(const QString &key, const QVariant &value, const QVariant &fallback) {
    if (const auto range = ranges().constFind(key); range != ranges().constEnd()) {
        bool number = false;
        double wanted = value.toDouble(&number);
        // Shown and used as whole numbers, so kept as them.
        if (key == "speed" || key == "countdown")
            wanted = std::round(wanted);
        return number && std::isfinite(wanted) ? qBound(range->low, wanted, range->high) : fallback;
    }
    if (choices().contains(key))
        return choices().value(key).contains(value.toString()) ? value.toString() : fallback;
    if (key.endsWith("Color")) {
        const QColor color(value.toString().trimmed());
        return color.isValid() ? color.name() : fallback;
    }
    if (fallback.typeId() == QMetaType::Bool)
        return value.typeId() == QMetaType::Bool ? value : fallback;
    if (fallback.typeId() == QMetaType::QVariantMap)
        return value.typeId() == QMetaType::QVariantMap ? value : fallback;
    return value.typeId() == QMetaType::QString ? value : fallback;
}

QString Settings::defaultFile() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/teleprompter/settings.json";
}

Settings::Settings(const QString &file, QObject *parent)
    : QObject(parent), m_file(file.isEmpty() ? defaultFile() : file), m_values(defaults()) {
    m_save.setSingleShot(true);
    m_save.setInterval(400);
    connect(&m_save, &QTimer::timeout, this, &Settings::flush);

    QFile saved(m_file);
    if (!saved.open(QIODevice::ReadOnly))
        return;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(saved.readAll(), &error);
    if (!document.isObject()) {
        // Set aside rather than overwritten, in case it was edited by hand.
        QFile::remove(m_file + ".broken");
        QFile::rename(m_file, m_file + ".broken");
        return;
    }
    const QVariantMap stored = document.object().toVariantMap();
    for (auto it = m_values.begin(); it != m_values.end(); ++it)
        if (stored.contains(it.key()))
            it.value() = checked(it.key(), stored.value(it.key()), it.value());
}

Settings::~Settings() {
    flush();
}

void Settings::set(const QString &key, const QVariant &value) {
    const auto current = m_values.constFind(key);
    if (current == m_values.constEnd())
        return;
    const QVariant next = checked(key, value, *current);
    if (next == *current)
        return;
    m_values.insert(key, next);
    m_changed = true;
    m_save.start();
    emit changed();
}

void Settings::reset() {
    QVariantMap fresh = defaults();
    for (const QString key : {"monitor", "lastScript", "voiceModel"})
        fresh.insert(key, m_values.value(key));
    if (fresh == m_values)
        return;
    m_values = fresh;
    m_changed = true;
    m_save.start();
    emit changed();
}

void Settings::flush() {
    m_save.stop();
    if (!m_changed)
        return;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    file.setDirectWriteFallback(false);
    const QByteArray contents = QJsonDocument(QJsonObject::fromVariantMap(m_values)).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        emit failed(tr("Couldn't save the settings: %1").arg(file.errorString()));
        return;
    }
    m_changed = false;
}
