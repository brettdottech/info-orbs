#include "Translations.h"

// Languages are defined in I18n.h:
// EN, DE, FR

// THIS FILE IS ONLY FOR GENERAL TRANSLATIONS
// Widget translations should be placed in a separate .h/.cpp in the Widget directory

// All translation variables should start with "t_"

constexpr Translation t_welcome = {
    "Welcome", // EN
    "Willkommen", // DE
    "Bienvenue" // FR
};

constexpr Translation t_infoOrbs = {
    "InfoOrbs", // EN
    "InfoOrbs", // DE
    "InfoOrbs" // FR
};

constexpr Translation t_version = {
    "Version", // EN
    "Version", // DE
    "Version" // FR
};

constexpr Translation t_loadingData = {
    "Loading data:", // EN
    "Lade Daten:", // DE
    "Chargement:" // FR
};

constexpr Translation t_error = {
    "Error:", // EN
    "Fehler:", // DE
    "Erreur:" // FR
};

constexpr Translation t_invalid = {
    "Invalid:", // EN
    "Ungültig:", // DE
    "Invalide:" // FR
};

constexpr Translation t_enableWidget = {
    "Enable Widget", // EN
    "Widget aktivieren", // DE
    "Activer le widget" // FR
};

constexpr Translation t_timezoneLoc = {
    "Timezone, use one from <a href='https://timezonedb.com/time-zones' target='blank'>this list</a>", // EN
    "Zeitzone, verwenden Sie eine aus <a href='https://timezonedb.com/time-zones' target='blank'>dieser Liste</a>", // DE
    "Fuseau horaire, utilisez-en un de <a href='https://timezonedb.com/time-zones' target='blank'>cette liste</a>" // FR
};

constexpr Translation t_language = {
    "Language", // EN
    "Sprache", // DE
    "Langue" // FR
};

constexpr Translation t_widgetAutoCycle = {
    "Auto-cycle widgets", // EN
    "Widgets automatisch wechseln", // DE
    "Rotation automatique des widgets" // FR
};

constexpr Translation t_widgetCycleDelay = {
    "Widget display duration (seconds)", // EN
    "Anzeigedauer pro Widget (Sekunden)", // DE
    "Durée d'affichage par widget (secondes)" // FR
};

constexpr Translation t_ntpServer = {
    "NTP server", // EN
    "NTP-Server", // DE
    "Serveur NTP" // FR
};

constexpr Translation t_deviceHostname = {
    "Hostname", // EN
    "Hostname", // DE
    "Nom d'hôte" // FR
};

constexpr Translation t_rebootHistory = {
    "Record Reboot & Crash History", // EN
    "Neustart- & Absturzverlauf aufzeichnen", // DE
    "Enregistrer l'historique des redémarrages" // FR
};

constexpr Translation t_portalAuth = {
    "Require WebPortal Password", // EN
    "WebPortal-Passwort erforderlich", // DE
    "Exiger un mot de passe WebPortal" // FR
};

constexpr Translation t_portalUser = {
    "WebPortal Username", // EN
    "WebPortal-Benutzername", // DE
    "Nom d'utilisateur WebPortal" // FR
};

constexpr Translation t_portalPass = {
    "WebPortal Password", // EN
    "WebPortal-Passwort", // DE
    "Mot de passe WebPortal" // FR
};

constexpr Translation t_portalApiKey = {
    "Automation API Key (X-API-Key header)", // EN
    "Automatisierungs-API-Schlüssel (X-API-Key)", // DE
    "Clé API d'automatisation (en-tête X-API-Key)" // FR
};

constexpr Translation t_bootMode = {
    "Boot Screen Mode", // EN
    "Startbildschirm-Modus", // DE
    "Mode d'écran de démarrage" // FR
};

constexpr TranslationMulti<2> t_bootModes = {
    {
        "Default", // EN
        "Standard", // DE
        "Par défaut" // FR
    },
    {
        "Custom (per-orb text / images)", // EN
        "Benutzerdefiniert (Text / Bilder pro Orb)", // DE
        "Personnalisé (texte / images par orbe)" // FR
    }};

constexpr Translation t_bootDuration = {
    "Minimum Display Duration [0-30 seconds]", // EN
    "Mindestanzeigedauer [0-30 Sekunden]", // DE
    "Durée minimale d'affichage [0-30 secondes]" // FR
};

constexpr Translation t_bootShowStatus = {
    "Show WiFi & loading status on Orbs 4–5", // EN
    "WLAN- & Ladestatus auf Orbs 4–5 anzeigen", // DE
    "Afficher l'état WiFi et chargement sur les orbes 4–5" // FR
};

constexpr Translation t_welcomeText = {
    "Per-Orb Welcome Text", // EN
    "Begrüßungstext pro Orb", // DE
    "Texte d'accueil par orbe" // FR
};

constexpr Translation t_orbRotation = {
    "Orb rotation", // EN
    "Orb-Drehung", // DE
    "Rotation des Orbes" // FR
};

constexpr TranslationMulti<4> t_orbRot = {
    {
        "No rotation", // EN
        "Keine Drehung", // DE
        "Pas de rotation" // FR
    },
    {
        "Rotate 90°", // EN
        "90° gedreht", // DE
        "Tourné de 90°" // FR
    },
    {
        "Rotate 180°", // EN
        "180° gedreht", // DE
        "Tourné de 180°" // FR
    },
    {
        "Rotate 270°", // EN
        "270° gedreht", // DE
        "Tourné de 270°" // FR
    }};

constexpr Translation t_nightmode = {
    "Enable Nighttime mode", // EN
    "Nachtmodus aktivieren", // DE
    "Activer le mode nuit" // FR
};

constexpr Translation t_nightPauseCycle = {
    "Pause Widget Cycle in Night Mode", // EN
    "Widget-Wechsel im Nachtmodus pausieren", // DE
    "Mettre en pause le cycle en mode nuit" // FR
};

constexpr Translation t_nightSchedule = {
    "Night Mode Schedule", // EN
    "Nachtmodus-Zeitplan", // DE
    "Horaire du mode nuit" // FR
};

constexpr TranslationMulti<2> t_nightSchedules = {
    {"Fixed Hours", "Feste Uhrzeiten", "Heures fixes"},
    {"Sunrise / Sunset", "Sonnenauf-/untergang", "Lever / Coucher du soleil"}};

constexpr Translation t_nightSunOffset = {
    "Sun Offset [min, -120..120]", // EN
    "Sonnen-Versatz [Min, -120..120]", // DE
    "Décalage solaire [min, -120..120]" // FR
};

constexpr Translation t_nightLat = {
    "Latitude (offline sun)", // EN
    "Breitengrad (Offline-Sonne)", // DE
    "Latitude (soleil hors ligne)" // FR
};

constexpr Translation t_nightLon = {
    "Longitude (offline sun)", // EN
    "Längengrad (Offline-Sonne)", // DE
    "Longitude (soleil hors ligne)" // FR
};

constexpr Translation t_tftBrightness = {
    "TFT Brightness [0-255]", // EN
    "TFT-Helligkeit [0-255]", // DE
    "Luminosité TFT [0-255]" // FR
};

constexpr Translation t_dimStartHour = {
    "Nighttime Start [24h format]", // EN
    "Nachtmodus Start [24h-Format]", // DE
    "Début de la nuit [format 24h]" // FR
};

constexpr Translation t_dimEndHour = {
    "Nighttime End [24h format]", // EN
    "Nachtmodus Ende [24h-Format]", // DE
    "Fin de la nuit [format 24h]" // FR
};

constexpr Translation t_dimBrightness = {
    "Nighttime Brightness [0-255]", // EN
    "Nachtmodus Helligkeit [0-255]", // DE
    "Luminosité nocturne [0-255]" // FR
};

constexpr Translation t_high = {
    "High", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_low = {
    "Low", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_highShort = {
    "H", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_lowShort = {
    "L", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_temperatureUnit = {
    "Temperature Unit", // EN
};

constexpr TranslationMulti<2> t_temperatureUnits = {
    {
        "Celsius", // EN
    },
    {
        "Fahrenheit", // EN
    }};

constexpr Translation t_screenMode = {
    "Screen Mode", // EN
};

constexpr TranslationMulti<2> t_screenModes = {
    {
        "Light", // EN
    },
    {
        "Dark", // EN
    }};

constexpr TranslationMulti<12> t_months = {
    {
        "January", // EN
        "Januar", // DE
        "Janvier", // FR
    },
    {
        "February", // EN
        "Februar", // DE
        "Février", // FR
    },
    {
        "March", // EN
        "März", // DE
        "Mars", // FR
    },
    {
        "April", // EN
        "April", // DE
        "Avril", // FR
    },
    {
        "May", // EN
        "Mai", // DE
        "Mai", // FR
    },
    {
        "June", // EN
        "Juni", // DE
        "Juin", // FR
    },
    {
        "July", // EN
        "Juli", // DE
        "Juillet", // FR
    },
    {
        "August", // EN
        "August", // DE
        "Août", // FR
    },
    {
        "September", // EN
        "September", // DE
        "Septembre", // FR
    },
    {
        "October", // EN
        "Oktober", // DE
        "Octobre", // FR
    },
    {
        "November", // EN
        "November", // DE
        "Novembre", // FR
    },
    {
        "December", // EN
        "Dezember", // DE
        "Décembre", // FR
    }};

constexpr TranslationMulti<7> t_weekdays = {
    {
        "Sunday", // EN
        "Sonntag", // DE
        "Dimanche", // FR
    },
    {
        "Monday", // EN
        "Montag", // DE
        "Lundi", // FR
    },
    {
        "Tuesday", // EN
        "Dienstag", // DE
        "Mardi", // FR
    },
    {
        "Wednesday", // EN
        "Mittwoch", // DE
        "Mercredi", // FR
    },
    {
        "Thursday", // EN
        "Donnerstag", // DE
        "Jeudi", // FR
    },
    {
        "Friday", // EN
        "Freitag", // DE
        "Vendredi", // FR
    },
    {
        "Saturday", // EN
        "Samstag", // DE
        "Samedi", // FR
    }};

constexpr Translation t_dayMonthFormat = {
    // in strftime format
    "%d %B", // EN
    "%d. %B", // DE
    "%d %B", // FR
};

constexpr Translation t_startupWidget = {
    "Startup widget", // EN
    "Start-Widget", // DE
    "Widget au demarrage", // FR
};

constexpr Translation t_nightWidget = {
    "Night mode widget", // EN
    "Nachtmodus-Widget", // DE
    "Widget mode nuit", // FR
};

constexpr Translation t_nightWidgetNone = {
    "None (keep current)", // EN
    "Keines (aktuelles behalten)", // DE
    "Aucun (garder actuel)", // FR
};