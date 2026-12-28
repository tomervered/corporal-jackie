#pragma once
// The app's languages. The source has its words in English, marked with
// qsTr() in QML and tr() in C++; each other language is one readable file,
// i18n/<code>.json, that gives the words for them:
//   { "Install": "התקנה", "%n episode(s)": ["פרק אחד", "%n פרקים"] }
// A list holds the plural forms, in the order pluralForm() counts them. No
// build tool and no compiled copy: the file is read once when its language
// is picked, and a word is found by one hash lookup. A word missing from a
// file shows in English (tst_languages checks that none is).

#include <QHash>
#include <QObject>
#include <QTranslator>
#include <QVariantList>

namespace cj {

class JsonTranslator : public QTranslator
{
    Q_OBJECT

public:
    // Reads a language's file. False if it is missing or not a word list.
    bool read(const QString& code, const QString& file);
    QString translate(const char* context, const char* source, const char* disambiguation = nullptr,
                      int n = -1) const override;
    bool isEmpty() const override { return m_words.isEmpty(); }
    // Which form of a word goes with n things: 0, 1, ...
    static int pluralForm(const QString& code, int n);

private:
    QString m_code;
    QHash<QByteArray, QStringList> m_words;
};

class Languages : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString current READ current NOTIFY changed)            // "en", "he", ...
    Q_PROPERTY(bool rightToLeft READ rightToLeft NOTIFY changed)
    Q_PROPERTY(QVariantList choices READ choices CONSTANT)             // [[code, its own name], ...]

public:
    explicit Languages(QObject* parent = nullptr);
    ~Languages() override;

    QString current() const { return m_current; }
    bool rightToLeft() const { return readsRightToLeft(m_current); }
    static bool readsRightToLeft(const QString& code) { return code == QLatin1String("he"); }
    static QVariantList choices();
    // The system's language when it is one of ours, else "en".
    static QString ofSystem();
    // Switches the app's words; an unknown code is English.
    void use(const QString& code);

signals:
    void changed();

private:
    QString m_current = QStringLiteral("en");
    JsonTranslator m_translator;
};

} // namespace cj
