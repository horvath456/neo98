// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "windows_runtime_data.h"
#include <vector>
struct MultimediaMessage { unsigned id; const char *text; };
inline std::vector<MultimediaMessage> OriginalMultimediaMessages;
struct LocaleData { unsigned locale; const char *values[105]; };
inline std::vector<LocaleData> OriginalLocaleData;
// Every locale LOCALE.NLS has a record of, also one whose code page has no
// table among the files of Windows (OriginalLocaleData leaves those out).
inline std::vector<unsigned> OriginalLocaleIds;
// KERNEL32's names of the languages (its string table from 1024 up) and of
// the countries (its RCDATA resources), both by language identifier, as the
// installation has them: GetLocaleInfoA answers them for LOCALE_SLANGUAGE
// and LOCALE_SCOUNTRY, VerLanguageNameA the first.
struct KernelName { unsigned id; const char *text; };
inline std::vector<KernelName> OriginalLanguageNames, OriginalCountryNames;
// And the names of the code pages, by their numbers (KERNEL32's resources of
// the type CODEPAGE; Windows 95 has none).
inline std::vector<KernelName> OriginalCodePageNames;
// LOCALE_FONTSIGNATURE of every record of LOCALE.NLS, whatever its code
// page: the LOCALESIGNATURE at the offset in header word 71.
struct LocaleSignature { unsigned locale; unsigned signature[8]; };
inline std::vector<LocaleSignature> OriginalLocaleSignatures;
struct Calendar { unsigned id; const char *maximum; };
inline std::vector<Calendar> OriginalCalendars;
struct CalendarEra { unsigned calendar, year, month, day; const char *name; };
inline std::vector<CalendarEra> OriginalCalendarEras;
struct LocaleCalendar { unsigned locale, standard, alternate; };
inline std::vector<LocaleCalendar> OriginalLocaleCalendars;
// The lists EnumTimeFormats, EnumDateFormats and EnumCalendarInfo walk, in
// the order of the locale record: times, short dates, year-months, long dates.
struct LocaleFormats { unsigned locale; unsigned counts[4]; const char *values[4][12]; };
inline std::vector<LocaleFormats> OriginalLocaleFormats;
inline unsigned short OriginalCType[257]{}, OriginalSystemCType[257]{}, OriginalSystemWideType[257]{};
inline unsigned char OriginalUpper[256]{}, OriginalLower[256]{};
inline const char *OriginalCTime[43]{};
// Locale selectors describe the binary interface, not localized contents.
inline constexpr unsigned OriginalLocaleTypes[] = {1,3,4,5,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,89,90,4097,4098,4099,4100,4101,4102,4103,4104,4105,4106,4107,4108,4109,4110,4111,4112,4113,4114};

template<class Visit> void VisitWindowsRuntimeLocale(Visit visit)
{
    visit("OriginalMultimediaMessages", &OriginalMultimediaMessages, sizeof OriginalMultimediaMessages);
    visit("OriginalLocaleData", &OriginalLocaleData, sizeof OriginalLocaleData);
    visit("OriginalCalendars", &OriginalCalendars, sizeof OriginalCalendars);
    visit("OriginalCalendarEras", &OriginalCalendarEras, sizeof OriginalCalendarEras);
    visit("OriginalLocaleCalendars", &OriginalLocaleCalendars, sizeof OriginalLocaleCalendars);
    visit("OriginalLocaleFormats", &OriginalLocaleFormats, sizeof OriginalLocaleFormats);
    visit("OriginalCType", &OriginalCType, sizeof OriginalCType);
    visit("OriginalSystemCType", &OriginalSystemCType, sizeof OriginalSystemCType);
    visit("OriginalSystemWideType", &OriginalSystemWideType, sizeof OriginalSystemWideType);
    visit("OriginalUpper", &OriginalUpper, sizeof OriginalUpper);
    visit("OriginalLower", &OriginalLower, sizeof OriginalLower);
    visit("OriginalCTime", &OriginalCTime, sizeof OriginalCTime);
}
