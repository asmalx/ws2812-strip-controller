#pragma once
#include <Arduino.h>

// Keep your legacy types if you want
using uint8  = uint8_t;
using uint16 = uint16_t;

class WS2812Driver
{
public:
    // Keep signature compatible; portLine/portPin are ignored on ESP8266 DMA.
    WS2812Driver(uint8 portLineIgnored, uint8 portPinIgnored, uint16 ledsCount);

    // hue: 0..1535 (6*256), sat:0..255, val:0..255
    void updBuffer(uint8 i, uint16 hue, uint8 saturation, uint8 value);

    // Access raw GRB byte buffer [N*3]
    uint8* accessBuffer();

    // Push buffer to LEDs
    void refreshLeds();

protected:
    uint16 N = 0;
    uint8* a = nullptr; // GRB packed
};
