// The app's words in its other languages (i18n/*.json): every marked English
// text has one in each, with the same "%1" places and all its plural forms.
// The texts are looked up in the source itself, so a new qsTr("...") without
// its translations fails here.

#include "Languages.h"
#include "Words.h"

#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace cj;

namespace {

const QStringList kTranslated{QStringLiteral("he"), QStringLiteral("es"), QStringLiteral("fr"), QStringLiteral("de"), QStringLiteral("ru")};

QByteArray contents(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Every text the source marks for translation, joined where it is written in
// pieces ("one " + "two" in QML, "one " "two" in C++).
QSet<QString> markedTexts()
{
    static const QRegularExpression marked(QStringLiteral(
        R"re(\b(?:qsTr|tr|words|QT_TR_NOOP)\(\s*((?:"(?:[^"\\]|\\.)*"\s*\+?\s*)+))re"));
    static const QRegularExpression piece(QStringLiteral(R"re("((?:[^"\\]|\\.)*)")re"));
    static const QRegularExpression comment(QStringLiteral(R"re(^\s*//.*$)re"), QRegularExpression::MultilineOption);
    QSet<QString> out;
    QDirIterator files(QStringLiteral(CJ_SOURCE_DIR "/src"), {QStringLiteral("*.qml"), QStringLiteral("*.js"), QStringLiteral("*.cpp"), QStringLiteral("*.h")},
                       QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QString source = QString::fromUtf8(contents(files.next())).remove(comment);
        for (auto text = marked.globalMatch(source); text.hasNext();) {
            QString whole;
            for (auto part = piece.globalMatch(text.next().captured(1)); part.hasNext();)
                whole += part.next().captured(1);
            // \n, \" and \u2026 mean in JSON what they mean in the source.
            out << QJsonDocument::fromJson("[\"" + whole.toUtf8() + "\"]").array().first().toString();
        }
    }
    return out;
}

QStringList arguments(const QString& text)
{
    static const QRegularExpression argument(QStringLiteral("%\\d"));
    QStringList out;
    for (auto m = argument.globalMatch(text); m.hasNext();)
        out << m.next().captured();
    out.sort();
    return out;
}

} // namespace

class TestLanguages : public QObject
{
    Q_OBJECT

private slots:
    void everyTextIsTranslated_data()
    {
        QTest::addColumn<QString>("code");
        for (const QString& code : kTranslated)
            QTest::newRow(qPrintable(code)) << code;
    }
    void everyTextIsTranslated()
    {
        QFETCH(QString, code);
        static const QSet<QString> texts = markedTexts();
        QVERIFY2(texts.size() > 500, qPrintable(QString::number(texts.size())));
        const QJsonObject words = QJsonDocument::fromJson(contents(QStringLiteral(CJ_SOURCE_DIR "/i18n/%1.json").arg(code))).object();
        const int forms = code == QLatin1String("ru") ? 3 : 2;
        QStringList wrong;
        for (const QString& text : texts) {
            const QJsonValue given = words.value(text);
            const bool counts = text.contains(QLatin1String("%n"));
            if (counts ? given.toArray().size() != forms : given.toString().isEmpty())
                wrong << QStringLiteral("missing: ") + text;
            else if (!counts && arguments(given.toString()) != arguments(text))
                wrong << QStringLiteral("other %1, %2 than in: ") + text;
        }
        for (const QString& text : words.keys())
            if (!texts.contains(text))
                wrong << QStringLiteral("no longer used: ") + text;
        wrong.sort();
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QLatin1Char('\n'))));
    }

    void pluralForms()
    {
        const auto form = [](const char* code, int n) { return JsonTranslator::pluralForm(QString::fromLatin1(code), n); };
        QCOMPARE(form("en", 0), 1);
        QCOMPARE(form("en", 1), 0);
        QCOMPARE(form("fr", 0), 0);
        QCOMPARE(form("ru", 1), 0);
        QCOMPARE(form("ru", 21), 0);
        QCOMPARE(form("ru", 3), 1);
        QCOMPARE(form("ru", 11), 2);
        QCOMPARE(form("ru", 12), 2);
        QCOMPARE(form("ru", 112), 2);
        QCOMPARE(form("ru", 25), 2);
    }

    void languagesTakeTurns()
    {
        Languages languages;
        QSignalSpy changed(&languages, &Languages::changed);
        QCOMPARE(Languages::choices().size(), kTranslated.size() + 1);
        languages.use(QStringLiteral("es"));
        QCOMPARE(words("Install"), QStringLiteral("Instalar"));
        QVERIFY(!languages.rightToLeft());
        languages.use(QStringLiteral("he"));
        QCOMPARE(words("Install"), QStringLiteral("התקנה"));
        QVERIFY(languages.rightToLeft());
        languages.use(QStringLiteral("en"));
        QCOMPARE(words("Install"), QStringLiteral("Install"));
        QCOMPARE(words("%n episode(s)", 1), QStringLiteral("1 episode"));
        QCOMPARE(words("%n episode(s)", 4), QStringLiteral("4 episodes"));
        // A language we do not have: English.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("No words")));
        languages.use(QStringLiteral("xx"));
        QCOMPARE(languages.current(), QStringLiteral("en"));
        QCOMPARE(changed.size(), 4);
        // An unknown text stays as it is.
        QCOMPARE(words("Not a text of the app"), QStringLiteral("Not a text of the app"));
    }

    // Names and numbers in a Hebrew sentence keep their own order inside it.
    void argumentsKeepTheirOrder()
    {
        Languages languages;
        languages.use(QStringLiteral("he"));
        QVERIFY(words("%1 GB").startsWith(QChar(0x2068)) && words("%1 GB").endsWith(QChar(0x2069)));
        const QString resized = words("%1 on · %2p → %3p");
        QVERIFY2(resized.contains(QStringLiteral("\u2068%2p → %3p\u2069")), qPrintable(resized));
        // The kinds of file in a file window's filter are not a sentence.
        QVERIFY(!words("All files (*)").contains(QChar(0x2068)));
    }
};

QTEST_GUILESS_MAIN(TestLanguages)
#include "tst_languages.moc"
