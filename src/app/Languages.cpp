#include "Languages.h"

#include "Logging.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>

// The files are resources of this static library.
static void initWords() { Q_INIT_RESOURCE(i18n); }

namespace cj {
namespace {

struct Language
{
    const char* code;
    const char* name;   // in the language itself
};
constexpr Language kLanguages[] = {
    {"en", "English"}, {"he", "עברית"}, {"es", "Español"}, {"fr", "Français"}, {"de", "Deutsch"}, {"ru", "Русский"},
};

} // namespace

// A word that is read right to left, with what will be put into it ("%1",
// also "%1 GB" and "%1p → %2p") kept apart, so that a film's name, a folder
// or a number does not mix its own order into the sentence around it.
static QString keepingArgumentsApart(QString words)
{
    static const QRegularExpression argument(QStringLiteral("(%\\d(?: ?[A-Za-z×]+)*(?:\\s*→\\s*%\\d(?: ?[A-Za-z×]+)*)*)"));
    return words.replace(argument, QStringLiteral("\u2068\\1\u2069"));
}

bool JsonTranslator::read(const QString& code, const QString& file)
{
    m_code = code;
    m_words.clear();
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject words = QJsonDocument::fromJson(in.readAll()).object();
    m_words.reserve(words.size());
    const auto text = [&](const QJsonValue& value) {
        return Languages::readsRightToLeft(code) ? keepingArgumentsApart(value.toString()) : value.toString();
    };
    for (auto it = words.begin(); it != words.end(); ++it) {
        QStringList forms;
        if (it.value().isArray())
            for (const QJsonValue& form : it.value().toArray())
                forms << text(form);
        else
            forms << text(it.value());
        m_words.insert(it.key().toUtf8(), forms);
    }
    return !m_words.isEmpty();
}

int JsonTranslator::pluralForm(const QString& code, int n)
{
    if (code == QLatin1String("ru")) {
        const int one = n % 10, two = n % 100;
        return one == 1 && two != 11 ? 0 : one >= 2 && one <= 4 && (two < 12 || two > 14) ? 1 : 2;
    }
    if (code == QLatin1String("fr"))
        return n < 2 ? 0 : 1;
    return n == 1 ? 0 : 1;
}

QString JsonTranslator::translate(const char*, const char* source, const char*, int n) const
{
    const auto found = m_words.constFind(QByteArray::fromRawData(source, qsizetype(qstrlen(source))));
    if (found == m_words.constEnd())
        return {};
    return found->value(n < 0 ? 0 : std::min(pluralForm(m_code, n), int(found->size()) - 1));
}

Languages::Languages(QObject* parent) : QObject(parent)
{
    initWords();
}

Languages::~Languages()
{
    QCoreApplication::removeTranslator(&m_translator);
}

QVariantList Languages::choices()
{
    QVariantList out;
    for (const Language& l : kLanguages)
        out << QVariant(QVariantList{QString::fromLatin1(l.code), QString::fromUtf8(l.name)});
    return out;
}

QString Languages::ofSystem()
{
    const QString code = QLocale::system().name().section(QLatin1Char('_'), 0, 0);
    for (const Language& l : kLanguages)
        if (code == QLatin1String(l.code))
            return code;
    return QStringLiteral("en");
}

void Languages::use(const QString& wanted)
{
    QCoreApplication::removeTranslator(&m_translator);
    // English is a file too, for its plural forms only.
    const QString code = m_translator.read(wanted, QStringLiteral(":/i18n/%1.json").arg(wanted)) ? wanted : QStringLiteral("en");
    if (code != wanted) {
        if (!wanted.isEmpty())
            qCWarning(lcApp) << "No words for the language" << wanted;
        m_translator.read(code, QStringLiteral(":/i18n/en.json"));
    }
    QCoreApplication::installTranslator(&m_translator);
    m_current = code;
    emit changed();
}

} // namespace cj
