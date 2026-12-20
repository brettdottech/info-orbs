#include "AmbientTranslations.h"

// Languages are defined in I18n.h:
// EN, DE, FR

// All translation variables for AmbientWidget should start with "t_ambient"

constexpr Translation t_ambientMode = {
    "Visualizer Mode", // EN
    "Visualisierungsmodus", // DE
    "Mode visuel" // FR
};

constexpr TranslationMulti<11> t_ambientModes = {
    {"Matrix Rain", "Matrix-Regen", "Pluie Matrix"},
    {"Fireplace Embers", "Kaminfunken", "Braises de cheminée"},
    {"Aurora Waves", "Polarlichter", "Aurores boréales"},
    {"Warp Starfield", "Warp-Sternenfeld", "Champ d'étoiles"},
    {"Breathing Rings", "Atemringe", "Anneaux respirants"},
    {"5-Orb Pong", "5-Orb Pong", "Pong 5 Orbes"},
    {"DVD Bounce", "DVD Bounce", "Logo DVD"},
    {"Solar Orrery", "Sonnen-Orrery", "Planétarium"},
    {"Radar Sweep", "Radar-Sweep", "Balayage radar"},
    {"Asteroid Field", "Asteroidenfeld", "Champ d'astéroïdes"},
    {"Auto-Cycle", "Auto-Wechsel", "Cycle auto"}};

constexpr Translation t_ambientBigFont = {
    "Matrix Big font (if checked)", // EN
};

constexpr Translation t_ambientTextColor = {
    "Matrix Text Color", // EN
};

constexpr Translation t_ambientHeadTextColor = {
    "Matrix Head Text Color", // EN
};

constexpr Translation t_ambientLineMin = {
    "Matrix Minimum line length", // EN
};

constexpr Translation t_ambientLineMax = {
    "Matrix Maximum line length", // EN
};

constexpr Translation t_ambientSpeedMin = {
    "Matrix Minimum line speed", // EN
};

constexpr Translation t_ambientSpeedMax = {
    "Matrix Maximum line speed", // EN
};

constexpr Translation t_ambientUpdateInterval = {
    "Matrix Screen Update Interval", // EN
};
