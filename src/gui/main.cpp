// Fase 14 (scope ridotto) + "Arrangement view unificata" (post-Fase 14): la
// GUI reale sotto src/gui/, a differenza di tools/gui_debug (ad-hoc, fuori
// dall'architettura a fasi). Un'unica schermata, non più un tab bar: Piano
// Roll e Clip Editor non sono più tab separati, ma editor inline della vista
// Arrangement stessa (aperti selezionando un clip MIDI o audio sulla
// timeline) — vedi gui/arrangement/arrangement_view.hpp per il dettaglio.
//
// Un solo PlaybackEngine condiviso (ARCHITECTURE.md 20decies/20undecies):
// caricare il progetto sostituisce semplicemente quello che c'era prima,
// come aprire un nuovo documento in un editor single-document.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cstdio>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_view.hpp"
#include "gui/backend/playback_engine.hpp"

using daw::core::tempo::TempoMap;
using daw::gui::arrangement::ArrangementTrack;
using daw::gui::arrangement::ArrangementView;
using daw::gui::backend::PlaybackEngine;

int main() {
    if (glfwInit() == GLFW_FALSE) {
        std::fprintf(stderr, "glfwInit failed\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 860, "DAW 2026", nullptr, nullptr);
    if (window == nullptr) {
        std::fprintf(stderr, "glfwCreateWindow failed\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // The one shared motore for the whole app (post-Fase 14 — see
    // ARCHITECTURE.md 20undecies).
    PlaybackEngine playbackEngine;

    std::vector<ArrangementTrack> arrangementTracks;
    ArrangementView arrangementView;
    TempoMap projectTempoMap;  // the project's single shared tempo (see ArrangementView's own toolbar BPM control)

    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
        glfwPollEvents();
        // Once per frame: caches AudioEngine's latest published state so
        // every isPlaying()/playheadFrames() read below this point sees one
        // consistent snapshot (see PlaybackEngine::update()).
        playbackEngine.update();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("DAW 2026", nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);

        arrangementView.draw(arrangementTracks, playbackEngine, projectTempoMap);

        ImGui::End();

        int displayWidth = 0;
        int displayHeight = 0;
        glfwGetFramebufferSize(window, &displayWidth, &displayHeight);
        glViewport(0, 0, displayWidth, displayHeight);
        glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    playbackEngine.stop();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
