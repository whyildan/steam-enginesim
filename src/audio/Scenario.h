#pragma once
// Scripted control timelines for headless rendering (--render) and demos.

#include "core/Controls.h"
#include "physics/EngineConfig.h"

namespace steam {

// Returns the operator controls at time t [s] for a demo run of the engine type.
ControlState scenarioControls(EngineType type, double t);

} // namespace steam
