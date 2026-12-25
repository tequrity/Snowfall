// Entry points of the versioned effect implementation (libsnowfall-effect-<version>.so),
// loaded by the small loader plugin (loader.cpp) each time KWin creates the effect.
#include "snowfalleffect.h"

#include <effect/effecthandler.h>

extern "C" {
Q_DECL_EXPORT KWin::Effect *snowfall_create_effect()
{
    return new Snowfall::SnowfallEffect();
}

Q_DECL_EXPORT const char *snowfall_effect_version()
{
    return SNOWFALL_VERSION;
}

Q_DECL_EXPORT int snowfall_effect_api_version()
{
    return KWIN_EFFECT_API_VERSION;
}
}
