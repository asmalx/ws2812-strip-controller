// C interface to the effect engine, for the Python emulator (ctypes).
// It is not part of the firmware build.
#include "animation.h"

extern "C"
{
    Animation *anim_new(uint8_t ledCount, uint32_t seed, uint32_t nowMs)
    {
        return new Animation(ledCount, seed, nowMs);
    }

    void anim_free(Animation *a) { delete a; }

    // Settings with the firmware rules (Settings::set*).
    // params: MAX_MODES * MAX_PARAMS values, mode by mode.
    static Settings makeSettings(int32_t speed, int32_t colorPeriodSec, int32_t modePeriodSec,
                                 int32_t modesMask, const int32_t *params)
    {
        Settings s;
        s.setSpeed(speed);
        s.setColorPeriod(colorPeriodSec);
        s.setModePeriod(modePeriodSec);
        s.setModesMask(modesMask);
        for (uint8_t m = 0; m < MODE_COUNT; m++)
            for (uint8_t i = 0; i < MAX_PARAMS; i++)
                s.setParam(m, i, params[m * MAX_PARAMS + i]);
        return s;
    }

    void anim_update(Animation *a, uint32_t nowMs, int32_t speed, int32_t colorPeriodSec,
                     int32_t modePeriodSec, int32_t modesMask, const int32_t *params)
    {
        a->update(nowMs, makeSettings(speed, colorPeriodSec, modePeriodSec, modesMask, params));
    }

    void anim_show(Animation *a, uint8_t mode) { a->show(mode); }

    // Clamp settings. out: speed, colour period, mode period, modes mask, then the params.
    void settings_clamp(int32_t speed, int32_t colorPeriodSec, int32_t modePeriodSec,
                        int32_t modesMask, const int32_t *params, int32_t *out)
    {
        const Settings s = makeSettings(speed, colorPeriodSec, modePeriodSec, modesMask, params);
        out[0] = s.speed;
        out[1] = s.colorPeriodSec;
        out[2] = s.modePeriodSec;
        out[3] = s.modesMask;
        for (uint8_t m = 0; m < MAX_MODES; m++)
            for (uint8_t i = 0; i < MAX_PARAMS; i++)
                out[4 + m * MAX_PARAMS + i] = s.params[m][i];
    }

    uint8_t max_modes() { return MAX_MODES; }
    uint8_t max_params() { return MAX_PARAMS; }

    // Setting i of mode m: returns its name (nullptr if none); out: min, max, default, decimals.
    const char *mode_param(uint8_t m, uint8_t i, int32_t *out)
    {
        if (m >= MODE_COUNT || i >= MAX_PARAMS || MODES[m].params[i].name == nullptr)
            return nullptr;
        const Param &p = MODES[m].params[i];
        out[0] = p.min;
        out[1] = p.max;
        out[2] = p.standard;
        out[3] = p.decimals;
        return p.name;
    }

    // rgb: ledCount * 3 bytes (R, G, B per LED).
    void anim_render(Animation *a, uint8_t *rgb)
    {
        Rgb colors[Animation::MAX_LEDS];
        a->render(colors);
        for (uint8_t i = 0; i < a->ledCount(); i++)
        {
            rgb[i * 3 + 0] = colors[i].r;
            rgb[i * 3 + 1] = colors[i].g;
            rgb[i * 3 + 2] = colors[i].b;
        }
    }

    uint8_t mode_count() { return MODE_COUNT; }
    const char *mode_name(uint8_t i) { return i < MODE_COUNT ? MODES[i].name : ""; }

    uint8_t anim_mode(const Animation *a) { return a->mode(); }
    uint16_t anim_hue(const Animation *a) { return a->hue(); }

    // Noise rows of the last render: ledCount values (0..4095) each.
    void anim_rows(const Animation *a, uint16_t *coarse, uint16_t *fine)
    {
        for (uint8_t i = 0; i < a->ledCount(); i++)
        {
            coarse[i] = a->coarseRow()[i];
            fine[i] = a->fineRow()[i];
        }
    }

    void hsv_to_rgb(uint16_t hue, uint8_t sat, uint8_t val, uint8_t *rgb)
    {
        const Rgb c = hsvToRgb(hue, sat, val);
        rgb[0] = c.r;
        rgb[1] = c.g;
        rgb[2] = c.b;
    }
}
