#pragma once
// Subtitle languages: the list the person picks from (Settings > Subtitles >
// Languages), and what that choice does to the subtitles add-ons send.
//
// The list is OpenSubtitles' own set of languages, with the codes its
// add-on uses (ISO 639-2/B, plus "pob" for Brazilian Portuguese and "zht"
// for traditional Chinese). Add-ons label their subtitles in many ways
// ("en", "eng", "English", "gre" or "ell"), so each label is read into one
// of these codes first.
//
// Nothing here leaves the computer: the choice only orders what an add-on
// already sent, and says which one to turn on. Nothing is left out.

#include "PlaybackTypes.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace cj::subtitleLanguages {

struct Language
{
    QString code;   // OpenSubtitles' code: "eng", "heb", "pob"
    QString name;   // in English: "English", "Portuguese (Brazil)"; words() translates it
};

// Every language, English first, then by name.
const QList<Language>& all();

// Ticked at first: WikiMaze's 11 languages (English, Hebrew, Arabic,
// Russian, French, German, Spanish, Italian, Portuguese, Polish, Japanese).
QStringList defaults();

// The code of a subtitle's language label, or "" when it is not known.
// Reads codes ("he", "heb", "pt-BR"), names in English or in the language
// itself ("Hebrew", "עברית"), and labels with more in them ("Hebrew
// (forced)", "English [SDH]", "French - Canada").
QString codeOf(const QString& label);
// A subtitle's language: its language field, else its label, else a part
// of its file name ("movie.he.srt").
QString codeOf(const SubtitleSource& subtitle);

// Every subtitle an add-on sent, in the order the person sees: the ticked
// languages first (English first while it is ticked, then the others in
// list order), then the other known languages in list order, then those
// with a label nobody can read; an add-on's own order within a language.
// The first one is marked `select` only when its language is ticked:
// English, or with English off, the first ticked language there is.
QList<SubtitleSource> order(const QList<SubtitleSource>& subtitles, const QStringList& ticked);

} // namespace cj::subtitleLanguages
