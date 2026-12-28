#pragma once
// Subtitles for a Cast device, whose player reads WebVTT only: SubRip (.srt)
// and SubStation (.ass, .ssa) become WebVTT; WebVTT passes as it is. Text
// that is not UTF-8 is read as Windows-1252 (Latin-1 when that codec is
// missing), the usual encoding of old subtitle files.

#include <QByteArray>

namespace cj::cast {

QByteArray toWebVtt(const QByteArray& subtitle);

} // namespace cj::cast
