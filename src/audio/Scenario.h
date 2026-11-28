#pragma once
// Scripted control timeline for headless rendering (--render) and the demo.

#include "core/Controls.h"
#include "physics/EngineConfig.h"

namespace steam {

// Operator controls at time t [s]: raise speed, close the breaker, take on
// load in steps, start a motor, overload until the protection trips, then
// recover with less load.
ControlState scenarioControls(const EngineConfig& cfg, double t);
constexpr double kScenarioLength = 100.0;

} // namespace steam
