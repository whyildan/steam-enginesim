#include "app/App.h"

#include "app/Ui.h"
#include "audio/AudioDevice.h"
#include "audio/Simulator.h"
#include "physics/EngineConfig.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cstdio>
#include <vector>

namespace steam {

namespace {
void glfwError(int code, const char* msg) { std::fprintf(stderr, "GLFW error %d: %s\n", code, msg); }

void applyStyle(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0.0f;
    st.FrameRounding = 4.0f;
    st.GrabRounding = 4.0f;
    st.ItemSpacing = ImVec2(8, 5);
    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.10f, 0.105f, 0.12f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.20f, 0.19f, 0.17f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.85f, 0.65f, 0.30f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f, 0.78f, 0.38f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.45f, 0.33f, 0.16f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.60f, 0.44f, 0.20f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.58f, 0.25f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(1.0f, 0.75f, 0.35f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.30f, 0.22f, 0.12f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.35f, 0.26f, 0.14f, 1.0f);
    c[ImGuiCol_PlotLines] = ImVec4(0.95f, 0.70f, 0.35f, 1.0f);
    st.ScaleAllSizes(scale);
}
} // namespace

int App::run(bool demo, const char* preset) {
    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(1680, 980, "Steam Engine Simulator", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window, &xs, &ys);
    applyStyle(xs);
    io.FontGlobalScale = xs;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    const EngineConfig cfg = Presets::byName(preset);
    Simulator sim(cfg, 48000.0f);
    AudioDevice audio;
    if (!audio.start(&sim)) std::fprintf(stderr, "Audio device could not be opened - running silent.\n");
    Ui ui(sim, audio, cfg, demo);

    double last = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        const float dt = static_cast<float>(now - last);
        last = now;

        if (!audio.running()) {
            // no audio device: advance the simulation from the UI thread instead
            static std::vector<float> scratch;
            const int frames = static_cast<int>(dt * sim.sampleRate());
            scratch.resize(static_cast<size_t>(frames) * 2);
            if (frames > 0) sim.process(scratch.data(), frames);
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ui.frame(dt);
        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    audio.stop();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

} // namespace steam
