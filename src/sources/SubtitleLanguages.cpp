#include "SubtitleLanguages.h"

#include <QHash>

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
    {"eng", "English", "en"},
    {"alb", "Albanian", "sq sqi"},
    {"ara", "Arabic", "ar"},
    {"arm", "Armenian", "hy hye"},
    {"baq", "Basque", "eu eus"},
    {"bel", "Belarusian", "be"},
    {"ben", "Bengali", "bn"},
    {"bos", "Bosnian", "bs"},
    {"bre", "Breton", "br"},
    {"bul", "Bulgarian", "bg"},
    {"bur", "Burmese", "my mya"},
    {"cat", "Catalan", "ca"},
    {"chi", "Chinese (simplified)", "zh zho zhs chs zh-cn"},
    {"zht", "Chinese (traditional)", "zh-tw cht"},
    {"hrv", "Croatian", "hr"},
    {"cze", "Czech", "cs ces"},
    {"dan", "Danish", "da"},
    {"dut", "Dutch", "nl nld"},
    {"epo", "Esperanto", "eo"},
    {"est", "Estonian", "et"},
    {"fin", "Finnish", "fi"},
    {"fre", "French", "fr fra"},
    {"glg", "Galician", "gl"},
    {"geo", "Georgian", "ka kat"},
    {"ger", "German", "de deu"},
    {"ell", "Greek", "el gre"},
    {"heb", "Hebrew", "he iw"},
    {"hin", "Hindi", "hi"},
    {"hun", "Hungarian", "hu"},
    {"ice", "Icelandic", "is isl"},
    {"ind", "Indonesian", "id"},
    {"ita", "Italian", "it"},
    {"jpn", "Japanese", "ja"},
    {"kaz", "Kazakh", "kk"},
    {"khm", "Khmer", "km"},
    {"kor", "Korean", "ko"},
    {"lav", "Latvian", "lv"},
    {"lit", "Lithuanian", "lt"},
    {"ltz", "Luxembourgish", "lb"},
    {"mac", "Macedonian", "mk mkd"},
    {"may", "Malay", "ms msa"},
    {"mal", "Malayalam", "ml"},
    {"mon", "Mongolian", "mn"},
    {"nor", "Norwegian", "no nb nob nn nno"},
    {"oci", "Occitan", "oc"},
    {"per", "Persian", "fa fas"},
    {"pol", "Polish", "pl"},
    {"por", "Portuguese", "pt pt-pt"},
    {"pob", "Portuguese (Brazil)", "pt-br ptbr"},
    {"rum", "Romanian", "ro ron"},
    {"rus", "Russian", "ru"},
    {"scc", "Serbian", "sr srp"},
    {"sin", "Sinhala", "si"},
    {"slo", "Slovak", "sk slk"},
    {"slv", "Slovenian", "sl"},
    {"spa", "Spanish", "es"},
    {"swa", "Swahili", "sw"},
    {"swe", "Swedish", "sv"},
    {"tgl", "Tagalog", "tl fil"},
    {"tam", "Tamil", "ta"},
    {"tel", "Telugu", "te"},
    {"tha", "Thai", "th"},
    {"tur", "Turkish", "tr"},
    {"ukr", "Ukrainian", "uk"},
    {"urd", "Urdu", "ur"},
    {"vie", "Vietnamese", "vi"},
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
    QString key = label.trimmed().toLower();
    key.replace(QLatin1Char('_'), QLatin1Char('-'));
    if (const auto it = lookup().constFind(key); it != lookup().constEnd())
        return *it;
    // "en-US", "fr-CA": the language part ("pt-BR" is in the table itself).
    const QString base = key.section(QLatin1Char('-'), 0, 0);
    if (base != key)
        if (const auto it = lookup().constFind(base); it != lookup().constEnd())
            return *it;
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
        const QString code = codeOf(sub.language);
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
