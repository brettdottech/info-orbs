#include "StockTranslations.h"

// Languages are defined in I18n.h:
// EN, DE, FR

// All translation variables for StockWidget should start with "t_stock"

constexpr Translation t_stockList = {
    "Tracked Symbols", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_stockChangeFormat = {
    "Show percent or price change", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr TranslationMulti<2> t_stockChangeFormats = {
    {
        "Percent", // EN
        nullptr, // DE
        nullptr, // FR
    },
    {
        "Price", // EN
        nullptr, // DE
        nullptr, // FR
    }};

constexpr Translation t_stock52week = {
    "52 Week:", // EN
    nullptr, // DE
    nullptr, // FR
};

constexpr Translation t_stockAutoPaginate = {
    "Auto-paginate stock pages", // EN
    "Aktienseiten automatisch wechseln", // DE
    "Pagination automatique des actions", // FR
};

constexpr Translation t_stockSwitchInterval = {
    "Page display duration (seconds)", // EN
    "Anzeigedauer pro Seite (Sekunden)", // DE
    "Duree d'affichage par page (secondes)", // FR
};

constexpr Translation t_stockRefreshInterval = {
    "Quote refresh interval (minutes)", // EN
    "Kurs-Aktualisierung (Minuten)", // DE
    "Intervalle d'actualisation (minutes)", // FR
};
