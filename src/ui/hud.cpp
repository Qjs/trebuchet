#include "ui/hud.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "implot.h"

#include <math.h>
#include <stdio.h>

static const float MARGIN = 12.0f;
static const float MAP_SIZE = 200.0f;
static const ImVec2 GRAPH_SIZE(360.0f, 160.0f);
static const ImU32 COL_OUTLINE = IM_COL32(20, 20, 20, 255);
static const ImU32 COL_CASTLE = IM_COL32(220, 50, 40, 255);
static const ImU32 COL_TREB = IM_COL32(150, 95, 50, 255);
static const ImU32 COL_STONE = IM_COL32(255, 255, 255, 255);
static const ImU32 COL_TRAIL = IM_COL32(255, 215, 50, 220);
static const ImGuiWindowFlags OVERLAY_FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                              ImGuiWindowFlags_NoNav;

static int s_graph_mode = 0; /* 0: speed, 1: energy */

extern "C" {

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    return ImGui_ImplSDL3_InitForOpenGL(window, gl) && ImGui_ImplOpenGL3_Init(glsl_version);
}

void hud_shutdown(void) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImPlot::DestroyContext();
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
    const ImGuiWindowFlags flags = OVERLAY_FLAGS | ImGuiWindowFlags_NoInputs;
    ImGui::SetNextWindowPos(ImVec2(MARGIN, MARGIN));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("status", nullptr, flags)) {
        ImGui::Text("%s", match_state_name(m->state));
        if (m->cargo) {
            ImGui::Text("Cargo: %d/%d", m->cargo->count, m->cargo->capacity);
            if (m->cargo->count > 0) {
                char line[CARGO_MAX * 12 + 8];
                int n = 0;
                for (int i = 0; i < m->cargo->count && n < static_cast<int>(sizeof line); ++i) {
                    const bool sel = i == m->cargo->selected;
                    n += snprintf(line + n, sizeof line - static_cast<size_t>(n), i ? " %s%.0f%s" : "%s%.0f%s",
                                  sel ? "[" : "", static_cast<double>(m->cargo->mass[i]), sel ? "]" : "");
                }
                ImGui::Text("%s kg", line);
            }
        }
        ImGui::Text("Castle: %.0f m", static_cast<double>(m->distance_m));
        ImGui::Text("Island seed: %u", m->seed);
        if (m->state == MATCH_AIMING || m->state == MATCH_FIRING) {
            ImGui::Separator();
            if (m->state != MATCH_AIMING) {
                /* no stone readout while firing */
            } else if (m->selected_mass > 0.0f) {
                const double v = static_cast<double>(m->predicted_speed);
                const double ke = 0.5 * static_cast<double>(m->selected_mass) * v * v / 1000.0;
                ImGui::Text("Stone: %.0f kg   v0 %.0f m/s   KE %.0f kJ", static_cast<double>(m->selected_mass), v, ke);
                if (m->cargo && m->cargo->count > 1) {
                    ImGui::TextDisabled("Q: next stone");
                }
            } else if (m->cargo && m->cargo->count == 0) {
                ImGui::TextDisabled("No stones: drive and collect (E)");
            }
            ImGui::Text("Elevation: %.0f deg (W/S)", static_cast<double>(m->elevation_deg));
            const char *bar = m->state == MATCH_FIRING ? "Firing"
                              : m->charging              ? "Power"
                              : m->legs_planted          ? "Hold Space"
                                                         : "Bracing...";
            ImGui::ProgressBar(m->power, ImVec2(180.0f, 0.0f), bar);
        } else if (m->state == MATCH_DRIVING) {
            ImGui::TextDisabled("WASD drive, X brace");
        }
        if (m->state == MATCH_DRIVING || m->state == MATCH_AIMING) {
            ImGui::TextDisabled("R: restart island");
        }
    }
    ImGui::End();
}

static void label_at(ImDrawList *dl, ImVec2 center, const char *text, ImU32 col) {
    const ImVec2 sz = ImGui::CalcTextSize(text);
    const ImVec2 pad(4.0f, 2.0f);
    const ImVec2 a = center - sz * 0.5f - pad;
    dl->AddRectFilled(a, center + sz * 0.5f + pad, IM_COL32(0, 0, 0, 160), 4.0f);
    dl->AddText(center - sz * 0.5f, col, text);
}

static void stone_labels(const HudModel *m) {
    if (!m->scatter || !m->view_proj || (m->state != MATCH_DRIVING && m->state != MATCH_AIMING)) {
        return;
    }
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float *vp = m->view_proj;
    for (int i = 0; i < m->scatter->stone_count; ++i) {
        const ScatterStone &st = m->scatter->stones[i];
        const float dx = st.pos.x - m->treb_pos.x;
        const float dz = st.pos.z - m->treb_pos.z;
        if (dx * dx + dz * dz > m->pickup_radius * m->pickup_radius) {
            continue;
        }
        const float x = st.pos.x;
        const float y = st.pos.y + 1.2f;
        const float z = st.pos.z;
        const float w = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
        if (w <= 0.0f) {
            continue;
        }
        const float nx = (vp[0] * x + vp[4] * y + vp[8] * z + vp[12]) / w;
        const float ny = (vp[1] * x + vp[5] * y + vp[9] * z + vp[13]) / w;
        const ImVec2 pt((nx * 0.5f + 0.5f) * disp.x, (1.0f - (ny * 0.5f + 0.5f)) * disp.y);
        const bool nearest = i == m->nearest_stone;
        char buf[48];
        snprintf(buf, sizeof buf, "%.0f kg", static_cast<double>(st.mass));
        label_at(dl, pt, buf, nearest ? IM_COL32(255, 220, 60, 255) : IM_COL32(255, 255, 255, 255));
        if (nearest && m->cargo) {
            if (cargo_is_full(m->cargo)) {
                snprintf(buf, sizeof buf, "Cargo full %d/%d", m->cargo->count, m->cargo->capacity);
            } else {
                snprintf(buf, sizeof buf, "E: pick up");
            }
            label_at(dl, pt - ImVec2(0.0f, ImGui::GetTextLineHeight() + 8.0f), buf, IM_COL32(255, 255, 255, 255));
        }
    }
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

static ImVec2 map_point(const HudModel *m, ImVec2 origin, float x, float z) {
    float u = 0.0f;
    float v = 0.0f;
    island_map_uv(m->island, x, z, &u, &v);
    return origin + ImVec2(u, v) * MAP_SIZE;
}

static void minimap_window(const HudModel *m) {
    if (!m->island || m->minimap_tex == 0) {
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - MARGIN, MARGIN), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("minimap", nullptr, OVERLAY_FLAGS | ImGuiWindowFlags_NoInputs)) {
        ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(m->minimap_tex)), ImVec2(MAP_SIZE, MAP_SIZE));
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(o, o + ImVec2(MAP_SIZE, MAP_SIZE), true);

        const ShotLog *s = m->shot;
        for (int i = 1; s && i < s->count; ++i) {
            const b3Vec3 a = s->samples[i - 1].pos;
            const b3Vec3 b = s->samples[i].pos;
            dl->AddLine(map_point(m, o, a.x, a.z), map_point(m, o, b.x, b.z), COL_TRAIL, 1.5f);
        }

        for (int i = 0; m->scatter && i < m->scatter->stone_count; ++i) {
            const b3Vec3 sp = m->scatter->stones[i].pos;
            dl->AddCircleFilled(map_point(m, o, sp.x, sp.z), 2.5f, IM_COL32(200, 200, 200, 255));
        }

        ImVec2 c = map_point(m, o, m->castle_pos.x, m->castle_pos.z);
        dl->AddRectFilled(c - ImVec2(4.0f, 4.0f), c + ImVec2(4.0f, 4.0f), COL_CASTLE);
        dl->AddRect(c - ImVec2(4.0f, 4.0f), c + ImVec2(4.0f, 4.0f), COL_OUTLINE);

        /* Map u follows +x and v follows +z, so the world forward (sin yaw, cos yaw) maps directly. */
        ImVec2 p = map_point(m, o, m->treb_pos.x, m->treb_pos.z);
        ImVec2 fwd(sinf(m->treb_yaw), cosf(m->treb_yaw));
        ImVec2 side(-fwd.y, fwd.x);
        ImVec2 tip = p + fwd * 10.0f;
        ImVec2 left = p - fwd * 5.0f + side * 4.0f;
        ImVec2 right = p - fwd * 5.0f - side * 4.0f;
        dl->AddTriangleFilled(tip, left, right, COL_TREB);
        dl->AddTriangle(tip, left, right, COL_OUTLINE);

        if (m->stone_in_flight) {
            dl->AddCircleFilled(map_point(m, o, m->stone_pos.x, m->stone_pos.z), 3.0f, COL_STONE);
        }
        dl->PopClipRect();
    }
    ImGui::End();
}

static ImPlotPoint kinetic_kj(int i, void *log) {
    const ShotSample &s = static_cast<const ShotLog *>(log)->samples[i];
    return ImPlotPoint(s.t, s.kinetic * 1e-3f);
}

static ImPlotPoint potential_kj(int i, void *log) {
    const ShotSample &s = static_cast<const ShotLog *>(log)->samples[i];
    return ImPlotPoint(s.t, s.potential * 1e-3f);
}

static ImPlotPoint total_kj(int i, void *log) {
    const ShotSample &s = static_cast<const ShotLog *>(log)->samples[i];
    return ImPlotPoint(s.t, s.total * 1e-3f);
}

static void shot_graph_window(const HudModel *m) {
    const ShotLog *s = m->shot;
    if (!s || s->count < 2) {
        return;
    }
    float peak = s->samples[0].pos.y;
    float max_total = s->samples[0].total;
    for (int i = 1; i < s->count; ++i) {
        peak = fmaxf(peak, s->samples[i].pos.y);
        max_total = fmaxf(max_total, s->samples[i].total);
    }
    ImGuiIO &io = ImGui::GetIO();
    float top = MAP_SIZE + MARGIN + 2.0f * ImGui::GetStyle().WindowPadding.y + 8.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - MARGIN, top), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("shot", nullptr, OVERLAY_FLAGS)) {
        ImGui::Text("%s  %.1f s   release %.0f m/s   peak %.0f m", s->recording ? "In flight" : "Last shot",
                    static_cast<double>(s->samples[s->count - 1].t), static_cast<double>(s->samples[0].speed),
                    static_cast<double>(peak));
        ImPlotSpec spec;
        spec.Stride = sizeof(ShotSample);
        const ImPlotAxisFlags fit = ImPlotAxisFlags_AutoFit;
        if (ImPlot::BeginPlot("##height", GRAPH_SIZE, ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
            ImPlot::SetupAxes("t (s)", "height (m)", fit, fit);
            ImPlot::PlotLine("height", &s->samples[0].t, &s->samples[0].pos.y, s->count, spec);
            ImPlot::EndPlot();
        }
        ImGui::RadioButton("Speed", &s_graph_mode, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Energy", &s_graph_mode, 1);
        void *log = const_cast<ShotLog *>(s); /* ImPlot getters take void*; they only read */
        if (s_graph_mode == 0) {
            if (ImPlot::BeginPlot("##speed", GRAPH_SIZE, ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) {
                ImPlot::SetupAxes("t (s)", "speed (m/s)", fit, fit);
                ImPlot::PlotLine("speed", &s->samples[0].t, &s->samples[0].speed, s->count, spec);
                ImPlot::EndPlot();
            }
        } else if (ImPlot::BeginPlot("##energy", GRAPH_SIZE, ImPlotFlags_NoMenus)) {
            /* From 0 with headroom: autofit would pin the flat in-flight total to the top edge. */
            ImPlot::SetupAxes("t (s)", "energy (kJ)", fit, 0);
            ImPlot::SetupAxisLimits(ImAxis_Y1, 0.0, 1.1e-3 * static_cast<double>(max_total), ImPlotCond_Always);
            ImPlot::SetupLegend(ImPlotLocation_NorthEast);
            ImPlot::PlotLineG("kinetic", kinetic_kj, log, s->count);
            ImPlot::PlotLineG("potential", potential_kj, log, s->count);
            ImPlot::PlotLineG("total", total_kj, log, s->count);
            ImPlot::EndPlot();
        }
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
        ImGui::SliderFloat("Stone density", &d->spec.stone_density, 500.0f, 8000.0f, "%.0f");
        ImGui::SliderInt("Cargo capacity", &d->spec.cargo_capacity, 1, CARGO_MAX);
        ImGui::SliderFloat("Pickup radius", &d->spec.pickup_radius, 2.0f, 15.0f);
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
        minimap_window(m);
        stone_labels(m);
        shot_graph_window(m);
        result_overlay(m);
    }
    debug_window(debug);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // extern "C"
