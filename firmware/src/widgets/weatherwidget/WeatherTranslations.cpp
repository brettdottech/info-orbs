#include "WeatherTranslations.h"

// Languages are defined in I18n.h:
// EN, DE, FR

// All translation variables for WeatherWidget should start with "t_weather"

constexpr Translation t_weatherFeed = {
    "Weather Feed", // EN
    "Wetter-Feed", // DE
    "Source météo" // FR
};

constexpr TranslationMulti<3> t_weatherFeeds = {
    {"VisualCrossing"},
    {"OpenWeatherMap"},
    {"Tempest"}};

constexpr Translation t_weatherLocation = {
    "City/State for the weather", // EN
};

constexpr Translation t_tempestStationId = {
    "Tempest Station ID", // EN
};

constexpr Translation t_tempestStationName = {
    "Tempest Station Name", // EN
};

constexpr Translation t_openWeatherLat = {
    "OpenWeather Latitude", // EN
};

constexpr Translation t_openWeatherLong = {
    "OpenWeather Longitude", // EN
};

constexpr Translation t_openWeatherName = {
    "OpenWeather Location Name", // EN
};

constexpr Translation t_weatherAutoCycle = {
    "Auto-cycle 3-day view (Temps / Precip / Wind)", // EN
    "3-Tage-Ansicht automatisch wechseln", // DE
    "Rotation auto de la vue 3 jours" // FR
};

constexpr Translation t_weatherCycleSec = {
    "3-day view duration (seconds)", // EN
    "Anzeigedauer pro Ansicht (Sekunden)", // DE
    "Durée d'affichage par vue (secondes)" // FR
};
