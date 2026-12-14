#include "WidgetRegistry.h"
#include <ArduinoLog.h>

// Include widget headers, always wrap them in a check for WIDGET_DISABLED
// to avoid including them in the build if they are disabled
#include "clockwidget/ClockWidget.h"
#if INCLUDE_WEATHER != WIDGET_DISABLED
    #include "weatherwidget/WeatherWidget.h"
#endif
#if INCLUDE_STOCK != WIDGET_DISABLED
    #include "stockwidget/StockWidget.h"
#endif
#if INCLUDE_PARQET != WIDGET_DISABLED
    #include "parqetwidget/ParqetWidget.h"
#endif
#if INCLUDE_WEBDATA != WIDGET_DISABLED
    #if defined(WEB_DATA_WIDGET_URL) || defined(WEB_DATA_STOCK_WIDGET_URL)
        #include "webdatawidget/WebDataWidget.h"
    #endif
#endif
#if INCLUDE_MQTT != WIDGET_DISABLED
    #include "mqttwidget/MQTTWidget.h"
#endif
#if INCLUDE_5ZONE != WIDGET_DISABLED
    #include "5zonewidget/5ZoneWidget.h"
#endif
#if INCLUDE_AMBIENT != WIDGET_DISABLED
    #include "ambientwidget/AmbientWidget.h"
#endif
#if INCLUDE_TIMER != WIDGET_DISABLED
    #include "timerwidget/TimerWidget.h"
#endif

void registerWidgets(WidgetSet *widgetSet, ScreenManager *sm, ConfigManager *config) {
    // Register ClockWidget (can be disabled in Setup; kept as fallback if all widgets are disabled)
    ClockWidget *clockWidget = new ClockWidget(*sm, *config);
    widgetSet->add(clockWidget);

// Add other widgets based on compile-time flags, and only if they are not disabled
#if INCLUDE_WEATHER != WIDGET_DISABLED
    widgetSet->add(new WeatherWidget(*sm, *config));
#endif

#if INCLUDE_STOCK != WIDGET_DISABLED
    widgetSet->add(new StockWidget(*sm, *config));
#endif

#if INCLUDE_PARQET != WIDGET_DISABLED
    widgetSet->add(new ParqetWidget(*sm, *config));
#endif

#if INCLUDE_WEBDATA != WIDGET_DISABLED
    #ifdef WEB_DATA_WIDGET_URL
    widgetSet->add(new WebDataWidget(*sm, *config, WEB_DATA_WIDGET_URL));
    #endif
    #ifdef WEB_DATA_STOCK_WIDGET_URL
    widgetSet->add(new WebDataWidget(*sm, *config, WEB_DATA_STOCK_WIDGET_URL));
    #endif
#endif

#if INCLUDE_MQTT != WIDGET_DISABLED
    widgetSet->add(new MQTTWidget(*sm, *config));
#endif

#if INCLUDE_5ZONE != WIDGET_DISABLED
    widgetSet->add(new FiveZoneWidget(*sm, *config));
#endif

#if INCLUDE_AMBIENT != WIDGET_DISABLED
    widgetSet->add(new AmbientWidget(*sm, *config));
#endif

#if INCLUDE_TIMER != WIDGET_DISABLED
    widgetSet->add(new TimerWidget(*sm, *config));
#endif

    if (widgetSet->getCount() == 0) {
        Log.warningln("All widgets disabled; falling back to ClockWidget");
        clockWidget->setEnabled(true);
        widgetSet->add(clockWidget);
    }
}
