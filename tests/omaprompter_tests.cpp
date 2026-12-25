#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

#include "app.h"
#include "cli.h"
#include "drmoutput.h"
#include "follower.h"
#include "prompttext.h"
#include "script.h"
#include "soundbands.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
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

QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Stands in for the desktop's file dialog.
class FakePicker : public FilePicker {
public:
    void openScript() override { ++asked; }
    int asked = 0;
};

// Stands in for a prompter the desktop leaves alone, and keeps what it shows.
class FakeOutput : public Output {
public:
    QList<Monitor> monitors() const override { return plugged ? QList<Monitor>{prompter} : QList<Monitor>(); }
    QSize start(const QString &name, QString *why) override {
        if (!problem.isEmpty()) {
            *why = problem;
            return {};
        }
        on = name;
        return prompter.size;
    }
    void stop() override {
        on.clear();
        m_next.stop();
    }
    void show(const QImage &image) override {
        early += m_next.isActive();
        frame = image.copy();
        ++frames;
        m_next.start(5);
    }
    void plug(bool in) {
        plugged = in;
        emit changed();
    }

    FakeOutput() {
        m_next.setSingleShot(true);
        connect(&m_next, &QTimer::timeout, this, &Output::shown);
    }

    Monitor prompter{"IDI", "Elgato Prom.", "", "DVI-I-1", {1024, 600}, true};
    bool plugged = true;
    QString problem, on;
    QImage frame;
    int frames = 0, early = 0;

private:
    QTimer m_next;
};

// Stands in for a microphone and someone reading aloud into it.
class FakeEar : public Ear {
public:
    void start(const QString &with) override {
        on = true;
        model = with;
        ++starts;
        said.clear();
    }
    void stop() override { on = false; }
    QString microphone() const override { return on ? "Desk microphone" : QString(); }
    void say(const QString &words) {
        for (const QString &word : words.split(' ')) {
            said << word;
            emit heard(said.last(std::min<qsizetype>(said.size(), 32)), int(said.size()));
        }
    }
    bool on = false;
    int starts = 0;
    QString model;
    QStringList said;
};

// Files with the names and sizes of a speech model's, and nothing in them.
bool pretendVoiceModel(const QString &voice, int which = 0) {
    const auto source = VoiceModel::all()[which];
    const QString folder = voice + '/' + source.id;
    bool made = QDir().mkpath(folder);
    for (const auto &file : source.files) {
        QFile empty(folder + '/' + file.name);
        made = made && empty.open(QIODevice::WriteOnly) && empty.resize(file.size);
    }
    return made;
}

// Someone reading a script of known lines aloud, on a clock that only moves
// when told to.
struct ReadingAloud {
    QTemporaryDir dir;
    Settings settings{dir.filePath("settings.json")};
    Prompter prompter{&settings};
    VoiceModel model{(pretendVoiceModel(dir.filePath("voice")), dir.filePath("voice"))};
    FakeEar ear;
    Voice voice{&settings, &prompter, &model, &ear};
    qint64 now = 0;

    explicit ReadingAloud(const QString &text) {
        prompter.setClock([this] { return now; });
        settings.set("countdown", 0);
        settings.set("followVoice", true);
        // Small enough for a verse to be one line in any font.
        settings.set("textSize", 4);
        settings.set("margin", 0);
        prompter.setStage({1000, 1000});
        prompter.load(text);
    }
    void wait(qint64 ms) {
        for (const qint64 until = now + ms; now < until;) {
            now += 16;
            voice.steer();
        }
        prompter.tick();
    }
    // At a normal speed, 150 words a minute.
    void read(const QString &words) {
        for (const QString &word : words.split(' ')) {
            ear.say(word);
            wait(400);
        }
    }
    // Lines between the reading line and the one these words are in: above 0
    // when the text is ahead.
    double ahead(const QString &words) const {
        const double top = prompter.layout().lineTopAt(int(prompter.text().indexOf(words)));
        return (prompter.offset() - top) / prompter.lineHeight();
    }
};

// Sixty different words on ten lines, "one" to "sixty" spelled so none sound alike.
QString verses(int from = 0, int count = 10) {
    static const QStringList words = QString(
        "apple bridge candle doctor engine forest garden hammer island jacket kitchen ladder mirror number orange "
        "pencil quarter ribbon silver ticket umbrella velvet window yellow zebra anchor basket copper diamond elbow "
        "feather glacier harvest insect jungle kettle lemon magnet needle octopus pepper quilt rocket saddle tunnel "
        "uncle violin wagon yogurt zipper acorn button cactus dragon emerald falcon ginger hollow ivory journal").split(' ');
    QStringList lines;
    for (int i = from; i < from + count; ++i)
        lines << words.mid(i * 6, 6).join(' ');
    return lines.join('\n');
}
QString spoken(int from, int count = 1) { return verses(from, count).replace('\n', ' '); }

// A prompter on a 1000 × 1000 stage whose clock only moves when told to.
struct Reading {
    QTemporaryDir dir;
    Settings settings{dir.filePath("settings.json")};
    Prompter prompter{&settings};
    qint64 now = 0;

    explicit Reading(const QString &text) {
        prompter.setClock([this] { return now; });
        settings.set("countdown", 0);
        prompter.setStage({1000, 1000});
        prompter.load(text);
    }
    void wait(qint64 ms) {
        now += ms;
        prompter.tick();
    }
    // The words on the reading line, once a jump has settled.
    QString line() {
        wait(1000);
        const auto &layout = prompter.layout();
        const auto &line = layout.lines()[layout.lineAt(prompter.offset() + .5)];
        if (line.index < 0)
            return {};
        const auto *text = layout.textLayout(line.block);
        const auto range = text->lineAt(line.index);
        return text->text().mid(range.textStart(), range.textLength()).trimmed();
    }
};

QString manyLines(int count) {
    QStringList lines;
    for (int i = 1; i <= count; ++i)
        lines << QString("line %1").arg(i);
    return lines.join('\n');
}

// The app with its window up, over a library of its own.
struct Desk {
    QTemporaryDir dir;
    Translator translator{dir.path() + "/language"};
    Theme theme{dir.path()};
    std::unique_ptr<App> app;
    QQmlApplicationEngine engine;
    QQuickWindow *window = nullptr;

    explicit Desk(const QMap<QString, QByteArray> &files, std::unique_ptr<Output> output = nullptr,
                  std::unique_ptr<Ear> ear = nullptr) {
        QDir(dir.path()).mkpath("scripts");
        for (auto it = files.begin(); it != files.end(); ++it)
            write(script(it.key()), it.value());
        app = std::make_unique<App>(App::Places{dir.filePath("settings.json"), dir.filePath("scripts"), dir.filePath("voice")},
                                    std::make_unique<FakePicker>(), std::move(output), std::move(ear));
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        app->expose(engine.rootContext());
        engine.load(QUrl("qrc:/Main.qml"));
        app->begin();
        window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    }
    bool ready() {
        if (!window || !QTest::qWaitForWindowExposed(window))
            return false;
        window->requestActivate();
        return QTest::qWaitForWindowActive(window);
    }
    QString script(const QString &file) const { return dir.filePath("scripts/" + file); }
    QStringList files() const { return QDir(dir.filePath("scripts")).entryList(QDir::Files); }
    void type(const QByteArray &text) {
        for (const char c : text)
            QTest::keyClick(window, c);
    }
};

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
// single quotes count. A text that isn't a literal can't be in a catalog.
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
                // The arguments after the text, to the call's closing parenthesis.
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

// It isn't a child of the editor's window.
QQuickWindow *prompterWindow(const Desk &desk) {
    for (QWindow *window : QGuiApplication::topLevelWindows())
        if (window->objectName() == "prompterWindow" && qmlEngine(window) == &desk.engine)
            return qobject_cast<QQuickWindow *>(window);
    return nullptr;
}

} // namespace

class OmaprompterTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // Scripts

    void scriptsSayWhatIsSpoken() {
        const auto blocks = Script::parse("# Intro\n\nHello there [smile] friend\n- one more\n---\n[wait]");
        QCOMPARE(blocks.size(), 6);
        QCOMPARE(blocks[0].kind, ScriptBlock::Section);
        QCOMPARE(blocks[0].text, QString("Intro"));
        QCOMPARE(blocks[0].words, 0);
        QCOMPARE(blocks[1].kind, ScriptBlock::Blank);
        QCOMPARE(blocks[2].text, QString("Hello there [smile] friend"));
        QCOMPARE(blocks[2].words, 3);
        QCOMPARE(blocks[2].spans, (QList<ScriptBlock::Span>{{12, 7, ScriptBlock::Cue}}));
        QCOMPARE(blocks[3].text, QString::fromUtf8("• one more"));
        QCOMPARE(blocks[3].words, 2);
        QCOMPARE(blocks[4].kind, ScriptBlock::Blank);
        QCOMPARE(blocks[5].words, 0);
    }

    void scriptsDrawEmphasisInsteadOfSpellingIt() {
        const auto shown = [](const QString &text) { return Script::parse(text).value(0).text; };
        QCOMPARE(shown("a **very** *good* day"), QString("a very good day"));
        QCOMPARE(shown("_so_ __much__"), QString("so much"));
        QCOMPARE(shown("***both***"), QString("both"));
        // What only looks like emphasis is left alone.
        QCOMPARE(shown("2 * 3 * 4"), QString("2 * 3 * 4"));
        QCOMPARE(shown("snake_case_name"), QString("snake_case_name"));
        QCOMPARE(shown("a * star"), QString("a * star"));
        QCOMPARE(shown("**open"), QString("**open"));
        QCOMPARE(shown("\\[not a cue\\]"), QString("[not a cue]"));
        QCOMPARE(shown("[never closed"), QString("[never closed"));
        QCOMPARE(shown("see [the site](https://example.com) now"), QString("see the site now"));
        QCOMPARE(Script::parse("see [the site](https://example.com) now")[0].words, 4);
        QCOMPARE(shown("#hashtag"), QString("#hashtag"));
    }

    void scriptsKnowWhereEachLetterCameFrom() {
        // Every shown letter, bar the bullet, is the one in the script it names.
        const QString text = "# A *title*\n- some **bold** [cue] \\* text\nplain";
        for (const auto &block : Script::parse(text)) {
            QCOMPARE(block.source.size(), block.text.size());
            for (int i = 0; i < block.text.size(); ++i)
                if (block.text[i] != QChar(0x2022))
                    QCOMPARE(text[block.source[i]], block.text[i]);
        }
    }

    void wordsAreCountedInAnyScript() {
        QCOMPARE(Script::countWords(""), 0);
        QCOMPARE(Script::countWords("don't stop - well-known 3.5"), 4);
        QCOMPARE(Script::countWords(QString::fromUtf8("你好世界")), 4);
        QCOMPARE(Script::countWords(QString::fromUtf8("مرحبا بالعالم")), 2);
    }

    // Layout

    void layoutCoversTheScriptWithoutGaps() {
        PromptLayout layout;
        PromptLayout::Style style;
        style.pixelSize = 60;
        style.width = 500;
        layout.setStyle(style);
        const QString text = "# One\n\n" + QString("several words that have to wrap ").repeated(12) + "\n\n# Two\nend";
        layout.setScript(text);
        QVERIFY(layout.lines().size() > 8);
        double y = 0;
        int from = 0;
        for (const auto &line : layout.lines()) {
            QCOMPARE(line.from, from);
            QVERIFY(line.to > line.from);
            QVERIFY(qAbs(line.y - y) < .001);
            from = line.to;
            y += line.advance;
        }
        QCOMPARE(from, int(text.size()));
        QVERIFY(qAbs(layout.height() - y) < .001);
        // A place in the one is the same place in the other.
        for (double at = 0; at < layout.height(); at += 7.3)
            QVERIFY(qAbs(layout.yAt(layout.sourceAt(at)) - at) < .01);
        QCOMPARE(layout.sections().size(), 2);
        QCOMPARE(layout.sections()[1].title, QString("Two"));
    }

    void layoutKeepsWhatWasNotEdited() {
        PromptLayout layout;
        layout.setScript("one\n\ntwo\n\nthree");
        const auto *first = layout.textLayout(0), *last = layout.textLayout(4);
        layout.setScript("one\n\ntwo and more\n\nadded\n\nthree");
        QCOMPARE(layout.textLayout(0), first);
        QCOMPARE(layout.textLayout(6), last);
        layout.setScript("three");
        QCOMPARE(layout.textLayout(0), last);
        layout.setScript("");
        QCOMPARE(layout.lines().size(), 0);
        QCOMPARE(layout.height(), 0.0);
        QCOMPARE(layout.yAt(5), 0.0);
        QCOMPARE(layout.sourceAt(5), 0.0);
    }

    // Scrolling

    void readsTheScriptInItsReadingTime() {
        Reading r(manyLines(35)); // 70 words
        r.settings.set("speed", 140);
        QCOMPARE(r.prompter.words(), 70);
        QCOMPARE(r.prompter.seconds(), 30.0);
        r.prompter.play();
        QVERIFY(r.prompter.playing());
        r.wait(15000);
        QVERIFY(qAbs(r.prompter.progress() - .5) < .001);
        QVERIFY(qAbs(r.prompter.secondsLeft() - 15) < .1);
        // Twice as fast from here on, without a jump.
        const double before = r.prompter.offset();
        r.settings.set("speed", 280);
        QCOMPARE(r.prompter.offset(), before);
        r.wait(7400);
        QVERIFY(r.prompter.playing());
        r.wait(200);
        QVERIFY(!r.prompter.playing());
        QCOMPARE(r.prompter.progress(), 1.0);
        // Playing again after the end starts over.
        r.prompter.play();
        QCOMPARE(r.prompter.progress(), 0.0);
    }

    void pausingHoldsThePlace() {
        Reading r(manyLines(35));
        r.prompter.toggle();
        r.wait(5000);
        r.prompter.toggle();
        const double place = r.prompter.offset();
        QVERIFY(place > 0);
        r.wait(60000);
        QCOMPARE(r.prompter.offset(), place);
        QVERIFY(!r.prompter.moving());
    }

    void jumpsAreEasedAndLandExactly() {
        Reading r(manyLines(35));
        r.prompter.nudge(4);
        QVERIFY(r.prompter.moving());
        QCOMPARE(r.prompter.offset(), 0.0);
        r.now += 100;
        const double partWay = r.prompter.offset();
        QVERIFY(partWay > 0 && partWay < 4 * r.prompter.lineHeight());
        r.now += 200;
        QVERIFY(!r.prompter.moving());
        QVERIFY(qAbs(r.prompter.offset() - 4 * r.prompter.lineHeight()) < .001);
        r.prompter.nudge(-100);
        r.wait(1000);
        QCOMPARE(r.prompter.offset(), 0.0);
    }

    void scrollingByHandKeepsPlayingAndCanBeUndone() {
        Reading r(manyLines(35));
        r.prompter.play();
        r.wait(6000);
        const QString before = r.line();
        r.prompter.nudge(3);
        r.wait(200);
        r.prompter.nudge(3); // the same turn of the wheel
        QVERIFY(r.prompter.playing());
        r.prompter.pause();
        QVERIFY(r.line() != before);
        QVERIFY(r.prompter.canReturn());
        r.prompter.goBack();
        QCOMPARE(r.line(), before);
        // And forward again, to compare the two.
        r.prompter.goBack();
        QVERIFY(r.line() != before);
        // Right after a move in one script, the first in another counts too.
        r.prompter.nudge(3);
        r.prompter.load(manyLines(10));
        QVERIFY(!r.prompter.canReturn());
        r.prompter.nudge(3);
        QVERIFY(r.prompter.canReturn());
        r.prompter.goBack();
        QCOMPARE(r.line(), QString("line 1"));
    }

    void sectionsAreStops() {
        Reading r("Before\n# One\na\nb\nc\n# Two\nd\ne\n# Three\nf");
        QCOMPARE(r.prompter.sections(), (QVariantList{"One", "Two", "Three"}));
        QCOMPARE(r.prompter.section(), -1);
        r.prompter.next();
        QCOMPARE(r.line(), QString("One"));
        QCOMPARE(r.prompter.section(), 0);
        r.prompter.next();
        QCOMPARE(r.line(), QString("Two"));
        // A little into a section, back goes to its start, then to the one before.
        r.prompter.nudge(2.5);
        r.wait(1000);
        r.prompter.previous();
        QCOMPARE(r.line(), QString("Two"));
        r.prompter.previous();
        QCOMPARE(r.line(), QString("One"));
        r.prompter.previous();
        QCOMPARE(r.line(), QString("Before"));
        r.prompter.goToSection(2);
        QCOMPARE(r.line(), QString("Three"));
        r.prompter.next(); // nowhere further
        QCOMPARE(r.line(), QString("Three"));
        r.prompter.goToSection(9);
        QCOMPARE(r.line(), QString("Three"));
    }

    void paragraphsAreStopsWithoutSections() {
        Reading r("first\nstill first\n\nsecond\n\n\nthird");
        r.prompter.next();
        QCOMPARE(r.line(), QString("second"));
        r.prompter.next();
        QCOMPARE(r.line(), QString("third"));
        r.prompter.previous();
        QCOMPARE(r.line(), QString("second"));
    }

    void editsKeepThePlace() {
        const QString text = manyLines(40);
        Reading r(text);
        r.prompter.goToSource(int(text.indexOf("line 20")));
        QCOMPARE(r.line(), QString("line 20"));
        // Above, below, and the look: the same words stay on the line.
        r.prompter.setText("an extra line\nand another\n" + text);
        QCOMPARE(r.line(), QString("line 20"));
        r.prompter.setText("an extra line\nand another\n" + text + "\nmore at the end");
        QCOMPARE(r.line(), QString("line 20"));
        for (int size = 12; size <= 30; ++size)
            r.settings.set("textSize", size);
        for (int size = 30; size >= 6; --size)
            r.settings.set("textSize", size);
        QCOMPARE(r.line(), QString("line 20"));
        r.prompter.setStage({500, 900});
        QCOMPARE(r.line(), QString("line 20"));
        // At the top, new text above is what will be read first.
        r.prompter.restart();
        r.wait(1000);
        r.prompter.setText("a new beginning\n" + text);
        QCOMPARE(r.line(), QString("a new beginning"));
        // Clearing it all while playing stops.
        r.prompter.play();
        r.prompter.setText("");
        QVERIFY(!r.prompter.playing());
        QCOMPARE(r.prompter.progress(), 0.0);
        r.prompter.play();
        QVERIFY(!r.prompter.playing());
    }

    void countsDownOnlyAtABeginning() {
        Reading r(manyLines(35));
        r.settings.set("countdown", 2);
        QSignalSpy counted(&r.prompter, &Prompter::countdownChanged);
        r.prompter.toggle();
        QCOMPARE(r.prompter.countdown(), 2);
        QVERIFY(!r.prompter.playing());
        r.prompter.toggle(); // changed my mind
        QCOMPARE(r.prompter.countdown(), 0);
        QVERIFY(!r.prompter.playing());
        r.prompter.toggle();
        QTRY_VERIFY_WITH_TIMEOUT(r.prompter.playing(), 4000);
        QCOMPARE(r.prompter.countdown(), 0);
        r.wait(3000);
        r.prompter.pause();
        r.prompter.play(); // resumes at once
        QVERIFY(r.prompter.playing());
        r.prompter.pause();
        r.prompter.restart();
        r.prompter.play();
        QCOMPARE(r.prompter.countdown(), 2);
        r.prompter.pause();
    }

    // Settings

    void settingsAreCheckedAndKept() {
        QTemporaryDir dir;
        const QString file = dir.filePath("deep/settings.json");
        {
            Settings settings(file);
            settings.set("speed", 9000);
            QCOMPARE(settings.value("speed").toDouble(), 400.0);
            settings.set("speed", "quick");
            QCOMPARE(settings.value("speed").toDouble(), 400.0);
            settings.set("speed", 142.4);
            QCOMPARE(settings.value("speed").toDouble(), 142.0);
            settings.set("speed", 400);
            settings.set("textColor", "tomato");
            QCOMPARE(settings.value("textColor").toString(), QString("#ff6347"));
            settings.set("textColor", "not a color");
            QCOMPARE(settings.value("textColor").toString(), QString("#ff6347"));
            settings.set("align", "sideways");
            QCOMPARE(settings.value("align").toString(), QString("left"));
            settings.set("nonsense", 1);
            QVERIFY(!settings.values().contains("nonsense"));
            settings.toggle("mirrorHorizontal");
            settings.set("monitor", QVariantMap{{"id", "a|b|c"}, {"name", "DP-1"}});
        }
        Settings again(file);
        QCOMPARE(again.value("speed").toDouble(), 400.0);
        QCOMPARE(again.value("mirrorHorizontal").toBool(), true);
        QCOMPARE(again.value("monitor").toMap().value("name").toString(), QString("DP-1"));
        again.reset();
        QCOMPARE(again.value("speed").toDouble(), 140.0);
        QCOMPARE(again.value("monitor").toMap().value("name").toString(), QString("DP-1"));
    }

    void settingsEditedByHandAreLeftAlone() {
        QTemporaryDir dir;
        const QString file = dir.filePath("settings.json");
        QVERIFY(write(file, "{\"speed\": 150}"));
        {
            Settings settings(file);
            QCOMPARE(settings.value("speed").toDouble(), 150.0);
            QVERIFY(write(file, "{\"speed\": 222}"));
            settings.set("speed", 150); // no change
            settings.flush();
        }
        QCOMPARE(contents(file), QByteArray("{\"speed\": 222}"));
        // A change that couldn't be saved is tried again.
        Settings settings(file);
        QSignalSpy failed(&settings, &Settings::failed);
        settings.set("speed", 300);
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        settings.flush();
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(failed.size(), 1);
        settings.flush();
        QCOMPARE(Settings(file).value("speed").toDouble(), 300.0);
    }

    void brokenSettingsAreSetAside() {
        QTemporaryDir dir;
        const QString file = dir.filePath("settings.json");
        QVERIFY(write(file, "{ \"speed\": 200, oops"));
        Settings settings(file);
        QCOMPARE(settings.value("speed").toDouble(), 140.0);
        QCOMPARE(contents(file + ".broken"), QByteArray("{ \"speed\": 200, oops"));
    }

    // The library

    void scriptsAreSavedAsTheyAreTyped() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("scripts");
        QDir().mkpath(folder);
        Library library(folder);
        library.begin({});
        QVERIFY(library.file().isEmpty());
        // Opening the app leaves nothing behind.
        QVERIFY(library.flush());
        QVERIFY(QDir(folder).isEmpty());

        library.edit("Hello");
        QVERIFY(!library.saved());
        QTRY_VERIFY(library.saved());
        QCOMPARE(library.file(), QString("Untitled.md"));
        QCOMPARE(contents(folder + "/Untitled.md"), QByteArray("Hello"));
        QCOMPARE(library.scripts().size(), 1);

        library.create();
        library.edit("Another");
        library.create(); // saves the one before
        QCOMPARE(contents(folder + "/Untitled 2.md"), QByteArray("Another"));
        QVERIFY(library.open("Untitled.md"));
        QCOMPARE(library.text(), QString("Hello"));
        QVERIFY(!library.open("../settings.json"));
    }

    void renamingNeverReplacesAnotherScript() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("a.md"), "A") && write(dir.filePath("b.md"), "B"));
        Library library(dir.path());
        QSignalSpy failed(&library, &Library::failed);
        library.begin("a.md");
        QCOMPARE(library.title(), QString("a"));
        QVERIFY(!library.rename("b"));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(contents(dir.filePath("b.md")), QByteArray("B"));
        QVERIFY(library.rename("../Day 1/2"));
        QCOMPARE(library.file(), QString("-Day 1-2.md"));
        QVERIFY(!QFileInfo::exists(dir.filePath("a.md")));
        QVERIFY(library.rename("  "));
        QCOMPARE(library.file(), QString("-Day 1-2.md"));
    }

    void otherProgramsCanEditToo() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("a.md"), "one"));
        Library library(dir.path());
        QSignalSpy followed(&library, &Library::changedOnDisk), notices(&library, &Library::failed);
        library.begin({});
        QVERIFY(write(dir.filePath("a.md"), "two"));
        QTRY_COMPARE(library.text(), QString("two"));
        QCOMPARE(followed.size(), 1);
        QVERIFY(library.saved());

        // Both changed it: both are kept.
        library.edit("mine");
        QVERIFY(write(dir.filePath("a.md"), "theirs"));
        QVERIFY(library.flush());
        QCOMPARE(contents(dir.filePath("a.md")), QByteArray("theirs"));
        QCOMPARE(library.file(), QString("a 2.md"));
        QCOMPARE(contents(dir.filePath("a 2.md")), QByteArray("mine"));
        QCOMPARE(notices.size(), 1);

        QVERIFY(write(dir.filePath("new.txt"), "x"));
        QTRY_COMPARE(library.scripts().size(), 3);
    }

    void importingCopies() {
        QTemporaryDir dir, elsewhere;
        const QString original = elsewhere.filePath("Talk.txt");
        QVERIFY(write(original, "caf\xe9\r\nend")); // Latin-1, with Windows line ends
        Library library(dir.path());
        library.begin({});
        QVERIFY(library.import(QUrl::fromLocalFile(original)));
        QCOMPARE(library.text(), QString::fromUtf8("café\nend"));
        library.edit("changed");
        QVERIFY(library.flush());
        QCOMPARE(contents(original), QByteArray("caf\xe9\r\nend"));
        QCOMPARE(contents(dir.filePath("Talk.txt")), QByteArray("changed"));

        // The same file twice is one copy; a changed one is another.
        const QString notes = elsewhere.filePath("Notes.markdown");
        QVERIFY(write(notes, "n"));
        QVERIFY(library.import(QUrl::fromLocalFile(notes)));
        QVERIFY(library.open("Talk.txt"));
        QVERIFY(library.import(QUrl::fromLocalFile(notes)));
        QCOMPARE(library.file(), QString("Notes.md"));
        QCOMPARE(library.scripts().size(), 2);

        QSignalSpy failed(&library, &Library::failed);
        QVERIFY(write(elsewhere.filePath("image.md"), QByteArray("\x89PNG\0\0", 6)));
        QVERIFY(!library.import(QUrl::fromLocalFile(elsewhere.filePath("image.md"))));
        QVERIFY(!library.import(QUrl::fromLocalFile(elsewhere.filePath("missing.md"))));
        QCOMPARE(failed.size(), 2);
        QCOMPARE(library.file(), QString("Notes.md"));
    }

    void aFailedSaveKeepsTheText() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("a.md"), "one"));
        Library library(dir.path());
        library.begin({});
        QSignalSpy failed(&library, &Library::failed);
        library.edit("two");
        QVERIFY(QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner));
        const bool flushed = library.flush();
        library.create(); // refuses to leave unsaved work
        const QString text = library.text();
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(!flushed);
        QCOMPARE(text, QString("two"));
        QVERIFY(!failed.isEmpty());
        QCOMPARE(contents(dir.filePath("a.md")), QByteArray("one"));
        QVERIFY(library.flush());
        QCOMPARE(contents(dir.filePath("a.md")), QByteArray("two"));
    }

    void trashedScriptsCanBeRestored() {
        // A trash of its own: Qt puts files in the one under XDG_DATA_HOME
        // when it is on the same disk.
        QTemporaryDir dir;
        const QByteArray data = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", dir.filePath("data").toUtf8());
        const auto restore = qScopeGuard([&] { data.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", data); });
        QVERIFY(QDir(dir.path()).mkpath("scripts") && QDir(dir.path()).mkpath("data"));
        QVERIFY(write(dir.filePath("scripts/a.md"), "A") && write(dir.filePath("scripts/b.md"), "B"));
        Library library(dir.filePath("scripts"));
        library.begin("a.md");
        library.edit("A, just typed");

        // Another script goes without disturbing the open one.
        QVERIFY(library.trash("b.md"));
        QCOMPARE(library.file(), QString("a.md"));
        QCOMPARE(contents(dir.filePath("data/Trash/files/b.md")), QByteArray("B"));
        QCOMPARE(library.scripts().size(), 1);

        // The open one goes with what was just typed, and stays gone.
        QVERIFY(library.trash("a.md"));
        QCOMPARE(contents(dir.filePath("data/Trash/files/a.md")), QByteArray("A, just typed"));
        QVERIFY(library.file().isEmpty());
        QCOMPARE(library.text(), QString());
        QVERIFY(library.flush());
        QCOMPARE(QDir(dir.filePath("scripts")).entryList(QDir::Files), QStringList());

        QSignalSpy failed(&library, &Library::failed);
        QVERIFY(!library.trash("missing.md"));
        QVERIFY(!library.trash("../data"));
        QCOMPARE(failed.size(), 1);
    }

    // The editor's window

    void aTitleNamesTheScriptItWasTypedFor() {
        Desk desk({{"A.md", "aaa"}, {"B.md", "bbb"}});
        QVERIFY(desk.ready());
        QSignalSpy notices(desk.app.get(), &App::notice);
        auto *title = item(desk.window->contentItem(), "titleField");
        // Looking at the title and opening another script renames neither.
        QTest::keyClick(desk.window, Qt::Key_F2);
        QVERIFY(title->hasActiveFocus());
        QVERIFY(desk.app->library.open("B.md"));
        QCOMPARE(title->property("text").toString(), QString("B"));
        QTest::keyClick(desk.window, Qt::Key_F2);
        QTest::keyClick(desk.window, Qt::Key_N, Qt::ControlModifier);
        QCOMPARE(desk.files(), (QStringList{"A.md", "B.md"}));
        QCOMPARE(title->property("text").toString(), QString());

        // A title typed for one names that one, not the one opened next.
        QVERIFY(desk.app->library.open("A.md"));
        QTest::keyClick(desk.window, Qt::Key_F2);
        desk.type("New");
        QVERIFY(desk.app->library.open("B.md"));
        QCOMPARE(desk.files(), (QStringList{"B.md", "New.md"}));
        QCOMPARE(contents(desk.script("New.md")), QByteArray("aaa"));
        QCOMPARE(desk.app->library.file(), QString("B.md"));
        QCOMPARE(title->property("text").toString(), QString("B"));

        // Escape gives up on it.
        QTest::keyClick(desk.window, Qt::Key_F2);
        desk.type("Never mind");
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QCOMPARE(title->property("text").toString(), QString("B"));
        QCOMPARE(desk.files(), (QStringList{"B.md", "New.md"}));
        QCOMPARE(notices.size(), 0);
    }

    void aTitleBeingTypedOutlastsTheFirstSave() {
        Desk desk({});
        QVERIFY(desk.ready());
        desk.type("hello");
        QTest::keyClick(desk.window, Qt::Key_F2);
        desk.type("My ta");
        QTRY_COMPARE(desk.app->library.file(), QString("Untitled.md"));
        desk.type("lk");
        QTest::keyClick(desk.window, Qt::Key_Return);
        QCOMPARE(desk.files(), QStringList{"My talk.md"});
        QCOMPARE(item(desk.window->contentItem(), "titleField")->property("text").toString(), QString("My talk"));
    }

    void openingAScriptDoesNotChangeIt() {
        const QMap<QString, QByteArray> files{{"cr.md", "one\rtwo\n"},
                                              {"crlf.md", "a\r\nb\nc"},
                                              {"mark.md", "\xef\xbb\xbfmarked"},
                                              {"paragraph.md", "a\xe2\x80\xa9" "b"},
                                              {"separator.md", "a\xe2\x80\xa8" "b\xc2\xa0" "c"}};
        Desk desk(files);
        QVERIFY(desk.ready());
        for (auto it = files.begin(); it != files.end(); ++it) {
            QVERIFY(desk.app->library.open(it.key()));
            QVERIFY2(desk.app->library.saved(), qPrintable(it.key()));
            QVERIFY(desk.app->library.flush());
            QCOMPARE(contents(desk.script(it.key())), it.value());
        }
    }

    void quittingWaitsForTextThatCannotBeSaved() {
        Desk desk({{"A.md", "aaa"}, {"B.md", "bbb"}});
        QVERIFY(desk.ready());
        QSignalSpy notices(desk.app.get(), &App::notice);
        desk.app->library.edit("precious");
        const QString folder = desk.dir.filePath("scripts");
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
        const auto restore = qScopeGuard(
            [&] { QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); });
        desk.window->close();
        QVERIFY(desk.window->isVisible());
        QVERIFY(notices.last().first().toString().contains("Quit again"));
        QVERIFY(notices.last().first().toString().contains("A.md"));
        QCOMPARE(desk.app->library.text(), QString("precious"));
        // Holding the key down is asking once: only the first press counts.
        desk.app->library.edit("precious too");
        for (const Qt::Key key : {Qt::Key_Q, Qt::Key_W}) {
            desk.app->library.edit(desk.app->library.text() + "!");
            const auto before = notices.size();
            QTest::simulateEvent(desk.window, true, key, Qt::ControlModifier, {}, false);
            const auto asked = notices.size();
            QVERIFY(asked > before);
            QVERIFY(notices.last().first().toString().contains("Quit again"));
            for (int i = 0; i < 3; ++i)
                QTest::simulateEvent(desk.window, true, key, Qt::ControlModifier, {}, true);
            QTest::simulateEvent(desk.window, false, key, Qt::ControlModifier, {}, false);
            QCOMPARE(notices.size(), asked);
        }
        desk.app->library.edit("precious");
        // Once there is room again it is saved like any other.
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(desk.app->library.flush());
        QCOMPARE(contents(desk.script("A.md")), QByteArray("precious"));
        // The warning was for that script: another one gets its own, even with
        // the same words in it.
        QVERIFY(desk.app->library.open("B.md"));
        desk.app->library.edit("precious");
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
        notices.clear();
        desk.window->close();
        QVERIFY(!notices.isEmpty());
        QVERIFY(notices.last().first().toString().contains("Quit again"));
        QVERIFY(notices.last().first().toString().contains("B.md"));
    }

    // Monitors

    void theMonitorIsRememberedByWhatItIs() {
        const Screens::Monitor desk{"ASUS", "PA278QV", "", "DP-3", {2560, 1440}};
        const Screens::Monitor prompter{"Elgato", "Prompter", "", "DVI-I-1", {1024, 600}};
        Screens::Monitor moved = prompter;
        moved.name = "DVI-I-2";
        const QVariantMap chosen{{"id", prompter.id()}, {"name", "DVI-I-1"}};
        QCOMPARE(Screens::find({desk, prompter}, chosen), 1);
        QCOMPARE(Screens::find({moved, desk}, chosen), 0);
        QCOMPARE(Screens::find({desk}, chosen), -1);
        // Two of the same: the port tells them apart.
        QCOMPARE(Screens::find({moved, prompter}, chosen), 1);
        // And when it is unplugged, its twin doesn't take over.
        QVariantMap twin = chosen;
        twin["twin"] = true;
        QCOMPARE(Screens::find({moved, prompter}, twin), 1);
        QCOMPARE(Screens::find({moved, desk}, twin), -1);
        // One that says nothing about itself is known by its port alone.
        const Screens::Monitor plain{"", "", "", "HEADLESS-1", {800, 600}};
        QCOMPARE(Screens::find({desk, plain}, {{"id", plain.id()}, {"name", "HEADLESS-1"}}), 1);
        QCOMPARE(Screens::find({desk}, {{"id", plain.id()}, {"name", "HEADLESS-1"}}), -1);

        QCOMPARE(Screens::suggest({desk, plain, prompter}, "DP-3"), 2);
        QCOMPARE(Screens::suggest({desk, plain}, "DP-3"), 1);
        // As the Elgato Prompter describes itself.
        const Screens::Monitor elgato{"IDI", "Elgato Prom.", "", "DVI-I-1", {1024, 600}};
        QCOMPARE(Screens::suggest({desk, plain, elgato}, "DP-3"), 2);
        // A virtual monitor that feeds a prompter has a name and nothing else.
        const Screens::Monitor virtualOne{"", "", "", "PROMPTER", {1024, 600}};
        QCOMPARE(Screens::suggest({desk, plain, virtualOne}, "DP-3"), 2);
        QCOMPARE(Screens::suggest({desk}, "DP-3"), 0);
        QCOMPARE(Screens::suggest({}, ""), -1);
    }

    void theKeyboardStaysWhereItIsWhenMonitorsChange() {
        QTemporaryDir dir;
        Settings settings(dir.filePath("settings.json"));
        Screens screens(&settings);
        QVERIFY(screens.connected());
        QQuickWindow prompter, recorder;
        screens.present(&prompter);
        QVERIFY(QTest::qWaitForWindowActive(&prompter));
        QCOMPARE(prompter.visibility(), QWindow::FullScreen);
        recorder.show();
        recorder.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&recorder));
        // Any change to any monitor presents it again.
        screens.present(&prompter);
        QTest::qWait(50);
        QVERIFY(recorder.isActive());
        QVERIFY(prompter.isVisible());
        // Back from being unplugged, it takes the keyboard as it did at first.
        prompter.hide();
        screens.present(&prompter);
        QVERIFY(QTest::qWaitForWindowActive(&prompter));
    }

    // The command line

    void displaysSayWhatTheyAre() {
        QByteArray edid(128, 0);
        edid[8] = 0x24; // I, D and I, five bits each
        edid[9] = char(0x89);
        edid[54] = 1; // a timing, which isn't text
        edid.replace(72, 18, QByteArray("\0\0\0\xff\0" "A1234\n       ", 18));
        edid.replace(90, 18, QByteArray("\0\0\0\xfc\0" "Elgato Prom.\n", 18));
        const Monitor monitor = DrmOutput::describe(edid);
        QCOMPARE(monitor.maker, "IDI");
        QCOMPARE(monitor.model, "Elgato Prom.");
        QCOMPARE(monitor.serial, "A1234");
        QCOMPARE(DrmOutput::describe(edid.left(100)).id(), Monitor().id());
    }

    void aDisplayTheDesktopLeavesAloneIsDrawnOnDirectly() {
        auto owned = std::make_unique<FakeOutput>();
        FakeOutput &output = *owned;
        Desk desk({{"A.md", manyLines(200).toUtf8()}}, std::move(owned));
        QVERIFY(desk.ready());
        App &app = *desk.app;
        app.settings.set("countdown", 0);
        // The desktop leaving it alone is what makes it the prompter.
        QCOMPARE(app.screens.label(), "Elgato Prom.");
        QCOMPARE(app.prompter.stage(), QSizeF(1024, 600));
        QCOMPARE(output.frames, 0);

        auto *editor = item(desk.window->contentItem(), "editor");
        editor->forceActiveFocus();
        app.prompter.setShown(true);
        QTRY_VERIFY(output.frames > 0);
        QCOMPARE(output.on, "DVI-I-1");
        QCOMPARE(output.frame.size(), QSize(1024, 600));
        // It is remembered, no window goes up, and the desk keeps the keyboard,
        // with the prompter's keys working there.
        QCOMPARE(app.settings.value("monitor").toMap().value("name").toString(), "DVI-I-1");
        QVERIFY(!prompterWindow(desk)->isVisible());
        QVERIFY(desk.window->isActive());
        QVERIFY(!editor->hasActiveFocus());

        // The reading line's mark is at both edges, and the words start at the
        // left; mirrored, they don't.
        auto words = [&](int from, int to) {
            int bright = 0;
            for (int y = 0; y < 500; ++y)
                for (int x = from; x < to; ++x)
                    bright += qGray(output.frame.pixel(x, y)) > 200 && qBlue(output.frame.pixel(x, y)) > 200;
            return bright;
        };
        QTRY_VERIFY(words(0, 512) > 1000);
        QCOMPARE(words(700, 1024), 0);
        app.settings.set("mirrorHorizontal", true);
        QTRY_VERIFY(words(512, 1024) > 1000);
        QCOMPARE(words(0, 324), 0);
        app.settings.set("mirrorHorizontal", false);

        // Standing still takes no frames, and moving takes one after another.
        QTest::qWait(300);
        const int still = output.frames;
        QTest::qWait(300);
        QCOMPARE(output.frames, still);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QVERIFY(app.prompter.playing());
        // The time and progress alone would change ten times a second.
        QTest::qWait(1000);
        QVERIFY2(output.frames > still + 20, qPrintable(QString::number(output.frames - still)));
        QCOMPARE(output.early, 0);

        // Unplugged, it waits, and carries on there when it is back.
        output.plug(false);
        QVERIFY(!app.prompter.playing());
        QCOMPARE(output.on, "");
        QCOMPARE(app.prompter.stage(), QSizeF(1024, 600));
        const int before = output.frames;
        output.plug(true);
        QTRY_VERIFY(output.frames > before);
        QCOMPARE(output.on, "DVI-I-1");

        QTest::keyClick(desk.window, Qt::Key_Escape);
        QVERIFY(!app.prompter.shown());
        QCOMPARE(output.on, "");
    }

    void theScriptStaysOnTheDisplayWithoutTheEditor() {
        auto owned = std::make_unique<FakeOutput>();
        FakeOutput &output = *owned;
        Desk desk({{"A.md", "a"}}, std::move(owned));
        QVERIFY(desk.ready());
        desk.app->prompter.setShown(true);
        QTRY_VERIFY(output.frames > 0);
        desk.window->close();
        QVERIFY(!desk.window->isVisible());
        // Quitting would end this with a 0.
        QEventLoop running;
        QTimer::singleShot(300, &running, [&] { running.exit(1); });
        QCOMPARE(running.exec(), 1);
        QCOMPARE(output.on, "DVI-I-1");
        desk.app->prompter.setShown(false);
        QVERIFY(desk.window->isVisible());
    }

    void aDisplayThatCannotBeDrawnOnIsReported() {
        auto owned = std::make_unique<FakeOutput>();
        FakeOutput &output = *owned;
        Desk desk({{"A.md", "a"}}, std::move(owned));
        QVERIFY(desk.ready());
        QStringList notices;
        // Not the one about the screen saver, where there is none.
        connect(desk.app.get(), &App::notice, this, [&](const QString &message) {
            if (message.contains("Elgato Prom."))
                notices << message;
        });
        output.problem = "another program is using it";
        desk.app->prompter.setShown(true);
        QTRY_COMPARE(notices, QStringList{"Couldn't show the script on Elgato Prom.: another program is using it"});
        QVERIFY(!desk.app->prompter.shown());

        // Asking again tries again, and it can also go wrong later.
        output.problem.clear();
        desk.app->prompter.setShown(true);
        QTRY_VERIFY(output.frames > 0);
        emit output.failed("No such device");
        QTRY_COMPARE(notices.size(), 2);
        QVERIFY(!desk.app->prompter.shown());
        QCOMPARE(output.on, "");

        // What went wrong before it was plugged in again is over.
        desk.app->prompter.setShown(true);
        emit output.failed("No such device");
        output.plug(false);
        output.plug(true);
        QTest::qWait(100);
        QCOMPARE(notices.size(), 2);
        QVERIFY(desk.app->prompter.shown());
        QCOMPARE(output.on, "DVI-I-1");
    }

    void theCommandLineIsUnderstood() {
        const auto read = [](QStringList words) { return Cli::read(QStringList{"omaprompter"} + words); };
        QCOMPARE(read({}).what, Cli::Invocation::OpenWindow);
        QCOMPARE(read({"toggle", "--json"}).request["command"].toString(), QString("toggle"));
        QVERIFY(read({"toggle", "--json"}).json);
        QCOMPARE(read({"speed", "150"}).request["value"].toDouble(), 150.0);
        QCOMPARE(read({"back"}).what, Cli::Invocation::Send);
        for (const QStringList &wrong : {QStringList{"speed"}, {"speed", "fast"}, {"speed", "4000"}, {"speed", "nan"},
                                         {"play", "now"}, {"--loud"}, {"no-such-file.md"}, {"back", "-3"}})
            QCOMPARE(read(wrong).what, Cli::Invocation::Wrong);
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("play"), "x"));
        const auto opened = read({dir.filePath("play")});
        QCOMPARE(opened.what, Cli::Invocation::OpenWindow);
        QCOMPARE(opened.request["file"].toString(), dir.filePath("play"));
        QCOMPARE(read({"open", dir.filePath("play")}).request["file"].toString(), dir.filePath("play"));
        // After "--" a name may start like an option or a command.
        const auto script = read({"--json", "script", "--", "-notes.md"});
        QCOMPARE(script.what, Cli::Invocation::Send);
        QCOMPARE(script.request["value"].toString(), QString("-notes.md"));
        QVERIFY(script.json);
        QCOMPARE(read({"script"}).what, Cli::Invocation::Wrong);
        QCOMPARE(read({"--", dir.filePath("play")}).what, Cli::Invocation::OpenWindow);
    }

    void commandsReachTheApp() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("scripts"));
        QVERIFY(write(dir.filePath("scripts/a.md"), "# One\nhello there\n# Two\nbye"));
        App app({dir.filePath("settings.json"), dir.filePath("scripts"), dir.filePath("voice")}, std::make_unique<FakePicker>());
        app.settings.set("countdown", 0);
        app.begin();
        QVERIFY(app.control.listen(dir.filePath("socket")));

        // Over the socket, as a keybinding would.
        QLocalSocket socket;
        socket.connectToServer(dir.filePath("socket"));
        QVERIFY(socket.waitForConnected(1000));
        socket.write("{\"command\":\"play\"}\n");
        QTRY_VERIFY(socket.canReadLine());
        const auto answer = QJsonDocument::fromJson(socket.readLine()).object();
        QVERIFY(answer["ok"].toBool());
        QVERIFY(answer["playing"].toBool());
        QCOMPARE(answer["script"].toString(), QString("a"));
        QCOMPARE(answer["words"].toInt(), 3);

        const auto run = [&](const QString &command, double value = 0) {
            QJsonObject request{{"command", command}};
            if (value)
                request["value"] = value;
            return app.control.handle(request);
        };
        QVERIFY(!run("toggle")["playing"].toBool());
        QCOMPARE(run("speed", 200)["speed"].toDouble(), 200.0);
        QCOMPARE(run("slower")["speed"].toDouble(), 195.0);
        QCOMPARE(run("next")["section"].toString(), QString("Two"));
        QCOMPARE(run("restart")["progress"].toDouble(), 0.0);
        QCOMPARE(run("list")["scripts"].toArray().size(), 1);
        QVERIFY(!run("status")["followVoice"].toBool());
        QVERIFY(run("voice")["followVoice"].toBool());
        QVERIFY(!run("voice")["followVoice"].toBool());
        QVERIFY(!run("dance")["ok"].toBool());
        QVERIFY(!app.control.handle({})["ok"].toBool());
        const auto missing = app.control.handle({{"command", "open"}, {"file", dir.filePath("missing.md")}});
        QVERIFY(!missing["ok"].toBool());
        QVERIFY(missing["error"].toString().contains("missing.md"));
        // The launcher's permission to take the focus ends up where Qt looks.
        const auto forget = qScopeGuard([] { qunsetenv("XDG_ACTIVATION_TOKEN"); });
        QSignalSpy asked(&app.control, &Control::openRequested);
        QVERIFY(app.control.handle({{"command", "open"}, {"activationToken", "a-token"}})["ok"].toBool());
        QCOMPARE(qgetenv("XDG_ACTIVATION_TOKEN"), QByteArray("a-token"));
        QCOMPARE(asked.size(), 1);
        // Another script, by its title or its file.
        QVERIFY(write(dir.filePath("scripts/-b.md"), "one two"));
        QTRY_COMPARE(app.library.scripts().size(), 2);
        for (const QString &name : QStringList{"-b", "a.md", "-b.md"}) {
            const auto opened = app.control.handle({{"command", "script"}, {"value", name}});
            QVERIFY(opened["ok"].toBool());
            QCOMPARE(opened["script"].toString(), name.chopped(name.endsWith(".md") ? 3 : 0));
        }
        QCOMPARE(asked.size(), 1);
        QVERIFY(write(dir.filePath("scripts/a.md.txt"), "three"));
        QTRY_COMPARE(app.library.scripts().size(), 3);
        QCOMPARE(app.control.handle({{"command", "script"}, {"value", "a.md"}})["file"].toString(), QString("a.md"));
        QCOMPARE(app.control.handle({{"command", "script"}, {"value", "-b"}})["file"].toString(), QString("-b.md"));
        QVERIFY(!app.control.handle({{"command", "script"}, {"value", "../settings.json"}})["ok"].toBool());
        QCOMPARE(app.library.title(), QString("-b"));
        run("play");
        app.library.create();
        QVERIFY(!run("status")["playing"].toBool());
        QVERIFY(!run("play")["ok"].toBool());
    }

    void theBarCanFollowAlong() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("scripts"));
        QVERIFY(write(dir.filePath("scripts/a.md"), verses().toUtf8()));
        QVERIFY(pretendVoiceModel(dir.filePath("voice")));
        const QString path = dir.filePath("omaprompter.json");
        const auto said = [&] { return QJsonDocument::fromJson(contents(path)).object(); };
        {
            App app({dir.filePath("settings.json"), dir.filePath("scripts"), dir.filePath("voice")},
                    std::make_unique<FakePicker>(), nullptr, std::make_unique<FakeEar>());
            app.settings.set("countdown", 0);
            app.settings.set("followVoice", true);
            app.begin();
            QVERIFY(app.control.listen(dir.filePath("socket")));
            QCOMPARE(said()["script"].toString(), QString("a"));
            QVERIFY(!said()["playing"].toBool());
            QVERIFY(!said()["listening"].toBool());
            QVERIFY(!(QFile::permissions(path) & (QFile::ReadGroup | QFile::ReadOther)));

            app.prompter.play();
            QTRY_VERIFY(said()["playing"].toBool());
            QVERIFY(said()["listening"].toBool());
            // Again every second, though nobody reads and the text waits.
            const auto then = said()["time"].toInteger();
            QTRY_VERIFY(said()["time"].toInteger() > then);
            app.prompter.pause();
            QTRY_VERIFY(!said()["playing"].toBool());
            QVERIFY(!said()["listening"].toBool());
        }
        QVERIFY(!QFileInfo::exists(path));
    }

    void theBarOnlyShowsWhatItUnderstands() {
        QJSEngine engine;
        const QByteArray source = contents(QFINDTESTDATA("../plugin/Model.js"));
        QVERIFY(!source.isEmpty());
        QVERIFY(!engine.evaluate(source).isError());
        const auto js = [&](const QString &code) { return engine.evaluate(code).toString(); };
        for (const QString &bad : QStringList{"undefined", "''", "'{'", "'[]'", "'null'", "'{\"running\":1}'", "'{\"ok\":true,\"running\":false}'"})
            QCOMPARE(js("status(" + bad + ").running"), QString("false"));
        engine.evaluate(R"(var s = status(JSON.stringify({ running: true, playing: "yes", countdown: 2, listening: true,
            script: "<img src=x>\n" + "a".repeat(500), file: 5, secondsLeft: "soon" })))");
        QCOMPARE(js("s.playing"), QString("true"));
        QCOMPARE(js("s.script.length"), QString("200"));
        QVERIFY(js("s.script").startsWith("<img src=x> a"));
        QCOMPARE(js("s.file + s.secondsLeft"), QString("0"));
        QCOMPARE(js("status('{\"running\":true,\"countdown\":0}').playing"), QString("false"));
        QCOMPARE(js("scripts('{\"scripts\":[null,{\"file\":7},{\"file\":\"a.md\",\"title\":\"a\"}]}').map(s => s.title).join()"), QString("a"));
        QCOMPARE(js("scripts('{\"scripts\":{}}').length"), QString("0"));
        QCOMPARE(js("clock(59.7) + ' ' + clock(605)"), QString("1:00 10:05"));
        // Text that may hold anything is never read as markup.
        const QString menu = contents(QFINDTESTDATA("../plugin/Menu.qml"));
        QCOMPARE(menu.count(QRegularExpression("\\bText \\{")), menu.count("textFormat: Text.PlainText"));
        QVERIFY(menu.contains("textFormat: Text.PlainText"));
    }

    // Voice

    void soundIsMeasuredLikeTheModelLearnedIt() {
        // Two notes, against what kaldi-native-fbank gives with NeMo's settings.
        std::vector<float> sound(4000);
        for (int i = 0; i < 4000; ++i)
            sound[i] = float(.3 * std::sin(2 * M_PI * 440 * i / 16000) + .1 * std::sin(2 * M_PI * 3000 * i / 16000));
        SoundBands bands(80);
        // In pieces, as a microphone gives them.
        for (int i = 0; i < 4000; i += 777)
            bands.accept(sound.data() + i, std::min(777, 4000 - i));
        QCOMPARE(bands.frames().size(), size_t(24));
        const QList<int> some{0, 5, 12, 30, 52, 53, 79};
        const QMap<int, QList<double>> expected{
            {0, {-9.1004, -5.9028, -1.2377, -7.8775, -4.7397, -3.1915, -13.1702}},
            {10, {-15.7008, -12.554, -1.4959, -16.6234, -12.1498, -6.1153, -16.6355}},
        };
        for (auto it = expected.begin(); it != expected.end(); ++it)
            for (int i = 0; i < some.size(); ++i)
                QVERIFY2(std::abs(bands.frames()[it.key()][some[i]] - it.value()[i]) < .02,
                         qPrintable(QString("frame %1, band %2: %3").arg(it.key()).arg(some[i]).arg(bands.frames()[it.key()][some[i]])));
        bands.drop(20);
        QCOMPARE(bands.frames().size(), size_t(4));
    }

    void onlySpokenWordsAreListenedFor() {
        const QString script = "# Title\nIt\u2019s **very** loud [wave] now\n- Half-time, \\[really\\]";
        Follower follower;
        follower.setScript(script);
        QStringList words;
        for (const auto &word : follower.words()) {
            words << word.text;
            QCOMPARE(script.mid(word.from, 1).toLower(), word.text.left(1));
        }
        QCOMPARE(words, (QStringList{"its", "very", "loud", "now", "half", "time", "really"}));
        QCOMPARE(Follower::alike("kernel", "kernel"), 1.0);
        QVERIFY(Follower::alike("everyone", "everone") > .8);
        QCOMPARE(Follower::alike("kernel", "candle"), 0.0);
        QCOMPARE(Follower::alike("in", "is"), 0.0);
    }

    void aReaderIsFoundInTheScript() {
        Follower follower;
        follower.setScript(verses());
        QStringList heard;
        const auto hear = [&](const QString &words) {
            for (const QString &word : words.split(' '))
                follower.hear(heard << word);
            return follower.at();
        };
        QCOMPARE(hear("apple bridge candle"), 3);
        // Misheard, and left out.
        QCOMPARE(hear("docter forest garden"), 7);
        // Something else entirely.
        QCOMPARE(hear("well anyway where was i"), 7);
        QCOMPARE(hear("the hammer"), 7);
        QCOMPARE(hear("island jacket"), 10);
        // One word from elsewhere is a coincidence, and a few are a place.
        QCOMPARE(hear("jungle"), 10);
        QCOMPARE(hear("kettle lemon magnet"), 38);
        QCOMPARE(hear("jacket kitchen ladder mirror"), 13);
        // The further away, the more words it takes.
        QCOMPARE(hear("dragon emerald falcon ginger hollow"), 58);
        QCOMPARE(hear("apple bridge candle doctor"), 58);
        QCOMPARE(hear("engine"), 5);
        QCOMPARE(hear(spoken(1) + ' ' + spoken(2, 1).section(' ', 0, 0)), 13);
        // Without anything to go by, it stays.
        QVERIFY(!follower.hear({}));
        QVERIFY(!follower.hear({"\u2581", "..."}));
        QCOMPARE(follower.at(), 13);
        follower.goTo(1000);
        QCOMPARE(follower.at(), 60);
        follower.setScript("");
        QVERIFY(!follower.hear({"apple"}));
    }

    void theScriptKeepsToItsReader() {
        ReadingAloud aloud(verses());
        aloud.prompter.play();
        QVERIFY(aloud.ear.on);
        // Nothing moves until they speak, however long that takes.
        aloud.wait(5000);
        QCOMPARE(aloud.prompter.offset(), 0.0);
        aloud.read(spoken(0, 4));
        // The line being read is the one on the reading line.
        aloud.read("zebra anchor basket");
        QVERIFY2(std::abs(aloud.ahead("zebra")) < .5, qPrintable(QString::number(aloud.ahead("zebra"))));
        // A pause, and words that aren't in the script, wait where they are.
        aloud.wait(1500);
        const double place = aloud.prompter.offset();
        aloud.read("sorry somebody is at the door");
        aloud.wait(5000);
        QVERIFY(std::abs(aloud.prompter.offset() - place) < .05 * aloud.prompter.lineHeight());
        // Skipping ahead goes there, without that being a move to go back from.
        aloud.read("lemon magnet needle octopus pepper quilt");
        aloud.wait(500);
        QVERIFY2(std::abs(aloud.ahead("lemon")) < 1.2, qPrintable(QString::number(aloud.ahead("lemon"))));
        QVERIFY(!aloud.prompter.canReturn());
        // The last word ends it, and turns the microphone off.
        aloud.read(spoken(7, 3));
        aloud.wait(1500);
        QVERIFY(!aloud.prompter.playing());
        QVERIFY(!aloud.ear.on);
    }

    void theReaderDecidesHowFarAheadTheTextIs() {
        // Without anything in between, more lead is that much more text gone by.
        const auto offset = [](double lead) {
            ReadingAloud aloud(verses());
            aloud.settings.set("voiceLead", lead);
            aloud.prompter.play();
            aloud.read(spoken(0, 5));
            aloud.wait(5000);
            return aloud.prompter.position() / aloud.prompter.lineHeight();
        };
        const double middle = offset(0);
        QVERIFY(std::abs(offset(1) - middle - 1) < .05);
        QVERIFY(std::abs(offset(-1) - middle + 1) < .05);

        // Even the most of it doesn't lose the last line, or the place in a pause.
        ReadingAloud aloud(verses(0, 3));
        aloud.settings.set("voiceLead", 2);
        aloud.prompter.play();
        aloud.read(spoken(0, 2) + " mirror number orange pencil");
        const int at = aloud.voice.follower().at();
        QCOMPARE(at, 16);
        aloud.wait(10000);
        QVERIFY(aloud.prompter.playing());
        aloud.prompter.pause();
        aloud.wait(1000);
        // Not even with larger text.
        aloud.settings.set("textSize", 5);
        aloud.prompter.play();
        QCOMPARE(aloud.voice.follower().at(), at);
        aloud.read("quarter ribbon");
        aloud.wait(1500);
        QVERIFY(!aloud.prompter.playing());
    }

    void aLeapToTheLastLineWaitsForItsWords() {
        ReadingAloud aloud(verses());
        aloud.settings.set("voiceLead", 2);
        aloud.prompter.play();
        aloud.read(spoken(0, 1));
        const QStringList last = verses(9, 1).simplified().split(' ');
        aloud.read(last.first(5).join(' '));
        aloud.wait(10000);
        QVERIFY(aloud.prompter.playing());
        QCOMPARE(aloud.voice.follower().at(), 59);
        aloud.read(last.last());
        aloud.wait(1500);
        QVERIFY(!aloud.prompter.playing());
    }

    void aModelTooSlowForTheComputerLeavesItToTheSetSpeed() {
        ReadingAloud aloud(verses());
        QSignalSpy told(&aloud.voice, &Voice::failed);
        aloud.prompter.play();
        aloud.read(spoken(0, 2));
        const double here = aloud.prompter.position();
        emit aloud.ear.overwhelmed();
        // On camera, going on beats stopping. It says so, and stays that way.
        QVERIFY(aloud.prompter.playing());
        QVERIFY(!aloud.ear.on);
        QVERIFY(!aloud.settings.value("followVoice").toBool());
        QCOMPARE(told.size(), 1);
        QVERIFY(told[0][0].toString().contains("FastConformer"));
        aloud.now += 2000;
        aloud.prompter.tick();
        QVERIFY(aloud.prompter.position() > here + aloud.prompter.lineHeight() / 4);
        aloud.prompter.pause();
        aloud.prompter.play();
        QCOMPARE(aloud.ear.starts, 1);
    }

    void theEndWaitsForTheLastWords() {
        // Room below the last line, where a script could run on to.
        ReadingAloud aloud(verses(0, 3) + "\n\n\n\n[wave]\n\n");
        aloud.prompter.play();
        aloud.read("apple bridge candle doctor engine forest garden hammer island jacket kitchen ladder mirror number orange pencil");
        aloud.wait(1000);
        const double place = aloud.prompter.position();
        // A pause for effect before the last two, and before the very last.
        aloud.wait(10000);
        QVERIFY(aloud.prompter.playing());
        QVERIFY(std::abs(aloud.prompter.position() - place) < 1);
        aloud.ear.say("quarter");
        aloud.wait(10000);
        QVERIFY(aloud.prompter.playing());
        QVERIFY(aloud.prompter.position() - place < aloud.prompter.lineHeight());
        // Misheard, it still was the last word.
        aloud.ear.say("ripen");
        aloud.wait(1000);
        QVERIFY(aloud.prompter.playing());
        aloud.wait(5000);
        QVERIFY(!aloud.prompter.playing());
        QVERIFY(!aloud.ear.on);
    }

    void aShortScriptWaitsForItsReader() {
        ReadingAloud aloud("Hello everyone");
        aloud.prompter.play();
        aloud.wait(10000);
        QVERIFY(aloud.prompter.playing());
        QCOMPARE(aloud.prompter.position(), 0.0);
        aloud.read("hello everyone");
        aloud.wait(1500);
        QVERIFY(!aloud.prompter.playing());
    }

    void aScriptMovedByHandIsReadFromThere() {
        ReadingAloud aloud(verses());
        aloud.prompter.play();
        aloud.read(spoken(0, 5));
        const double before = aloud.prompter.position();
        aloud.prompter.goToSource(int(aloud.prompter.text().indexOf("ticket")));
        QCOMPARE(aloud.voice.follower().at(), 18);
        aloud.wait(3000);
        QVERIFY(aloud.prompter.position() < before);
        // What was said before the move doesn't pull it back.
        aloud.read("silver ticket umbrella");
        QCOMPARE(aloud.voice.follower().at(), 21);
        // Neither does pausing, even within a line.
        aloud.prompter.pause();
        QVERIFY(!aloud.ear.on);
        aloud.wait(60000);
        aloud.prompter.play();
        QCOMPARE(aloud.voice.follower().at(), 21);
        // An edit keeps the reader's line.
        aloud.prompter.setText("# New start\n" + aloud.prompter.text());
        QCOMPARE(aloud.voice.follower().words()[aloud.voice.follower().at()].text, QString("silver"));
        aloud.read("velvet window");
        QCOMPARE(aloud.voice.follower().at(), 23);
    }

    void theMicrophoneIsOnlyOnForAReading() {
        auto owned = std::make_unique<FakeEar>();
        FakeEar &ear = *owned;
        Desk desk({{"A.md", verses().toUtf8()}}, nullptr, std::move(owned));
        QVERIFY(desk.ready());
        App &app = *desk.app;
        app.settings.set("countdown", 0);
        QSignalSpy notices(&app, &App::notice);
        // Without the setting, or without the speech model, it scrolls by itself.
        app.prompter.play();
        QTest::keyClick(desk.window, Qt::Key_V);
        QVERIFY(app.settings.value("followVoice").toBool());
        QVERIFY(!ear.on);
        QTRY_VERIFY(app.prompter.position() > 0);
        auto *hint = item(desk.window->contentItem(), "voiceHint");
        QVERIFY(hint->isVisible());
        QVERIFY(hint->property("text").toString().contains("speech model"));
        QVERIFY(item(desk.window->contentItem(), "voiceButton")->isVisible());

        // From the countdown on, once, and off with a pause.
        QVERIFY(pretendVoiceModel(desk.dir.filePath("ready")));
        VoiceModel model(desk.dir.filePath("ready"));
        Voice voice(&app.settings, &app.prompter, &model, &ear);
        app.prompter.pause();
        app.prompter.restart();
        app.settings.set("countdown", 1);
        app.prompter.play();
        QVERIFY(ear.on);
        QVERIFY(voice.listening());
        QCOMPARE(voice.microphone(), QString("Desk microphone"));
        QTRY_VERIFY(app.prompter.playing());
        QCOMPARE(ear.starts, 1);
        app.prompter.pause();
        QVERIFY(!ear.on);
        QVERIFY(voice.microphone().isEmpty());
        // Turned off in the middle, the script goes on at its speed.
        app.prompter.play();
        QVERIFY(ear.on);
        app.settings.set("followVoice", false);
        QVERIFY(!ear.on);
        const double place = app.prompter.position();
        QTRY_VERIFY(app.prompter.position() > place);
        // Trouble pauses it, so the words don't run away.
        app.settings.set("followVoice", true);
        QSignalSpy failed(&voice, &Voice::failed);
        emit ear.failed("no microphone is connected");
        QVERIFY(!app.prompter.playing());
        QVERIFY(!ear.on);
        QCOMPARE(failed.size(), 1);
        QVERIFY(failed[0][0].toString().contains("no microphone"));
    }

    void theSpeechModelIsDownloadedOnceAndChecked() {
        QTemporaryDir dir;
        const auto sha = [](const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); };
        const QByteArray small("words"), large(300000, 'x');
        QVERIFY(QDir(dir.path()).mkpath("from"));
        QVERIFY(write(dir.filePath("from/a"), small) && write(dir.filePath("from/b"), large));
        const QUrl url = QUrl::fromLocalFile(dir.filePath("from/"));
        const QString voice = dir.filePath("voice"), folder = dir.filePath("voice/en");
        const auto from = [&](const QList<VoiceModel::File> &files) { return VoiceModel::Source{"en", "English", url, files}; };
        const VoiceModel::File a{"a", small.size(), sha(small)}, b{"b", large.size(), sha(large)};

        // Files that aren't what they should be are not kept, and those that are stay.
        for (const auto &wrong : {VoiceModel::File{"b", large.size(), sha(small)}, {"b", large.size() - 1, b.sha256},
                                  {"b", large.size() + 1, b.sha256}, {"missing", 5, b.sha256}}) {
            VoiceModel model(voice, {from({a, wrong})});
            QSignalSpy failed(&model, &VoiceModel::failed);
            model.download();
            QVERIFY(model.downloading());
            QTRY_COMPARE(failed.size(), 1);
            QVERIFY(failed[0][0].toString().contains("English"));
            QVERIFY(!model.ready());
            QVERIFY(!model.downloading());
            QCOMPARE(QDir(folder).entryList(QDir::Files | QDir::Hidden), QStringList{"a"});
        }

        QVERIFY(QFile::remove(dir.filePath("from/a")));
        VoiceModel model(voice, {from({a, b}), {"other", "Other", url, {b}}});
        QVERIFY(!model.ready());
        QCOMPARE(model.megabytes(), 1);
        QSignalSpy failed(&model, &VoiceModel::failed);
        model.download();
        model.cancel();
        QVERIFY(!model.downloading());
        QTest::qWait(50);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(QDir(folder).entryList(QDir::Files | QDir::Hidden), QStringList{"a"});
        model.download();
        QTRY_VERIFY(model.ready());
        QCOMPARE(model.progress(), 1.0);
        QCOMPARE(contents(folder + "/b"), large);
        QVERIFY(VoiceModel(voice, {from({a, b})}).ready());
        QCOMPARE(failed.size(), 0);

        // Another one has files of its own, and leaves the first where it is.
        model.choose("no such model");
        QCOMPARE(model.name(), QString("English"));
        model.choose("other");
        QCOMPARE(model.name(), QString("Other"));
        QVERIFY(!model.ready());
        model.download();
        // Choosing in the middle of a download ends it.
        model.choose("en");
        QVERIFY(!model.downloading());
        QVERIFY(model.ready());
        const QVariantList list = model.list();
        QCOMPARE(list.size(), 2);
        QVERIFY(list[0].toMap()["recommended"].toBool() && !list[1].toMap()["recommended"].toBool());
        QVERIFY(list[0].toMap()["ready"].toBool() && !list[1].toMap()["ready"].toBool());
        QCOMPARE(failed.size(), 0);
    }

    void theFirstStartHasASample() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("scripts");
        {
            Library library(folder);
            library.begin({});
            QCOMPARE(library.file(), QString("Demo.md"));
            QVERIFY(library.text().contains("welcome to Omaprompter"));
        }
        // Trashed, it stays gone.
        QVERIFY(QFile::remove(folder + "/Demo.md"));
        Library library(folder);
        library.begin("Demo.md");
        QVERIFY(library.file().isEmpty() && library.text().isEmpty());
    }

    void theReadingLineGoesWhereTheLensIs() {
        Desk desk({{"A.md", verses().toUtf8()}});
        QVERIFY(desk.ready());
        App &app = *desk.app;
        auto *preview = item(desk.window->contentItem(), "preview");
        auto *handle = item(desk.window->contentItem(), "readingLineHandle");
        const auto line = [&] { return app.settings.value("readingLine").toDouble(); };
        QCOMPARE(line(), 35.0);

        // Dragged in the preview, from anywhere on it.
        const auto drag = [&](double by) {
            const QPointF from = handle->mapToScene({handle->width() / 3, handle->height() / 2});
            QTest::mousePress(desk.window, Qt::LeftButton, {}, from.toPoint());
            for (int i = 1; i <= 20; ++i)
                QTest::mouseMove(desk.window, (from + QPointF(0, by * preview->height() * i / 20)).toPoint());
            QTest::mouseRelease(desk.window, Qt::LeftButton, {}, (from + QPointF(0, by * preview->height())).toPoint());
        };
        item(desk.window->contentItem(), "editor")->forceActiveFocus();
        drag(.3);
        // The keys go to the preview with it, for the last bit.
        QVERIFY(preview->hasActiveFocus());
        QVERIFY2(std::abs(line() - 65) <= 2, qPrintable(QString::number(line())));
        // It is under the pointer, and the words go with it.
        QVERIFY(std::abs(handle->y() + handle->height() / 2 - preview->height() * line() / 100) < 1);
        // Never off the glass, or under the time that is left.
        auto *progress = item(desk.window->contentItem(), "progress");
        QVERIFY(progress->y() > 0);
        drag(.8);
        QCOMPARE(line(), 95.0);
        QCOMPARE(progress->y(), 0.0);
        drag(-1.2);
        QCOMPARE(line(), 5.0);
        QVERIFY(progress->y() > 0);

        // By keys, for whoever sits in front of the camera.
        QTest::keyClick(desk.window, Qt::Key_Down, Qt::ShiftModifier);
        QTest::keyClick(desk.window, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(line(), 7.0);
        QTest::keyClick(desk.window, Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(line(), 6.0);
        // The script stays where it was.
        QCOMPARE(app.prompter.position(), 0.0);

        // One that isn't shown can't be caught by accident.
        app.settings.set("showReadingLine", false);
        QVERIFY(!handle->isVisible());
    }

    void theSpeechModelIsAChoice() {
        auto owned = std::make_unique<FakeEar>();
        FakeEar &ear = *owned;
        Desk desk({{"A.md", verses().toUtf8()}}, nullptr, std::move(owned));
        QVERIFY(desk.ready());
        App &app = *desk.app;
        const QString voice = desk.dir.filePath("voice");
        QVERIFY(pretendVoiceModel(voice, 0));
        app.settings.set("countdown", 0);
        app.settings.set("followVoice", true);
        // It says which one it would get, and which one to pick.
        app.settings.set("voiceModel", "nemotron");
        auto *button = item(desk.window->contentItem(), "voiceButton");
        auto *box = item(desk.window->contentItem(), "voiceModelBox");
        QVERIFY(button->isVisible() && box->isVisible());
        QVERIFY(button->property("text").toString().contains("Nemotron"));
        QVERIFY(button->property("text").toString().contains("662"));
        QCOMPARE(box->property("displayText").toString(), QString("Nemotron Speech"));
        app.settings.set("voiceModel", "fastconformer");
        QCOMPARE(box->property("displayText").toString(), QString("FastConformer (recommended)"));
        QVERIFY(!button->isVisible());
        // The speed is up to the voice then, so neither the slider nor the keys change it.
        auto *speed = item(desk.window->contentItem(), "speedSlider");
        QVERIFY(!speed->isEnabled());
        item(desk.window->contentItem(), "preview")->forceActiveFocus();
        QTest::keyClick(desk.window, Qt::Key_Right);
        QCOMPARE(app.settings.value("speed").toDouble(), 140.0);
        QCOMPARE(app.settings.value("voiceLead").toDouble(), .5);
        QTest::keyClick(desk.window, Qt::Key_Left);
        QCOMPARE(app.settings.value("voiceLead").toDouble(), .25);
        app.settings.set("voiceModel", "nemotron");
        QVERIFY(speed->isEnabled());
        QTest::keyClick(desk.window, Qt::Key_Right);
        QCOMPARE(app.settings.value("speed").toDouble(), 145.0);
        app.settings.set("voiceModel", "fastconformer");
        app.prompter.play();
        QCOMPARE(ear.model, voice + "/fastconformer");
        // Changed in the middle of a reading, the new one takes over, or the
        // set speed does when that one isn't here.
        app.settings.set("voiceModel", "nemotron");
        QVERIFY(!ear.on);
        QVERIFY(app.prompter.playing());
        app.settings.set("voiceModel", "fastconformer");
        QVERIFY(ear.on);
        app.settings.set("voiceModel", "a stranger");
        QCOMPARE(app.settings.value("voiceModel").toString(), QString("fastconformer"));
        // It isn't part of the look.
        QVERIFY(pretendVoiceModel(voice, 1));
        app.settings.set("voiceModel", "nemotron");
        QCOMPARE(ear.model, voice + "/nemotron");
        app.settings.reset();
        QCOMPARE(app.settings.value("voiceModel").toString(), QString("nemotron"));
        QVERIFY(!ear.on);
    }

    // Theme and language

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowWritesAndPrompts() {
        // A temp language, theme and library, so the test never depends on
        // the desktop's, nor touches the user's scripts.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        auto given = std::make_unique<FakePicker>();
        FakePicker *picker = given.get();
        QDir(dir.path()).mkpath("scripts");
        App app({dir.filePath("settings.json"), dir.filePath("scripts"), dir.filePath("voice")}, std::move(given));
        app.settings.set("countdown", 0);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        app.expose(engine.rootContext());
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY2(!engine.rootObjects().isEmpty(), qPrintable(warnings.join('\n')));
        app.begin();
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // An empty library opens ready to write in, and keys are only text.
        auto *editor = item(window->contentItem(), "editor");
        QVERIFY(editor && editor->hasActiveFocus());
        for (const char c : QByteArray("Hi there you m?"))
            QTest::keyClick(window, c);
        QCOMPARE(app.library.text(), QString("Hi there you m?"));
        QVERIFY(!app.prompter.playing());
        QVERIFY(!app.settings.value("mirrorHorizontal").toBool());
        auto *counts = item(window->contentItem(), "counts");
        QCOMPARE(counts->property("text").toString(), QString("4 words"));

        // Characters a plain-text round trip would lose survive typing.
        auto *document = editor->property("textDocument").value<QQuickTextDocument *>();
        QVERIFY(document);
        app.library.edit(QString::fromUtf8("10\u00a0km"));
        QMetaObject::invokeMethod(&app.library, "opened");
        QTest::keyClick(window, Qt::Key_End, Qt::ControlModifier);
        QTest::keyClick(window, '!');
        QCOMPARE(app.library.text(), QString::fromUtf8("10\u00a0km!"));

        // After Escape the same keys drive the prompter.
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(item(window->contentItem(), "preview")->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(app.prompter.playing());
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!app.prompter.playing());
        QTest::keyClick(window, Qt::Key_M);
        QVERIFY(app.settings.value("mirrorHorizontal").toBool());
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(app.settings.value("speed").toDouble(), 145.0);
        QCOMPARE(app.library.text(), QString::fromUtf8("10\u00a0km!"));

        // Naming it, and going back to writing with Enter.
        auto *title = item(window->contentItem(), "titleField");
        QTest::keyClick(window, Qt::Key_F2);
        QVERIFY(title->hasActiveFocus());
        for (const char c : QByteArray("Run"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(app.library.file(), QString("Run.md"));
        QCOMPARE(title->property("text").toString(), QString("Run"));
        QVERIFY(editor->hasActiveFocus());
        QCOMPARE(contents(dir.filePath("scripts/Run.md")), QByteArray("10\xc2\xa0km!"));

        // Another program's edit shows up in the editor.
        QVERIFY(write(dir.filePath("scripts/Run.md"), "From outside, with more words"));
        QTRY_COMPARE(editor->property("text").toString(), QString("From outside, with more words"));

        QTest::keyClick(window, Qt::Key_O, Qt::ControlModifier);
        QCOMPARE(picker->asked, 1);

        // Up on the prompter, and down again from there.
        auto *view = window->findChild<QQuickWindow *>("prompterWindow");
        if (!view)
            for (QWindow *other : QGuiApplication::topLevelWindows())
                if (other->objectName() == "prompterWindow")
                    view = qobject_cast<QQuickWindow *>(other);
        QVERIFY(view);
        QVERIFY(!view->isVisible());
        QTest::keyClick(window, Qt::Key_F5);
        QVERIFY(app.prompter.shown());
        QTRY_VERIFY(view->isVisible());
        QCOMPARE(view->visibility(), QWindow::FullScreen);
        QVERIFY(QTest::qWaitForWindowActive(view));
        QTest::keyClick(view, Qt::Key_Space);
        QVERIFY(app.prompter.playing());
        // Closing the editor leaves the script up, and it comes back after.
        window->close();
        QVERIFY(!window->isVisible());
        QVERIFY(app.prompter.playing());
        QTest::keyClick(view, Qt::Key_Escape);
        QVERIFY(!app.prompter.shown());
        QVERIFY(!app.prompter.playing());
        QTRY_VERIFY(!view->isVisible());
        QVERIFY(window->isVisible());

        auto *help = window->findChild<QObject *>("help");
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Trash asks first, and closing the question keeps the script.
        auto *trash = window->findChild<QObject *>("trashDialog");
        QVERIFY(trash);
        QMetaObject::invokeMethod(trash, "ask", Q_ARG(QVariant, "Run.md"), Q_ARG(QVariant, "Run"));
        QTRY_VERIFY(trash->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!trash->property("visible").toBool());
        QVERIFY(QFileInfo::exists(dir.filePath("scripts/Run.md")));

        // Section names are listed as they are written.
        app.library.edit("# Q & A <b>live</b>\nwords");
        auto *sections = item(window->contentItem(), "sectionBox")->property("popup").value<QObject *>();
        QMetaObject::invokeMethod(sections, "open");
        QTRY_VERIFY(sections->property("opened").toBool());
        QQuickItem *row = nullptr;
        QMetaObject::invokeMethod(sections->property("contentItem").value<QQuickItem *>(), "itemAtIndex",
                                  Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0));
        QVERIFY(row);
        const auto *name = row->property("contentItem").value<QQuickItem *>();
        QCOMPARE(name->property("text").toString(), QString("Q & A <b>live</b>"));
        QVERIFY(name->property("textFormat").isValid());
        QCOMPARE(name->property("textFormat").toInt(), int(Qt::PlainText));
        QMetaObject::invokeMethod(sections, "close");
        QTRY_VERIFY(!sections->property("visible").toBool());

        // A problem is shown until it is read.
        emit app.library.failed("Something went wrong");
        QCOMPARE(item(window->contentItem(), "noticeText")->property("text").toString(), QString("Something went wrong"));
        QVERIFY(item(window->contentItem(), "notice")->isVisible());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmaprompterTests)
#include "omaprompter_tests.moc"
