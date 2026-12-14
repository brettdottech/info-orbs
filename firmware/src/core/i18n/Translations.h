#ifndef TRANSLATIONS_H
#define TRANSLATIONS_H

#include "I18n.h"

// THIS FILE IS ONLY FOR GENERAL TRANSLATIONS
// Widget translations should be placed in a separate .h/.cpp in the Widget directory

// All translation variables should start with "t_"

extern Translation t_welcome;
extern Translation t_infoOrbs;
extern Translation t_version;
extern Translation t_loadingData;
extern Translation t_error;
extern Translation t_invalid;
extern Translation t_enableWidget;
extern Translation t_timezoneLoc;
extern Translation t_language;
extern Translation t_widgetAutoCycle;
extern Translation t_widgetCycleDelay;
extern Translation t_ntpServer;
extern Translation t_deviceHostname;
extern Translation t_rebootHistory;
extern Translation t_portalAuth;
extern Translation t_portalUser;
extern Translation t_portalPass;
extern Translation t_portalApiKey;
extern Translation t_bootMode;
extern TranslationMulti<2> t_bootModes;
extern Translation t_bootDuration;
extern Translation t_bootShowStatus;
extern Translation t_welcomeText;
extern Translation t_orbRotation;
extern TranslationMulti<4> t_orbRot;
extern Translation t_nightmode;
extern Translation t_nightSchedule;
extern TranslationMulti<2> t_nightSchedules;
extern Translation t_nightSunOffset;
extern Translation t_nightLat;
extern Translation t_nightLon;
extern Translation t_nightPauseCycle;
extern Translation t_tftBrightness;
extern Translation t_dimStartHour;
extern Translation t_dimEndHour;
extern Translation t_dimBrightness;
extern Translation t_high;
extern Translation t_low;
extern Translation t_highShort;
extern Translation t_lowShort;
extern Translation t_temperatureUnit;
extern TranslationMulti<2> t_temperatureUnits;
extern Translation t_screenMode;
extern TranslationMulti<2> t_screenModes;
extern TranslationMulti<12> t_months;
extern TranslationMulti<7> t_weekdays;
extern Translation t_dayMonthFormat;
extern Translation t_startupWidget;
extern Translation t_nightWidget;
extern Translation t_nightWidgetNone;

#endif // TRANSLATIONS_H
