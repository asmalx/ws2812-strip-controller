// sand pile: TODO port from tools/emulator/ledemu/prototypes/.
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
extern const Mode SAND_PILE = {"sand pile", render, {}};
