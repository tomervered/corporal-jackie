#pragma once

#include <QCoreApplication>

namespace cj {

// The words of the app's language for an English text (src/app/Languages.h),
// for classes that are not QObjects and have no tr() of their own. Answers
// the English text itself when there is no translation.
inline QString words(const char* english, int count = -1)
{
    return QCoreApplication::translate("CorporalJackie", english, nullptr, count);
}

// A season's name; season 0 holds the specials.
inline QString seasonName(int season)
{
    return season > 0 ? words("Season %1").arg(season) : words("Specials");
}

}
