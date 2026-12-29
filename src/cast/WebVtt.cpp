#include "WebVtt.h"

#include <QRegularExpression>
#include <QString>
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringList>

namespace cj::cast {

namespace {

QString decode(const QByteArray& raw)
{
    QByteArray data = raw;
    if (data.startsWith("\xef\xbb\xbf"))
        data.remove(0, 3);
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8.decode(data);
    if (!utf8.hasError())
        return text;
    QStringDecoder cp1252("windows-1252");
    if (cp1252.isValid())
        return cp1252.decode(data);
    return QString::fromLatin1(data);
}

// "0:01:02.34" (ASS) -> "00:01:02.340"
QString assTime(const QString& t)
{
    const QStringList hms = t.trimmed().split(QLatin1Char(':'));
    if (hms.size() != 3)
        return {};
    const QStringList sec = hms[2].split(QLatin1Char('.'));
    const int cs = sec.value(1).leftJustified(2, QLatin1Char('0')).left(2).toInt();
    return QStringLiteral("%1:%2:%3.%4")
        .arg(hms[0].toInt(), 2, 10, QLatin1Char('0'))
        .arg(hms[1].toInt(), 2, 10, QLatin1Char('0'))
        .arg(sec.value(0).toInt(), 2, 10, QLatin1Char('0'))
        .arg(cs * 10, 3, 10, QLatin1Char('0'));
}

QByteArray fromAss(const QString& text)
{
    QString out = QStringLiteral("WEBVTT\n\n");
    QStringList format;
    bool events = false;
    static const QRegularExpression tags(QStringLiteral(R"(\{[^}]*\})"));
    for (const QString& rawLine : text.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            events = line.compare(QLatin1String("[Events]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!events)
            continue;
        if (line.startsWith(QLatin1String("Format:"), Qt::CaseInsensitive)) {
            format.clear();
            for (const QString& f : line.mid(7).split(QLatin1Char(',')))
                format << f.trimmed().toLower();
            continue;
        }
        if (!line.startsWith(QLatin1String("Dialogue:"), Qt::CaseInsensitive) || format.isEmpty())
            continue;
        // The text is the last field and may hold commas.
        const QString body = line.mid(9).trimmed();
        QStringList fields;
        qsizetype at = 0;
        for (int i = 0; i + 1 < format.size(); ++i) {
            const qsizetype comma = body.indexOf(QLatin1Char(','), at);
            if (comma < 0)
                break;
            fields << body.mid(at, comma - at);
            at = comma + 1;
        }
        fields << body.mid(at);
        if (fields.size() != format.size())
            continue;
        const QString start = assTime(fields.value(format.indexOf(QStringLiteral("start"))));
        const QString end = assTime(fields.value(format.indexOf(QStringLiteral("end"))));
        QString words = fields.last();
        words.remove(tags);
        words.replace(QLatin1String("\\N"), QLatin1String("\n")).replace(QLatin1String("\\n"), QLatin1String("\n"));
        words.replace(QLatin1String("\\h"), QLatin1String(" "));
        if (start.isEmpty() || end.isEmpty() || words.trimmed().isEmpty())
            continue;
        out += start + QStringLiteral(" --> ") + end + QLatin1Char('\n') + words.trimmed() + QStringLiteral("\n\n");
    }
    return out.toUtf8();
}

QByteArray fromSrt(QString text)
{
    text.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    // 00:01:02,345 --> 00:01:04,000  ->  00:01:02.345 --> 00:01:04.000
    static const QRegularExpression times(
        QStringLiteral(R"((\d{1,2}:\d{2}:\d{2})[,.](\d{1,3})\s*-->\s*(\d{1,2}:\d{2}:\d{2})[,.](\d{1,3}))"));
    QString out = QStringLiteral("WEBVTT\n\n");
    for (const QString& block : text.split(QRegularExpression(QStringLiteral("\n\\s*\n")), Qt::SkipEmptyParts)) {
        QStringList lines = block.split(QLatin1Char('\n'));
        while (!lines.isEmpty() && !times.match(lines.first()).hasMatch())
            lines.removeFirst();  // the cue number
        if (lines.isEmpty())
            continue;
        const auto m = times.match(lines.takeFirst());
        auto pad = [](const QString& hms) { return hms.size() == 7 ? QLatin1Char('0') + hms : hms; };
        out += pad(m.captured(1)) + QLatin1Char('.') + m.captured(2).leftJustified(3, QLatin1Char('0')) + QStringLiteral(" --> ")
             + pad(m.captured(3)) + QLatin1Char('.') + m.captured(4).leftJustified(3, QLatin1Char('0')) + QLatin1Char('\n');
        out += lines.join(QLatin1Char('\n')).replace(QLatin1String("-->"), QLatin1String("->")) + QStringLiteral("\n\n");
    }
    return out.toUtf8();
}

} // namespace

QByteArray toWebVtt(const QByteArray& subtitle)
{
    const QString text = decode(subtitle);
    if (text.trimmed().startsWith(QLatin1String("WEBVTT")))
        return text.toUtf8();
    if (text.contains(QLatin1String("[Script Info]"), Qt::CaseInsensitive) || text.contains(QLatin1String("Dialogue:")))
        return fromAss(text);
    return fromSrt(text);
}

} // namespace cj::cast
