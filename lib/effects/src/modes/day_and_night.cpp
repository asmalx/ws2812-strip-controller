// day and night: TODO port from tools/emulator/ledemu/prototypes/.
#include "kit.h"

namespace
{
void render(const Frame &f, Rgb *out)
{
    (void)f;
    (void)out;
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode DAY_AND_NIGHT = {"day and night", render, {}};
