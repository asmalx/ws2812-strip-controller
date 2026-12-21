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

    void anim_update(Animation *a, uint32_t nowMs, uint8_t frameRateHz,
                     uint16_t colorPeriodSec, uint16_t modePeriodSec, uint8_t modesMask)
    {
        Settings s;
        s.setFrameRate(frameRateHz);
        s.setColorPeriod(colorPeriodSec);
        s.setModePeriod(modePeriodSec);
        s.setModesMask(modesMask);
        a->update(nowMs, s);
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
