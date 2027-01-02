#ifndef OPXIUM_WEATHER_H
#define OPXIUM_WEATHER_H

#include "particles.h"

// Rain, snow, fog and wind over the whole screen, in every projection. Say how much there should be; it
// comes and goes by itself.
//
//   opx_weather_create(&weather);                     // once; opx_weather_destroy at the end
//   weather.rain = 0.7f;  weather.wind = vec2(60, 0);  weather.fog = 0.3f;
//   opx_weather_update(&weather, engine, dt);         // every frame
//   opx_weather_draw(&weather, engine);               // in draw, after the rest
//
// The sound and the colour of the light are yours: opx_sound_fade(rainLoop, weather.now.rain, 1) and
// opx_ambient (screen.h).

typedef struct {
    float rain, snow, fog;       // what there should be, 0 to 1
    Vec2  wind;                  // world units a second; the rain leans, snow and fog go with it
    float change;                // seconds from nothing to all; 0 is 4
    struct { float rain, snow, fog; Vec2 wind; } now;   // what there is
    float flash;                 // lightning: 1 at first, then it goes out

    OPXParticles     drops;
    OPXTextureHandle cloud;
    Vec2             drift[2];
    float            owedRain, owedSnow;
    uint32_t         seed;
} OPXWeather;

bool opx_weather_create(OPXWeather* w);
void opx_weather_destroy(OPXWeather* w);
// A flash of lightning. Softer for players who asked for no flashes (access.h).
void opx_weather_lightning(OPXWeather* w);
void opx_weather_update(OPXWeather* w, OpxiumEngine* engine, float dt);
void opx_weather_draw(OPXWeather* w, OpxiumEngine* engine);

#endif // OPXIUM_WEATHER_H
