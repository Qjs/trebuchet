#include "ui/hud.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"

extern "C" {

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    return ImGui_ImplSDL3_InitForOpenGL(window, gl) && ImGui_ImplOpenGL3_Init(glsl_version);
}

void hud_shutdown(void) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void hud_process_event(const SDL_Event *e) {
    ImGui_ImplSDL3_ProcessEvent(e);
}

bool hud_wants_mouse(void) {
    return ImGui::GetIO().WantCaptureMouse;
}

bool hud_wants_keyboard(void) {
    return ImGui::GetIO().WantCaptureKeyboard;
}

static void status_window(const HudModel *m) {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("status", nullptr, flags)) {
        ImGui::Text("%s", match_state_name(m->state));
        ImGui::Text("Stones: %d", m->ammo);
        ImGui::Text("Castle: %.0f m", static_cast<double>(m->distance_m));
        ImGui::Text("Island seed: %u", m->seed);
        if (m->state == MATCH_AIMING || m->state == MATCH_FIRING) {
            ImGui::Separator();
            ImGui::Text("Elevation: %.0f deg (W/S)", static_cast<double>(m->elevation_deg));
            ImGui::ProgressBar(m->power, ImVec2(180.0f, 0.0f), m->state == MATCH_FIRING ? "Firing" : (m->charging ? "Power" : "Hold LMB"));
        } else if (m->state == MATCH_DRIVING) {
            ImGui::TextDisabled("WASD drive, Space brace");
        }
    }
    ImGui::End();
}

static void result_overlay(const HudModel *m) {
    if (m->state != MATCH_WON && m->state != MATCH_LOST) {
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.35f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.75f);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("result", nullptr, flags)) {
        if (m->state == MATCH_WON) {
            ImGui::Text("Castle destroyed!");
            ImGui::Text("Press R to sail to the next island");
        } else {
            ImGui::Text("%s", m->lose_reason == LOSE_SUNK ? "Your trebuchet sank." : "Out of stones.");
            ImGui::Text("Press R to retry this island");
        }
    }
    ImGui::End();
}

static void error_overlay(void) {
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.35f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.75f);
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::Begin("error", nullptr, flags)) {
        ImGui::Text("No playable island found.");
        ImGui::Text("Press R to try the next seed, or F1 to pick one.");
    }
    ImGui::End();
}

static void debug_window(HudDebug *d) {
    if (!d->show) {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(12.0f, 220.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Debug (F1)", &d->show)) {
        ImGui::SliderFloat("Time scale", &d->time_scale, 0.1f, 2.0f);
        ImGui::InputInt("Seed", &d->seed_input);
        if (ImGui::Button("Regenerate island")) {
            d->regenerate = true;
        }
        ImGui::SeparatorText("Trebuchet spec (next island)");
        ImGui::SliderFloat("Arm length", &d->spec.arm_length, 4.0f, 14.0f);
        ImGui::SliderFloat("Motor torque", &d->spec.motor_torque, 40000.0f, 400000.0f, "%.0f");
        ImGui::SliderFloat("Max arm speed", &d->spec.max_arm_speed, 2.0f, 12.0f);
        ImGui::SliderFloat("Stone radius", &d->spec.stone_radius, 0.1f, 0.6f);
        ImGui::SliderFloat("Stone density", &d->spec.stone_density, 500.0f, 8000.0f, "%.0f");
        ImGui::SliderInt("Ammo", &d->spec.ammo, 1, 30);
    }
    ImGui::End();
}

void hud_frame(const HudModel *m, HudDebug *debug) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (m->world_error) {
        error_overlay();
    } else {
        status_window(m);
        result_overlay(m);
    }
    debug_window(debug);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // extern "C"
