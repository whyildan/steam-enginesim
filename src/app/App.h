#pragma once

namespace steam {

// Window + Dear ImGui main loop; owns the Simulator and the audio device.
class App {
public:
    int run(bool demo = false, const char* preset = "loco");
};

} // namespace steam
