#include "ui/hud.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "implot.h"

#include <float.h>
#include <math.h>
#include <stdio.h>

static const float MARGIN = 12.0f;
static const float MAP_SIZE = 170.0f; /* at layout scale 1 */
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
static ImFont *s_bar_font = nullptr; /* scalable font for the bar; NULL falls back to the default */
static int s_prev_cargo = 0;
static float s_flash = 0.0f; /* seconds left on the newest-slot pickup flash */
static const float FLASH_SECONDS = 0.6f;

extern "C" {

bool hud_init(SDL_Window *window, SDL_GLContext gl, const char *glsl_version) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.Fonts->AddFontDefault();                    /* first font stays the ImGui default */
    s_bar_font = io.Fonts->AddFontDefaultVector(); /* scalable, for the bottom bar */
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
    ImGui::SetNextWindowPos(ImVec2(MARGIN, MARGIN));
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("status", nullptr, OVERLAY_FLAGS | ImGuiWindowFlags_NoInputs)) {
        ImGui::Text("%s  |  Castle %.0f m", match_state_name(m->state), static_cast<double>(m->distance_m));
        if (m->state == MATCH_DRIVING || m->state == MATCH_AIMING) {
            ImGui::SameLine();
            ImGui::TextDisabled("  R: restart");
        }
    }
    ImGui::End();
}

/* ---- Bottom HUD bar: cargo slots, heading tape, elevation dial, shot readout, minimap ---- */


static const ImU32 COL_BAR_BG = IM_COL32(14, 17, 22, 200);
static const ImU32 COL_BAR_EDGE = IM_COL32(200, 160, 80, 160);
static const ImU32 COL_TEXT = IM_COL32(235, 235, 235, 255);
static const ImU32 COL_DIM = IM_COL32(150, 150, 150, 255);
static const ImU32 COL_GOLD = IM_COL32(255, 200, 70, 255);
static const ImU32 COL_SOCKET = IM_COL32(40, 44, 50, 255);
static const ImU32 COL_SOCKET_RIM = IM_COL32(90, 95, 105, 255);

struct Bar {
    ImDrawList *dl;
    ImFont *font;
    float s;    /* layout scale */
    float f;    /* text size */
    ImVec2 lo;  /* top-left of the bar */
    ImVec2 hi;  /* bottom-right */
    float map;  /* minimap edge length */
};

/* Bar and minimap scale with the window: 1 at 800 px tall, narrowing for slim windows. */
static float layout_scale(ImVec2 disp) {
    return fminf(fmaxf(fminf(disp.y / 800.0f, disp.x / 1100.0f), 0.6f), 1.5f);
}

static float bar_height(ImVec2 disp) {
    return 140.0f * layout_scale(disp);
}

/* Slim windows: the minimap sits above the bar so the bar gets the full width. */
static bool map_above_bar(ImVec2 disp) {
    return disp.x < 760.0f;
}

static ImU32 fade(ImU32 col, float alpha) {
    const unsigned a = static_cast<unsigned>(static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
    return (col & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

static ImVec2 text_size(const Bar &b, float size, const char *text) {
    return b.font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
}

/* align: 0 left, 0.5 centered, 1 right of pos.x; pos.y is the top. */
static void bar_text(const Bar &b, float size, ImVec2 pos, ImU32 col, const char *text, float align = 0.0f) {
    pos.x -= text_size(b, size, text).x * align;
    b.dl->AddText(b.font, size, pos, col, text);
}

static void cargo_slots(const Bar &b, const Cargo *c, float right_limit) {
    const float s = b.s;
    const ImVec2 o(b.lo.x + MARGIN, b.lo.y + 10.0f * s);
    char buf[48];
    snprintf(buf, sizeof buf, "CARGO  %d/%d", c->count, c->capacity);
    bar_text(b, b.f, o, COL_DIM, buf);

    const float gap = 10.0f * s;
    float r = 20.0f * s;
    const float avail = right_limit - o.x - 60.0f * s;
    if (c->capacity > 0 && static_cast<float>(c->capacity) * (2.0f * r + gap) > avail) {
        r = fmaxf(5.0f, (avail / static_cast<float>(c->capacity) - gap) * 0.5f);
    }
    const float cy = o.y + b.f + 8.0f * s + r;
    float x = o.x + r;
    for (int i = 0; i < c->capacity; ++i, x += 2.0f * r + gap) {
        const ImVec2 ctr(x, cy);
        b.dl->AddCircleFilled(ctr, r, COL_SOCKET);
        b.dl->AddCircle(ctr, r, COL_SOCKET_RIM, 0, 1.5f * s);
        if (i >= c->count) {
            continue;
        }
        /* Stone disc sized by mass (60..400 kg), with a highlight for a little roundness. */
        const float k = fminf(fmaxf((c->mass[i] - 60.0f) / 340.0f, 0.0f), 1.0f);
        const float sr = r * (0.55f + 0.35f * k);
        b.dl->AddCircleFilled(ctr, sr, IM_COL32(120, 118, 112, 255));
        b.dl->AddCircleFilled(ctr - ImVec2(sr, sr) * 0.25f, sr * 0.6f, IM_COL32(165, 162, 155, 255));
        b.dl->AddCircle(ctr, sr, IM_COL32(50, 48, 45, 255), 0, 1.0f * s);
        if (i == c->selected) {
            b.dl->AddCircle(ctr, r + 2.0f * s, COL_GOLD, 0, 2.5f * s);
        }
        if (i == c->count - 1 && s_flash > 0.0f) {
            const float t = s_flash / FLASH_SECONDS;
            b.dl->AddCircle(ctr, r + (1.0f - t) * 10.0f * s, fade(COL_GOLD, t), 0, 3.0f * s);
        }
        snprintf(buf, sizeof buf, "%.0f", static_cast<double>(c->mass[i]));
        bar_text(b, b.f * 0.85f, ImVec2(x, cy + r + 4.0f * s), i == c->selected ? COL_GOLD : COL_TEXT, buf, 0.5f);
    }
    if (c->count > 1) {
        bar_text(b, b.f * 0.85f, ImVec2(x - r, cy - b.f * 0.45f), COL_DIM, "Q: next");
    }
}

/* Heading tape: 0 = north (-z, the minimap's top), 90 = east (+x). Shows the rig's own heading only. */
static void heading_tape(const Bar &b, ImVec2 center_top, float width, float heading_deg) {
    const float s = b.s;
    const float h = 20.0f * s;
    const ImVec2 lo(center_top.x - width * 0.5f, center_top.y);
    const ImVec2 hi(lo.x + width, lo.y + h);
    b.dl->AddRectFilled(lo, hi, IM_COL32(0, 0, 0, 120), 3.0f * s);
    b.dl->PushClipRect(lo, hi, true);
    static const char *const NAMES[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const float span = 60.0f; /* degrees each side of center */
    const float ppd = width * 0.5f / span;
    for (int d = static_cast<int>(floorf((heading_deg - span) / 5.0f)) * 5; static_cast<float>(d) <= heading_deg + span; d += 5) {
        const float x = center_top.x + (static_cast<float>(d) - heading_deg) * ppd;
        const int w = ((d % 360) + 360) % 360;
        if (w % 45 == 0) {
            bar_text(b, b.f * 0.9f, ImVec2(x, lo.y + 2.0f * s), w == 0 ? COL_GOLD : COL_TEXT, NAMES[w / 45], 0.5f);
        } else {
            const float th = (w % 15 == 0 ? 7.0f : 4.0f) * s;
            b.dl->AddLine(ImVec2(x, hi.y - th), ImVec2(x, hi.y), COL_DIM, 1.0f * s);
        }
    }
    b.dl->PopClipRect();
    const ImVec2 m(center_top.x, lo.y);
    b.dl->AddTriangleFilled(m + ImVec2(-5.0f * s, -5.0f * s), m + ImVec2(5.0f * s, -5.0f * s), m + ImVec2(0.0f, 2.0f * s),
                            COL_GOLD);
    b.dl->AddLine(ImVec2(m.x, lo.y), ImVec2(m.x, hi.y), fade(COL_GOLD, 0.6f), 1.0f * s);
    char buf[16];
    snprintf(buf, sizeof buf, "%03.0f\xc2\xb0", static_cast<double>(heading_deg));
    bar_text(b, b.f, ImVec2(hi.x + 8.0f * s, lo.y + (h - b.f) * 0.5f), COL_TEXT, buf);
}

/* Quarter-circle protractor, pivot at its bottom-left: 0 deg points right, 90 deg straight up. */
static void elevation_dial(const Bar &b, ImVec2 pivot, float radius, float elev_deg, float alpha) {
    const float s = b.s;
    const float deg = B3_PI / 180.0f;
    ImDrawList *dl = b.dl;
    dl->PathLineTo(pivot);
    dl->PathArcTo(pivot, radius, -90.0f * deg, 0.0f, 32);
    dl->PathFillConvex(fade(IM_COL32(0, 0, 0, 130), alpha));
    /* Settable range (TREB_RELEASE_MIN..MAX gives 15..75 deg of elevation). */
    dl->PathArcTo(pivot, radius * 0.9f, -75.0f * deg, -15.0f * deg, 32);
    dl->PathStroke(fade(IM_COL32(200, 160, 80, 70), alpha), radius * 0.2f);
    for (int d = 0; d <= 90; d += 15) {
        const ImVec2 dir(cosf(-static_cast<float>(d) * deg), sinf(-static_cast<float>(d) * deg));
        const float in = d % 45 == 0 ? 0.78f : 0.88f;
        dl->AddLine(pivot + dir * radius * in, pivot + dir * radius, fade(COL_DIM, alpha), 1.2f * s);
    }
    dl->AddLine(pivot, pivot + ImVec2(radius, 0.0f), fade(COL_DIM, alpha), 1.2f * s);
    dl->AddLine(pivot, pivot - ImVec2(0.0f, radius), fade(COL_DIM, alpha), 1.2f * s);
    const ImVec2 dir(cosf(-elev_deg * deg), sinf(-elev_deg * deg));
    dl->AddLine(pivot, pivot + dir * radius * 0.96f, fade(COL_GOLD, alpha), 3.0f * s);
    dl->AddCircleFilled(pivot, 4.0f * s, fade(COL_GOLD, alpha));
    char buf[16];
    snprintf(buf, sizeof buf, "%.0f\xc2\xb0", static_cast<double>(elev_deg));
    const ImVec2 at = pivot + dir * (radius + 6.0f * s + b.f * 0.6f);
    bar_text(b, b.f, at - ImVec2(0.0f, b.f * 0.5f), fade(COL_TEXT, alpha), buf, 0.5f);
}

static const char *bar_prompt(const HudModel *m) {
    const bool empty = !m->cargo || m->cargo->count == 0;
    switch (m->state) {
    case MATCH_DRIVING:
        if (m->nearest_stone >= 0) {
            return m->cargo && cargo_is_full(m->cargo) ? "Cargo full" : "E: pick up stone";
        }
        return empty ? "Find stones to collect" : "X: brace to aim";
    case MATCH_AIMING:
        if (empty && m->selected_mass <= 0.0f) {
            return "No stones: X to unbrace and collect";
        }
        if (!m->legs_planted) {
            return "Bracing...";
        }
        return m->charging ? "Release to fire" : "Hold Space to fire";
    case MATCH_FIRING:
        return "Firing";
    case MATCH_FLIGHT:
        return "In flight";
    default:
        return "";
    }
}

static void shot_readout(const Bar &b, const HudModel *m, ImVec2 o, float width) {
    const float s = b.s;
    const float line = b.f + 6.0f * s;
    char buf[96];
    if (m->state == MATCH_AIMING && m->selected_mass > 0.0f) {
        const double v = static_cast<double>(m->predicted_speed);
        const double ke = 0.5 * static_cast<double>(m->selected_mass) * v * v / 1000.0;
        snprintf(buf, sizeof buf, "%.0f kg   v0 %.0f m/s   KE %.0f kJ", static_cast<double>(m->selected_mass), v, ke);
        if (text_size(b, b.f, buf).x > width) {
            snprintf(buf, sizeof buf, "%.0f kg  %.0f m/s", static_cast<double>(m->selected_mass), v);
        }
        bar_text(b, b.f, o, COL_TEXT, buf);
    } else if (m->cargo && m->cargo->count > 0) {
        snprintf(buf, sizeof buf, "Selected %.0f kg", static_cast<double>(cargo_selected_mass(m->cargo)));
        bar_text(b, b.f, o, COL_TEXT, buf);
    } else {
        bar_text(b, b.f, o, COL_DIM, "No stones aboard");
    }
    o.y += line;
    bar_text(b, b.f * 1.1f, o, COL_GOLD, bar_prompt(m));
    o.y += line + 2.0f * s;
    const bool aiming = m->state == MATCH_AIMING || m->state == MATCH_FIRING;
    if (aiming) {
        const ImVec2 lo = o;
        const ImVec2 hi(o.x + fminf(width, 220.0f * s), o.y + 10.0f * s);
        b.dl->AddRectFilled(lo, hi, IM_COL32(0, 0, 0, 150), 2.0f * s);
        const float fill = m->state == MATCH_FIRING ? 1.0f : m->power;
        if (fill > 0.0f) {
            const ImU32 col = IM_COL32(static_cast<int>(120.0f + 135.0f * fill), static_cast<int>(200.0f - 120.0f * fill), 60, 255);
            b.dl->AddRectFilled(lo, ImVec2(lo.x + (hi.x - lo.x) * fill, hi.y), col, 2.0f * s);
        }
        b.dl->AddRect(lo, hi, COL_SOCKET_RIM, 2.0f * s);
        o.y += 16.0f * s;
    }
    const char *hint = aiming ? "W/S elevation   A/D rotate   Q stone" : "WASD drive   E pick up   X brace";
    if (text_size(b, b.f * 0.85f, hint).x <= width) {
        bar_text(b, b.f * 0.85f, o, COL_DIM, hint);
    }
}

static void bottom_bar(const HudModel *m) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    Bar b;
    b.s = layout_scale(disp);
    b.f = 16.0f * fmaxf(b.s, 0.85f);
    b.font = s_bar_font ? s_bar_font : ImGui::GetFont();
    b.dl = ImGui::GetBackgroundDrawList();
    const float H = bar_height(disp);
    b.lo = ImVec2(0.0f, disp.y - H);
    b.hi = disp;
    b.map = 170.0f * b.s;
    b.dl->AddRectFilledMultiColor(b.lo, b.hi, IM_COL32(14, 17, 22, 150), IM_COL32(14, 17, 22, 150), COL_BAR_BG,
                                  COL_BAR_BG);
    b.dl->AddLine(b.lo, ImVec2(b.hi.x, b.lo.y), COL_BAR_EDGE, 1.5f * b.s);

    /* Center group: heading tape over [dial | readout]; kept clear of the cargo and the minimap. */
    const float s = b.s;
    const float dial_r = H - 56.0f * s;
    const float readout_w = 270.0f * s;
    const float group_w = dial_r + 44.0f * s + readout_w;
    const float map_left =
        map_above_bar(disp) ? disp.x : disp.x - b.map - 2.0f * MARGIN - 2.0f * ImGui::GetStyle().WindowPadding.x;
    float left = fminf(disp.x * 0.5f - group_w * 0.5f, map_left - group_w);
    const float cargo_w = 0.30f * disp.x;
    left = fmaxf(left, cargo_w);

    if (m->cargo) {
        cargo_slots(b, m->cargo, left - 12.0f * s);
    }
    const float heading = fmodf(atan2f(sinf(m->treb_yaw), -cosf(m->treb_yaw)) * (180.0f / B3_PI) + 360.0f, 360.0f);
    const float tape_w = fminf(240.0f * s, group_w - 60.0f * s);
    heading_tape(b, ImVec2(left + tape_w * 0.5f, b.lo.y + 10.0f * s), tape_w, heading);
    const bool aiming = m->state == MATCH_AIMING || m->state == MATCH_FIRING;
    const ImVec2 pivot(left + 6.0f * s, b.hi.y - 12.0f * s);
    elevation_dial(b, pivot, dial_r, m->elevation_deg, aiming ? 1.0f : 0.4f);
    shot_readout(b, m, ImVec2(pivot.x + dial_r + 44.0f * s, b.lo.y + 40.0f * s), fminf(readout_w, map_left - pivot.x - dial_r - 52.0f * s));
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

static ImVec2 map_point(const HudModel *m, ImVec2 origin, float size, float x, float z) {
    float u = 0.0f;
    float v = 0.0f;
    island_map_uv(m->island, x, z, &u, &v);
    return origin + ImVec2(u, v) * size;
}

static void minimap_window(const HudModel *m) {
    if (!m->island || m->minimap_tex == 0) {
        return;
    }
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float size = MAP_SIZE * layout_scale(disp);
    const float bottom = map_above_bar(disp) ? disp.y - bar_height(disp) - 0.5f * MARGIN : disp.y - MARGIN;
    ImGui::SetNextWindowPos(ImVec2(disp.x - MARGIN, bottom), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.75f);
    if (ImGui::Begin("minimap", nullptr, OVERLAY_FLAGS | ImGuiWindowFlags_NoInputs)) {
        ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(m->minimap_tex)), ImVec2(size, size));
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(o, o + ImVec2(size, size), true);

        const ShotLog *s = m->shot;
        for (int i = 1; s && i < s->count; ++i) {
            const b3Vec3 a = s->samples[i - 1].pos;
            const b3Vec3 b = s->samples[i].pos;
            dl->AddLine(map_point(m, o, size, a.x, a.z), map_point(m, o, size, b.x, b.z), COL_TRAIL, 1.5f);
        }

        for (int i = 0; m->scatter && i < m->scatter->stone_count; ++i) {
            const b3Vec3 sp = m->scatter->stones[i].pos;
            dl->AddCircleFilled(map_point(m, o, size, sp.x, sp.z), 2.5f, IM_COL32(200, 200, 200, 255));
        }

        ImVec2 c = map_point(m, o, size, m->castle_pos.x, m->castle_pos.z);
        dl->AddRectFilled(c - ImVec2(4.0f, 4.0f), c + ImVec2(4.0f, 4.0f), COL_CASTLE);
        dl->AddRect(c - ImVec2(4.0f, 4.0f), c + ImVec2(4.0f, 4.0f), COL_OUTLINE);

        /* Map u follows +x and v follows +z, so the world forward (sin yaw, cos yaw) maps directly. */
        ImVec2 p = map_point(m, o, size, m->treb_pos.x, m->treb_pos.z);
        ImVec2 fwd(sinf(m->treb_yaw), cosf(m->treb_yaw));
        ImVec2 side(-fwd.y, fwd.x);
        ImVec2 tip = p + fwd * 10.0f;
        ImVec2 left = p - fwd * 5.0f + side * 4.0f;
        ImVec2 right = p - fwd * 5.0f - side * 4.0f;
        dl->AddTriangleFilled(tip, left, right, COL_TREB);
        dl->AddTriangle(tip, left, right, COL_OUTLINE);

        if (m->stone_in_flight) {
            dl->AddCircleFilled(map_point(m, o, size, m->stone_pos.x, m->stone_pos.z), 3.0f, COL_STONE);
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
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - MARGIN, MARGIN), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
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

static void debug_window(const HudModel *m, HudDebug *d) {
    if (!d->show) {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(12.0f, 220.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Debug (F1)", &d->show)) {
        ImGui::Text("Island seed: %u", m->seed);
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
        if (m->cargo) {
            if (m->cargo->count > s_prev_cargo) {
                s_flash = FLASH_SECONDS;
            }
            s_prev_cargo = m->cargo->count;
        }
        s_flash = fmaxf(s_flash - ImGui::GetIO().DeltaTime, 0.0f);
        status_window(m);
        bottom_bar(m);
        minimap_window(m);
        stone_labels(m);
        shot_graph_window(m);
        result_overlay(m);
    }
    debug_window(m, debug);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // extern "C"
