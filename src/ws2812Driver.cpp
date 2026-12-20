#include "ws2812Driver.h"
#include <NeoPixelBus.h>

// DMA method: fixed to GPIO3 (RX0)
static NeoPixelBus<NeoGrbFeature, NeoEsp8266Dma800KbpsMethod>* g_strip = nullptr;

// Convert HSV with hue in [0..1535] (6*256) to RGB (0..255), integer only.
// This matches the common 6-sector HSV model.
static inline void hsv1536_to_rgb(uint16 hue, uint8 sat, uint8 val,
                                 uint8& r, uint8& g, uint8& b)
{
    if (sat == 0) { r = g = b = val; return; }

    // sector 0..5, frac 0..255
    uint8 sector = (uint8)(hue >> 8);      // 0..5
    uint8 frac   = (uint8)(hue & 0xFF);    // 0..255

    // p = v*(255-s)/255
    uint16 p = (uint16)val * (uint16)(255 - sat) / 255;

    // q = v*(255 - s*frac/255)/255
    uint16 t1 = (uint16)sat * (uint16)frac / 255;
    uint16 q  = (uint16)val * (uint16)(255 - t1) / 255;

    // t = v*(255 - s*(255-frac)/255)/255
    uint16 t2 = (uint16)sat * (uint16)(255 - frac) / 255;
    uint16 t  = (uint16)val * (uint16)(255 - t2) / 255;

    switch (sector) {
        default:
        case 0: r = val; g = (uint8)t; b = (uint8)p; break; // R -> Y
        case 1: r = (uint8)q; g = val; b = (uint8)p; break; // Y -> G
        case 2: r = (uint8)p; g = val; b = (uint8)t; break; // G -> C
        case 3: r = (uint8)p; g = (uint8)q; b = val; break; // C -> B
        case 4: r = (uint8)t; g = (uint8)p; b = val; break; // B -> M
        case 5: r = val; g = (uint8)p; b = (uint8)q; break; // M -> R
    }
}

WS2812Driver::WS2812Driver(uint8, uint8, uint16 ledsCount)
{
    N = ledsCount;

    // Allocate packed GRB buffer
    a = (uint8*)malloc((size_t)N * 3);
    if (a) memset(a, 0, (size_t)N * 3);

    // Create DMA strip once (global)
    if (!g_strip) {
        g_strip = new NeoPixelBus<NeoGrbFeature, NeoEsp8266Dma800KbpsMethod>(N);
        g_strip->Begin();
        g_strip->Show();
    }
}

void WS2812Driver::updBuffer(uint8 i, uint16 hue, uint8 saturation, uint8 value)
{
    if (!a) return;
    if (i >= N) return;

    uint8 r, g, b;
    hsv1536_to_rgb(hue, saturation, value, r, g, b);

    // Store as GRB (WS2812 expects GRB)
    const uint16 idx = (uint16)i * 3;
    a[idx + 0] = g;
    a[idx + 1] = r;
    a[idx + 2] = b;
}

uint8* WS2812Driver::accessBuffer()
{
    return a;
}

void WS2812Driver::refreshLeds()
{
    if (!a || !g_strip) return;

    for (uint16 i = 0; i < N; i++) {
        const uint16 idx = i * 3;
        const uint8 g = a[idx + 0];
        const uint8 r = a[idx + 1];
        const uint8 b = a[idx + 2];
        g_strip->SetPixelColor(i, RgbColor(r, g, b));
    }
    g_strip->Show();
}
