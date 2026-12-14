#include "AsteroidsVisualizer.h"
#include "AmbientCommon.h"
#include <cmath>

using namespace AmbientCommon;

void AsteroidsVisualizer::respawnRock(Rock &rk) {
    // Spawn along outer circular rim and drift across the orb
    float spawnA = randFloat(0.0f, 6.283185f);
    rk.x = kOrbCx + cosf(spawnA) * 116.0f;
    rk.y = kOrbCy + sinf(spawnA) * 116.0f;
    float aimA = spawnA + 3.14159f + randFloat(-0.75f, 0.75f);
    float spd = randFloat(1.6f, 3.6f);
    rk.vx = cosf(aimA) * spd;
    rk.vy = sinf(aimA) * spd;
    rk.r = static_cast<uint8_t>(3 + (esp_random() % 4U));
    rk.prevX = static_cast<int16_t>(rk.x);
    rk.prevY = static_cast<int16_t>(rk.y);
    rk.hasPrev = false;
}

void AsteroidsVisualizer::init() {
    for (int o = 0; o < NUM_SCREENS; o++) {
        for (int i = 0; i < ROCK_COUNT; i++) {
            respawnRock(m_rocks[o][i]);
            // Pre-advance so rocks start spread across the screen
            float steps = randFloat(0.0f, 36.0f);
            m_rocks[o][i].x += m_rocks[o][i].vx * steps;
            m_rocks[o][i].y += m_rocks[o][i].vy * steps;
        }
        for (int s = 0; s < BG_STAR_COUNT; s++) {
            int16_t sx = 0, sy = 0;
            for (int tries = 0; tries < 8; tries++) {
                float a = randFloat(0.0f, 6.283185f);
                float d = randFloat(static_cast<float>(PLANET_R + 10), 108.0f);
                sx = kOrbCx + static_cast<int16_t>(cosf(a) * d);
                sy = kOrbCy + static_cast<int16_t>(sinf(a) * d);
                break;
            }
            m_stars[o][s] = {sx, sy, randFloat(0.0f, 6.283185f)};
        }
    }
    m_orbCursor = 0;
}

void AsteroidsVisualizer::drawPlanet(ScreenManager &manager, int orb) {
    static constexpr float kPlanetHues[NUM_SCREENS] = {205.0f, 16.0f, 38.0f, 185.0f, 275.0f};
    float hue = kPlanetHues[orb % NUM_SCREENS];
    uint16_t dark = hsv565(manager, hue, 0.70f, 0.35f);
    uint16_t mid = hsv565(manager, hue, 0.65f, 0.72f);
    uint16_t lit = hsv565(manager, hue, 0.35f, 0.95f);

    manager.fillCircle(kOrbCx, kOrbCy, PLANET_R, dark);
    manager.fillCircle(kOrbCx - 4, kOrbCy - 4, PLANET_R - 4, mid);
    manager.fillCircle(kOrbCx - 9, kOrbCy - 9, PLANET_R / 2, lit);
    // Subtle equatorial band / ring accent on alternate orbs
    if (orb == 2 || orb == 4) {
        manager.drawCircle(kOrbCx, kOrbCy, PLANET_R + 4, hsv565(manager, hue + 15.0f, 0.45f, 0.65f));
    }
}

void AsteroidsVisualizer::draw(ScreenManager &manager, bool reset, int speedPreset) {
    if (reset) {
        manager.clearAllScreens();
        init();
        for (int o = 0; o < NUM_SCREENS; o++) {
            manager.selectScreen(o);
            drawPlanet(manager, o);
        }
    }

    const float speedMul = (speedPreset == 0) ? 0.55f : ((speedPreset == 2) ? 1.65f : 1.0f);
    m_twinklePhase += 0.16f * speedMul;

    const int o = m_orbCursor % NUM_SCREENS;
    m_orbCursor = (m_orbCursor + 1) % NUM_SCREENS;
    manager.selectScreen(o);

    // Twinkle background stars (all positioned outside the planet disk)
    for (int s = 0; s < BG_STAR_COUNT; s++) {
        const BgStar &st = m_stars[o][s];
        uint8_t br = static_cast<uint8_t>(95.0f + 135.0f * (0.5f + 0.5f * sinf(m_twinklePhase + st.phase)));
        manager.fillRect(st.x, st.y, 2, 2, manager.color565(br, br, min<int>(255, br + 25)));
    }

    bool touchedPlanet = false;
    const int32_t planetGuardR = PLANET_R + 8;

    for (int i = 0; i < ROCK_COUNT; i++) {
        Rock &rk = m_rocks[o][i];
        if (rk.hasPrev) {
            int32_t pdx = rk.prevX - kOrbCx;
            int32_t pdy = rk.prevY - kOrbCy;
            int32_t eraseGuard = planetGuardR + rk.r + 2;
            manager.fillCircle(rk.prevX, rk.prevY, rk.r + 1, TFT_BLACK);
            if (pdx * pdx + pdy * pdy <= eraseGuard * eraseGuard) {
                touchedPlanet = true;
            }
        }

        rk.x += rk.vx * speedMul;
        rk.y += rk.vy * speedMul;

        int32_t dx = static_cast<int32_t>(rk.x) - kOrbCx;
        int32_t dy = static_cast<int32_t>(rk.y) - kOrbCy;
        if (dx * dx + dy * dy > 124 * 124) {
            respawnRock(rk);
            continue;
        }

        int16_t ix = static_cast<int16_t>(rk.x);
        int16_t iy = static_cast<int16_t>(rk.y);
        int32_t drawGuard = planetGuardR + rk.r;
        // Pass cleanly behind the planet rather than punching black squares into it
        if (dx * dx + dy * dy > drawGuard * drawGuard) {
            uint16_t bodyCol = manager.color565(145, 136, 128);
            uint16_t hiCol = manager.color565(205, 198, 188);
            manager.fillCircle(ix, iy, rk.r, bodyCol);
            if (rk.r >= 4) {
                manager.fillCircle(ix - 1, iy - 1, 1, hiCol);
            }
            rk.prevX = ix;
            rk.prevY = iy;
            rk.hasPrev = true;
        } else {
            rk.hasPrev = false;
        }
    }

    if (touchedPlanet) {
        drawPlanet(manager, o);
    }
}
