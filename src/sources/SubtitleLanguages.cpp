#include "SubtitleLanguages.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>

namespace cj::subtitleLanguages {

namespace {

struct Entry
{
    const char* code;
    const char* name;
    const char* aliases;   // other codes add-ons use, space-separated
};

// OpenSubtitles' languages. English first; the rest by name.
constexpr Entry kLanguages[] = {
    {"eng", QT_TR_NOOP("English"), "en"},
    {"alb", QT_TR_NOOP("Albanian"), "sq sqi"},
    {"ara", QT_TR_NOOP("Arabic"), "ar"},
    {"arm", QT_TR_NOOP("Armenian"), "hy hye"},
    {"baq", QT_TR_NOOP("Basque"), "eu eus"},
    {"bel", QT_TR_NOOP("Belarusian"), "be"},
    {"ben", QT_TR_NOOP("Bengali"), "bn"},
    {"bos", QT_TR_NOOP("Bosnian"), "bs"},
    {"bre", QT_TR_NOOP("Breton"), "br"},
    {"bul", QT_TR_NOOP("Bulgarian"), "bg"},
    {"bur", QT_TR_NOOP("Burmese"), "my mya"},
    {"cat", QT_TR_NOOP("Catalan"), "ca"},
    {"chi", QT_TR_NOOP("Chinese (simplified)"), "zh zho zhs chs zh-cn"},
    {"zht", QT_TR_NOOP("Chinese (traditional)"), "zh-tw cht"},
    {"hrv", QT_TR_NOOP("Croatian"), "hr"},
    {"cze", QT_TR_NOOP("Czech"), "cs ces"},
    {"dan", QT_TR_NOOP("Danish"), "da"},
    {"dut", QT_TR_NOOP("Dutch"), "nl nld"},
    {"epo", QT_TR_NOOP("Esperanto"), "eo"},
    {"est", QT_TR_NOOP("Estonian"), "et"},
    {"fin", QT_TR_NOOP("Finnish"), "fi"},
    {"fre", QT_TR_NOOP("French"), "fr fra"},
    {"glg", QT_TR_NOOP("Galician"), "gl"},
    {"geo", QT_TR_NOOP("Georgian"), "ka kat"},
    {"ger", QT_TR_NOOP("German"), "de deu"},
    {"ell", QT_TR_NOOP("Greek"), "el gre"},
    {"heb", QT_TR_NOOP("Hebrew"), "he iw"},
    {"hin", QT_TR_NOOP("Hindi"), "hi"},
    {"hun", QT_TR_NOOP("Hungarian"), "hu"},
    {"ice", QT_TR_NOOP("Icelandic"), "is isl"},
    {"ind", QT_TR_NOOP("Indonesian"), "id"},
    {"ita", QT_TR_NOOP("Italian"), "it"},
    {"jpn", QT_TR_NOOP("Japanese"), "ja"},
    {"kaz", QT_TR_NOOP("Kazakh"), "kk"},
    {"khm", QT_TR_NOOP("Khmer"), "km"},
    {"kor", QT_TR_NOOP("Korean"), "ko"},
    {"lav", QT_TR_NOOP("Latvian"), "lv"},
    {"lit", QT_TR_NOOP("Lithuanian"), "lt"},
    {"ltz", QT_TR_NOOP("Luxembourgish"), "lb"},
    {"mac", QT_TR_NOOP("Macedonian"), "mk mkd"},
    {"may", QT_TR_NOOP("Malay"), "ms msa"},
    {"mal", QT_TR_NOOP("Malayalam"), "ml"},
    {"mon", QT_TR_NOOP("Mongolian"), "mn"},
    {"nor", QT_TR_NOOP("Norwegian"), "no nb nob nn nno"},
    {"oci", QT_TR_NOOP("Occitan"), "oc"},
    {"per", QT_TR_NOOP("Persian"), "fa fas"},
    {"pol", QT_TR_NOOP("Polish"), "pl"},
    {"por", QT_TR_NOOP("Portuguese"), "pt pt-pt"},
    {"pob", QT_TR_NOOP("Portuguese (Brazil)"), "pt-br ptbr"},
    {"rum", QT_TR_NOOP("Romanian"), "ro ron"},
    {"rus", QT_TR_NOOP("Russian"), "ru"},
    {"scc", QT_TR_NOOP("Serbian"), "sr srp"},
    {"sin", QT_TR_NOOP("Sinhala"), "si"},
    {"slo", QT_TR_NOOP("Slovak"), "sk slk"},
    {"slv", QT_TR_NOOP("Slovenian"), "sl"},
    {"spa", QT_TR_NOOP("Spanish"), "es"},
    {"swa", QT_TR_NOOP("Swahili"), "sw"},
    {"swe", QT_TR_NOOP("Swedish"), "sv"},
    {"tgl", QT_TR_NOOP("Tagalog"), "tl fil"},
    {"tam", QT_TR_NOOP("Tamil"), "ta"},
    {"tel", QT_TR_NOOP("Telugu"), "te"},
    {"tha", QT_TR_NOOP("Thai"), "th"},
    {"tur", QT_TR_NOOP("Turkish"), "tr"},
    {"ukr", QT_TR_NOOP("Ukrainian"), "uk"},
    {"urd", QT_TR_NOOP("Urdu"), "ur"},
    {"vie", QT_TR_NOOP("Vietnamese"), "vi"},
};

// Every way of writing a language, lower case -> its code.
const QHash<QString, QString>& lookup()
{
    static const QHash<QString, QString> table = [] {
        QHash<QString, QString> t;
        for (const Entry& e : kLanguages) {
            const QString code = QString::fromLatin1(e.code);
            t.insert(code, code);
            t.insert(QString::fromLatin1(e.name).toLower(), code);
            for (const QString& alias : QString::fromLatin1(e.aliases).split(QLatin1Char(' '), Qt::SkipEmptyParts))
                t.insert(alias, code);
        }
        // Names add-ons write without the brackets.
        t.insert(QStringLiteral("portuguese-br"), QStringLiteral("pob"));
        t.insert(QStringLiteral("brazilian portuguese"), QStringLiteral("pob"));
        t.insert(QStringLiteral("brazilian"), QStringLiteral("pob"));
        t.insert(QStringLiteral("chinese"), QStringLiteral("chi"));
        t.insert(QStringLiteral("farsi"), QStringLiteral("per"));
        t.insert(QStringLiteral("greek modern"), QStringLiteral("ell"));
        t.insert(QStringLiteral("spanish latin america"), QStringLiteral("spa"));
        t.insert(QStringLiteral("latino"), QStringLiteral("spa"));
        t.insert(QStringLiteral("castellano"), QStringLiteral("spa"));
        t.insert(QStringLiteral("serbo-croatian"), QStringLiteral("scc"));
        t.insert(QStringLiteral("filipino"), QStringLiteral("tgl"));
        // Each language's own name for itself, as some add-ons write it.
        static const char* const native[][2] = {
            {"english", "eng"}, {"עברית", "heb"}, {"العربية", "ara"}, {"عربي", "ara"},
            {"русский", "rus"}, {"français", "fre"}, {"francais", "fre"}, {"deutsch", "ger"},
            {"español", "spa"}, {"espanol", "spa"}, {"italiano", "ita"}, {"português", "por"},
            {"portugues", "por"}, {"português do brasil", "pob"}, {"polski", "pol"},
            {"日本語", "jpn"}, {"中文", "chi"}, {"简体中文", "chi"}, {"繁體中文", "zht"},
            {"ελληνικά", "ell"}, {"türkçe", "tur"}, {"turkce", "tur"}, {"nederlands", "dut"},
            {"svenska", "swe"}, {"norsk", "nor"}, {"dansk", "dan"}, {"suomi", "fin"},
            {"magyar", "hun"}, {"čeština", "cze"}, {"cesky", "cze"}, {"română", "rum"},
            {"romana", "rum"}, {"українська", "ukr"}, {"български", "bul"}, {"hrvatski", "hrv"},
            {"srpski", "scc"}, {"српски", "scc"}, {"slovenčina", "slo"}, {"slovenščina", "slv"},
            {"한국어", "kor"}, {"ไทย", "tha"}, {"tiếng việt", "vie"}, {"bahasa indonesia", "ind"},
            {"bahasa melayu", "may"}, {"हिन्दी", "hin"}, {"فارسی", "per"}, {"اردو", "urd"},
            {"eesti", "est"}, {"latviešu", "lav"}, {"lietuvių", "lit"}, {"íslenska", "ice"},
            {"català", "cat"}, {"euskara", "baq"}, {"galego", "glg"}, {"shqip", "alb"},
        };
        for (const auto& n : native)
            t.insert(QString::fromUtf8(n[0]), QString::fromLatin1(n[1]));
        return t;
    }();
    return table;
}

} // namespace

const QList<Language>& all()
{
    static const QList<Language> list = [] {
        QList<Language> l;
        for (const Entry& e : kLanguages)
            l << Language{QString::fromLatin1(e.code), QString::fromLatin1(e.name)};
        return l;
    }();
    return list;
}

QStringList defaults()
{
    return {QStringLiteral("eng"), QStringLiteral("heb"), QStringLiteral("ara"), QStringLiteral("rus"),
            QStringLiteral("fre"), QStringLiteral("ger"), QStringLiteral("spa"), QStringLiteral("ita"),
            QStringLiteral("por"), QStringLiteral("pol"), QStringLiteral("jpn")};
}

QString codeOf(const QString& label)
{
    const auto find = [](const QString& key) -> QString {
        const auto it = lookup().constFind(key);
        return it != lookup().constEnd() ? *it : QString();
    };
    QString key = label.trimmed().toLower();
    key.replace(QLatin1Char('_'), QLatin1Char('-'));
    if (const QString code = find(key); !code.isEmpty())
        return code;
    // "en-US", "fr-CA": the language part ("pt-BR" is in the table itself).
    const QString base = key.section(QLatin1Char('-'), 0, 0);
    if (base != key)
        if (const QString code = find(base); !code.isEmpty())
            return code;
    // "Hebrew (forced)", "English [SDH]", "French - Canada": without what
    // is in brackets, then the words before a dash or comma.
    static const QRegularExpression bracketed(QStringLiteral("[\\(\\[\\{][^\\)\\]\\}]*[\\)\\]\\}]"));
    QString plain = key;
    plain.remove(bracketed);
    plain = plain.simplified();
    if (plain != key && !plain.isEmpty())
        if (const QString code = find(plain); !code.isEmpty())
            return code;
    static const QRegularExpression cut(QStringLiteral("\\s*[-,:;|/]\\s*|\\s+-\\s+"));
    const QString head = plain.split(cut, Qt::SkipEmptyParts).value(0).trimmed();
    if (!head.isEmpty() && head != plain && head != base)
        if (const QString code = find(head); !code.isEmpty())
            return code;
    // A language's name anywhere among the words ("Subtitles English
    // SDH"). Only names of four letters or more: short codes like "no",
    // "is" or "it" are also ordinary words.
    static const QRegularExpression word(QStringLiteral("[^\\p{L}]+"));
    for (const QString& w : plain.split(word, Qt::SkipEmptyParts)) {
        if (w.size() < 4)
            continue;
        if (const QString code = find(w); !code.isEmpty())
            return code;
    }
    return {};
}

QString codeOf(const SubtitleSource& subtitle)
{
    if (const QString code = codeOf(subtitle.language); !code.isEmpty())
        return code;
    if (const QString code = codeOf(subtitle.label); !code.isEmpty())
        return code;
    // "movie.he.srt", "Film.2020.eng.forced.srt": a part of the file name
    // between dots that is a language code or name.
    const QString name = subtitle.url.fileName();
    const QStringList parts = name.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    for (int i = int(parts.size()) - 2; i >= 1; --i) {   // not the first part, not the extension
        const QString part = parts[i].toLower();
        const auto it = lookup().constFind(part);
        if (it != lookup().constEnd())
            return *it;
    }
    return {};
}

QList<SubtitleSource> order(const QList<SubtitleSource>& subtitles, const QStringList& ticked)
{
    // A language's place: its place in the list (English is first there).
    QHash<QString, int> place;
    for (int i = 0; i < all().size(); ++i)
        place.insert(all()[i].code, i);
    const int languages = int(all().size());

    // Ticked languages come first, then the other known ones, then the
    // subtitles whose language nobody can read. Nothing is dropped.
    struct Ranked { int rank; SubtitleSource subtitle; };
    QList<Ranked> ranked;
    for (const SubtitleSource& sub : subtitles) {
        const QString code = codeOf(sub);
        int rank = 2 * languages;
        if (!code.isEmpty() && place.contains(code))
            rank = place.value(code) + (ticked.contains(code) ? 0 : languages);
        ranked << Ranked{rank, sub};
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) { return a.rank < b.rank; });
    QList<SubtitleSource> out;
    for (Ranked& r : ranked) {
        r.subtitle.select = false;
        out << r.subtitle;
    }
    if (!ranked.isEmpty() && ranked.first().rank < languages)
        out.first().select = true;
    return out;
}

} // namespace cj::subtitleLanguages
