#include "ui/hud.h"
#include "ui/fonts.h"

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "implot.h"

#include <float.h>
#include <math.h>
#include <stdio.h>

static const float MARGIN = 12.0f;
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
static bool s_options_open = false;
static ImFont *s_font_body = nullptr;  /* Roboto; NULL (font load failed) falls back to the default */
static ImFont *s_font_title = nullptr; /* Karla */
static ImFont *s_font_mono = nullptr;  /* Cousine */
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
    io.Fonts->AddFontDefault(); /* first font stays the ImGui default (debug panel, plots) */
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false; /* static embedded data */
    s_font_body = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(treb_font_roboto),
                                                 static_cast<int>(treb_font_roboto_size), 16.0f, &cfg);
    s_font_title = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(treb_font_karla),
                                                  static_cast<int>(treb_font_karla_size), 16.0f, &cfg);
    s_font_mono = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(treb_font_cousine),
                                                 static_cast<int>(treb_font_cousine_size), 16.0f, &cfg);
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

bool hud_options_open(void) {
    return s_options_open;
}

/* World point to screen pixels with the frame's view-projection; false when behind the camera. */
static bool project(const HudModel *m, float x, float y, float z, ImVec2 *out) {
    const float *vp = m->view_proj;
    const float w = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
    if (w <= 0.0f) {
        return false;
    }
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float nx = (vp[0] * x + vp[4] * y + vp[8] * z + vp[12]) / w;
    const float ny = (vp[1] * x + vp[5] * y + vp[9] * z + vp[13]) / w;
    *out = ImVec2((nx * 0.5f + 0.5f) * disp.x, (1.0f - (ny * 0.5f + 0.5f)) * disp.y);
    return true;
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

/* ---- Bottom HUD bar ----
 * Bordered cards (status, cargo, aim, shot, map) on a dark strip along the bottom edge. Cards flow
 * left to right and wrap into extra rows on narrow windows; the shot card stretches to fill its row. */

static const ImU32 COL_BAR_BG = IM_COL32(12, 15, 21, 215);
static const ImU32 COL_CARD = IM_COL32(24, 29, 39, 235);
static const ImU32 COL_CARD_EDGE = IM_COL32(72, 82, 100, 255);
static const ImU32 COL_BRASS = IM_COL32(214, 170, 92, 255);
static const ImU32 COL_TEXT = IM_COL32(232, 234, 238, 255);
static const ImU32 COL_DIM = IM_COL32(138, 146, 160, 255);
static const ImU32 COL_GOLD = IM_COL32(255, 200, 70, 255);
static const ImU32 COL_SOCKET = IM_COL32(14, 17, 23, 255);
static const ImU32 COL_SOCKET_RIM = IM_COL32(84, 92, 108, 255);

struct Bar {
    ImDrawList *dl;
    float s; /* layout scale */
    float f; /* body text size */
};

/* 1 at 800 px tall, shrinking a little for slim windows; narrower still wraps cards into rows. */
static float s_ui_scale = 1.0f; /* Options: UI scale, set each frame from the settings */

static float layout_scale(ImVec2 disp) {
    return s_ui_scale * fminf(fmaxf(fminf(disp.y / 800.0f, disp.x / 1000.0f), 0.75f), 1.5f);
}

static ImU32 fade(ImU32 col, float alpha) {
    const unsigned a = static_cast<unsigned>(static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
    return (col & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

static ImFont *font_or_default(ImFont *f) {
    return f ? f : ImGui::GetFont();
}

static float text_w(ImFont *font, float size, const char *text) {
    return font_or_default(font)->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
}

/* Draws text with its top-left at pos (align 0.5 centers, 1 right-aligns on pos.x); returns its width. */
static float put(const Bar &b, ImFont *font, float size, ImVec2 pos, ImU32 col, const char *text, float align = 0.0f) {
    const float w = text_w(font, size, text);
    b.dl->AddText(font_or_default(font), size, ImVec2(pos.x - w * align, pos.y), col, text);
    return w;
}

/* A keycap ("E") followed by a dim action label; returns the x after it. */
static float key_hint(const Bar &b, ImVec2 pos, const char *key, const char *label) {
    const float s = b.s;
    const float size = b.f * 0.8f;
    const float kw = fmaxf(text_w(s_font_mono, size, key) + 8.0f * s, size + 4.0f * s);
    const ImVec2 lo = pos;
    const ImVec2 hi(pos.x + kw, pos.y + size + 4.0f * s);
    b.dl->AddRectFilled(lo, hi, IM_COL32(48, 55, 70, 255), 3.0f * s);
    b.dl->AddRect(lo, hi, COL_SOCKET_RIM, 3.0f * s);
    put(b, s_font_mono, size, ImVec2((lo.x + hi.x) * 0.5f, lo.y + 2.0f * s), COL_TEXT, key, 0.5f);
    const float lw = put(b, s_font_body, size, ImVec2(hi.x + 5.0f * s, lo.y + 2.0f * s), COL_DIM, label);
    return hi.x + 5.0f * s + lw + 12.0f * s;
}

/* Card frame with an optional brass title and rule; returns the top-left of the content area. */
static ImVec2 card(const Bar &b, ImVec2 lo, ImVec2 hi, const char *title) {
    const float s = b.s;
    b.dl->AddRectFilled(lo, hi, COL_CARD, 6.0f * s);
    b.dl->AddRect(lo, hi, COL_CARD_EDGE, 6.0f * s, 1.0f * s);
    if (!title) {
        return lo + ImVec2(6.0f * s, 6.0f * s);
    }
    const float ts = b.f * 0.78f;
    put(b, s_font_title, ts, lo + ImVec2(10.0f * s, 6.0f * s), COL_BRASS, title);
    const float rule = lo.y + 6.0f * s + ts + 4.0f * s;
    b.dl->AddLine(ImVec2(lo.x + 10.0f * s, rule), ImVec2(hi.x - 10.0f * s, rule), fade(COL_CARD_EDGE, 0.7f), 1.0f * s);
    return ImVec2(lo.x + 10.0f * s, rule + 7.0f * s);
}

/* ---- World-anchored tags (stone masses, pickup prompts), in the bar's card style ---- */

static Bar tag_style(void) {
    Bar b;
    b.s = fmaxf(layout_scale(ImGui::GetIO().DisplaySize), 0.95f); /* stay readable in small windows */
    b.f = 15.0f * b.s;
    b.dl = ImGui::GetForegroundDrawList();
    return b;
}

static void tag_box(const Bar &b, ImVec2 lo, ImVec2 hi, ImU32 edge) {
    b.dl->AddRectFilled(lo, hi, fade(COL_CARD, 0.92f), 4.0f * b.s);
    b.dl->AddRect(lo, hi, edge, 4.0f * b.s, 1.0f * b.s);
}

/* A short value ("212 kg") centered on center. */
static void world_tag(const Bar &b, ImVec2 center, const char *text, ImU32 col, ImU32 edge) {
    const float size = b.f;
    const float w = text_w(s_font_mono, size, text);
    const ImVec2 pad(7.0f * b.s, 3.0f * b.s);
    const ImVec2 half(0.5f * w, 0.5f * size);
    tag_box(b, center - half - pad, center + half + pad, edge);
    put(b, s_font_mono, size, center - half, col, text);
}

/* A keycap prompt ("[E] pick up") centered on center. */
static void world_prompt(const Bar &b, ImVec2 center, const char *key, const char *label) {
    const float s = b.s;
    const float ks = b.f * 0.8f;
    const float kw = fmaxf(text_w(s_font_mono, ks, key) + 8.0f * s, ks + 4.0f * s);
    const float w = kw + 5.0f * s + text_w(s_font_body, ks, label);
    const float h = ks + 4.0f * s;
    const ImVec2 lo(center.x - 0.5f * w, center.y - 0.5f * h);
    const ImVec2 pad(6.0f * s, 3.0f * s);
    tag_box(b, lo - pad, lo + ImVec2(w, h) + pad, COL_CARD_EDGE);
    key_hint(b, lo, key, label);
}

/* Range: a distance tag over each marker slab. */
static void range_tags(const HudModel *m) {
    if (!m->range || !m->range_markers || !m->view_proj) {
        return;
    }
    const Bar b = tag_style();
    /* Nearest marker first; a tag that would overlap one already drawn is skipped (looking straight down
     * the range they line up), so far markers show as the view allows. */
    ImVec2 drawn[RANGE_MARKER_COUNT];
    int n = 0;
    const float h = b.f + 8.0f * b.s;
    for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
        const b3Vec3 g = m->range_markers[k];
        ImVec2 pt;
        if (!project(m, g.x, g.y + 2.0f * RANGE_BLOCK_HALF_Y + 1.5f, g.z, &pt)) {
            continue;
        }
        bool clear = true;
        for (int j = 0; j < n && clear; ++j) {
            clear = fabsf(pt.x - drawn[j].x) > 60.0f * b.s || fabsf(pt.y - drawn[j].y) > h;
        }
        if (!clear) {
            continue;
        }
        drawn[n++] = pt;
        char buf[16];
        snprintf(buf, sizeof buf, "%.0f m", static_cast<double>(RANGE_MARKER_STEP * static_cast<float>(k + 1)));
        world_tag(b, pt, buf, COL_TEXT, COL_CARD_EDGE);
    }
}

static void stone_labels(const HudModel *m) {
    if (!m->scatter || !m->view_proj || (m->state != MATCH_DRIVING && m->state != MATCH_AIMING)) {
        return;
    }
    const Bar b = tag_style();
    const float above = b.f + 14.0f * b.s; /* prompt sits this far above its tag */
    if (m->nearest_cache >= 0) {
        const b3Vec3 c = m->scatter->caches[m->nearest_cache].pos;
        ImVec2 pt;
        if (project(m, c.x, c.y + 1.2f, c.z, &pt)) {
            world_tag(b, pt, "Cache", COL_GOLD, COL_GOLD);
            world_prompt(b, pt - ImVec2(0.0f, above), "E", "open cache");
        }
    }
    for (int i = 0; i < m->scatter->stone_count; ++i) {
        const ScatterStone &st = m->scatter->stones[i];
        const float dx = st.pos.x - m->treb_pos.x;
        const float dz = st.pos.z - m->treb_pos.z;
        if (dx * dx + dz * dz > m->pickup_radius * m->pickup_radius) {
            continue;
        }
        ImVec2 pt;
        if (!project(m, st.pos.x, st.pos.y + 1.2f, st.pos.z, &pt)) {
            continue;
        }
        const bool nearest = i == m->nearest_stone;
        char buf[48];
        snprintf(buf, sizeof buf, "%.0f kg", static_cast<double>(st.mass));
        world_tag(b, pt, buf, nearest ? COL_GOLD : COL_TEXT, nearest ? COL_GOLD : COL_CARD_EDGE);
        if (nearest && m->cargo) {
            const ImVec2 at = pt - ImVec2(0.0f, above);
            if (cargo_is_full(m->cargo)) {
                snprintf(buf, sizeof buf, "Cargo full %d/%d", m->cargo->count, m->cargo->capacity);
                world_tag(b, at, buf, IM_COL32(240, 120, 100, 255), IM_COL32(240, 120, 100, 255));
            } else {
                world_prompt(b, at, "E", "pick up");
            }
        }
    }
}

static const char *state_title(MatchState st) {
    switch (st) {
    case MATCH_DRIVING:
        return "DRIVING";
    case MATCH_AIMING:
        return "AIMING";
    case MATCH_FIRING:
        return "FIRING";
    case MATCH_FLIGHT:
        return "IN FLIGHT";
    case MATCH_WON:
        return "VICTORY";
    case MATCH_LOST:
        return "DEFEAT";
    }
    return "";
}

static ImU32 state_color(MatchState st) {
    switch (st) {
    case MATCH_DRIVING:
        return IM_COL32(120, 180, 255, 255);
    case MATCH_AIMING:
        return COL_GOLD;
    case MATCH_FIRING:
        return IM_COL32(255, 140, 60, 255);
    case MATCH_FLIGHT:
        return IM_COL32(120, 220, 230, 255);
    case MATCH_WON:
        return IM_COL32(120, 220, 120, 255);
    case MATCH_LOST:
        return IM_COL32(240, 90, 80, 255);
    }
    return COL_TEXT;
}

static void status_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    char buf[32];
    if (m->run) {
        if (m->run->mode == RUN_CAMPAIGN) {
            snprintf(buf, sizeof buf, "ISLAND %d/%d  |  TIER %d", m->run->island, RUN_CAMPAIGN_ISLANDS, run_tier(m->run));
        } else {
            snprintf(buf, sizeof buf, "ISLAND %d  |  TIER %d  |  ENDLESS", m->run->island, run_tier(m->run));
        }
    } else {
        snprintf(buf, sizeof buf, "ISLAND 1");
    }
    ImVec2 o = card(b, lo, hi, buf);
    put(b, s_font_body, b.f * 1.35f, o, state_color(m->state), state_title(m->state));
    o.y += b.f * 1.35f + 6.0f * s;
    float lw = put(b, s_font_body, b.f, o, COL_DIM, "Castle ");
    snprintf(buf, sizeof buf, "%.0f m", static_cast<double>(m->distance_m));
    put(b, s_font_mono, b.f, ImVec2(o.x + lw, o.y), COL_TEXT, buf);
    if (m->run) {
        o.y += b.f + 4.0f * s;
        lw = put(b, s_font_body, b.f, o, COL_DIM, "Scrap ");
        snprintf(buf, sizeof buf, "%d", m->run->scrap);
        put(b, s_font_mono, b.f, ImVec2(o.x + lw, o.y), COL_GOLD, buf);
    }
    if (m->state == MATCH_DRIVING || m->state == MATCH_AIMING) {
        key_hint(b, ImVec2(o.x, hi.y - b.f * 0.8f - 12.0f * s), "R", "rescue");
    }
}

/* Range: distances instead of island and castle. */
static void range_status_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    ImVec2 o = card(b, lo, hi, "PROVING GROUND");
    put(b, s_font_body, b.f * 1.35f, o, COL_BRASS, "RANGE");
    o.y += b.f * 1.35f + 6.0f * s;
    char buf[32];
    float lw = put(b, s_font_body, b.f, o, COL_DIM, "Last ");
    if (m->range_last >= 0.0f) {
        snprintf(buf, sizeof buf, "%.0f m", static_cast<double>(m->range_last));
    } else {
        snprintf(buf, sizeof buf, "-");
    }
    put(b, s_font_mono, b.f, ImVec2(o.x + lw, o.y), COL_TEXT, buf);
    o.y += b.f + 4.0f * s;
    lw = put(b, s_font_body, b.f, o, COL_DIM, "Best ");
    if (m->range_best >= 0.0f) {
        snprintf(buf, sizeof buf, "%.0f m", static_cast<double>(m->range_best));
    } else {
        snprintf(buf, sizeof buf, "-");
    }
    put(b, s_font_mono, b.f, ImVec2(o.x + lw, o.y), COL_GOLD, buf);
    key_hint(b, ImVec2(o.x, hi.y - b.f * 0.8f - 12.0f * s), "R", "reset field");
}

/* Range: the stone every shot loads, Q/E to change it. */
static void range_stone_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    ImVec2 o = card(b, lo, hi, "STONE");
    char buf[24];
    snprintf(buf, sizeof buf, "%.0f kg", static_cast<double>(m->range_mass));
    put(b, s_font_mono, b.f * 1.5f, o, COL_TEXT, buf);
    put(b, s_font_body, b.f * 0.8f, ImVec2(o.x, o.y + b.f * 1.5f + 4.0f * s), COL_DIM, "unlimited");
    float x = key_hint(b, ImVec2(o.x, hi.y - b.f * 0.8f - 12.0f * s), "Q", "-");
    key_hint(b, ImVec2(x - 8.0f * s, hi.y - b.f * 0.8f - 12.0f * s), "E", "+");
}

static float cargo_slot_r(const Bar &b) {
    return 17.0f * b.s;
}

static float cargo_card_w(const Bar &b, const Cargo *c) {
    const float r = cargo_slot_r(b);
    const float slots = static_cast<float>(c->capacity) * (2.0f * r + 8.0f * b.s) - 8.0f * b.s;
    return fmaxf(slots + 20.0f * b.s + 6.0f, 130.0f * b.s);
}

static void cargo_card(const Bar &b, const Cargo *c, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    char buf[48];
    snprintf(buf, sizeof buf, "CARGO  %d / %d", c->count, c->capacity);
    const ImVec2 o = card(b, lo, hi, buf);
    const float r = cargo_slot_r(b);
    const float cy = o.y + r + 2.0f * s;
    float x = o.x + r;
    for (int i = 0; i < c->capacity; ++i, x += 2.0f * r + 8.0f * s) {
        const ImVec2 ctr(x, cy);
        b.dl->AddCircleFilled(ctr, r, COL_SOCKET);
        b.dl->AddCircle(ctr, r, COL_SOCKET_RIM, 0, 1.5f * s);
        if (i >= c->count) {
            continue;
        }
        /* Stone disc sized by mass (60..400 kg), with a highlight for a little roundness. */
        const float k = fminf(fmaxf((c->mass[i] - 60.0f) / 340.0f, 0.0f), 1.0f);
        const float sr = r * (0.55f + 0.35f * k);
        b.dl->AddCircleFilled(ctr, sr, IM_COL32(118, 116, 110, 255));
        b.dl->AddCircleFilled(ctr - ImVec2(sr, sr) * 0.25f, sr * 0.6f, IM_COL32(168, 165, 158, 255));
        b.dl->AddCircle(ctr, sr, IM_COL32(45, 43, 40, 255), 0, 1.0f * s);
        if (i == c->selected) {
            b.dl->AddCircle(ctr, r + 2.5f * s, COL_GOLD, 0, 2.5f * s);
        }
        if (i == c->count - 1 && s_flash > 0.0f) {
            const float t = s_flash / FLASH_SECONDS;
            b.dl->AddCircle(ctr, r + (1.0f - t) * 10.0f * s, fade(COL_GOLD, t), 0, 3.0f * s);
        }
        snprintf(buf, sizeof buf, "%.0f", static_cast<double>(c->mass[i]));
        put(b, s_font_mono, b.f * 0.8f, ImVec2(x, cy + r + 5.0f * s), i == c->selected ? COL_GOLD : COL_TEXT, buf, 0.5f);
    }
    if (c->count > 1) {
        key_hint(b, ImVec2(o.x, hi.y - b.f * 0.8f - 12.0f * s), "Q", "next stone");
    } else if (c->count == 0) {
        put(b, s_font_body, b.f * 0.8f, ImVec2(o.x, cy + r + 5.0f * s), COL_DIM, "empty: collect stones");
    }
}

/* Compass heading in degrees from a trebuchet_yaw: 0 = north (-z, the minimap's top), 90 = east (+x). */
static float compass_deg(float yaw) {
    return fmodf(atan2f(sinf(yaw), -cosf(yaw)) * (180.0f / B3_PI) + 360.0f, 360.0f);
}

/* Heading tape: 0 = north (-z, the minimap's top), 90 = east (+x). Shows the rig's own heading only. */
static void heading_tape(const Bar &b, ImVec2 lo, float width, float heading_deg) {
    const float s = b.s;
    const float h = 20.0f * s;
    const ImVec2 hi(lo.x + width, lo.y + h);
    const float cx = lo.x + width * 0.5f;
    b.dl->AddRectFilled(lo, hi, COL_SOCKET, 3.0f * s);
    b.dl->AddRect(lo, hi, COL_SOCKET_RIM, 3.0f * s);
    b.dl->PushClipRect(lo, hi, true);
    static const char *const NAMES[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const float span = 60.0f; /* degrees each side of center */
    const float ppd = width * 0.5f / span;
    for (int d = static_cast<int>(floorf((heading_deg - span) / 5.0f)) * 5; static_cast<float>(d) <= heading_deg + span;
         d += 5) {
        const float x = cx + (static_cast<float>(d) - heading_deg) * ppd;
        const int w = ((d % 360) + 360) % 360;
        if (w % 45 == 0) {
            put(b, s_font_title, b.f * 0.82f, ImVec2(x, lo.y + 2.0f * s), w == 0 ? COL_GOLD : COL_TEXT, NAMES[w / 45], 0.5f);
        } else {
            const float th = (w % 15 == 0 ? 7.0f : 4.0f) * s;
            b.dl->AddLine(ImVec2(x, hi.y - th), ImVec2(x, hi.y), COL_DIM, 1.0f * s);
        }
    }
    b.dl->PopClipRect();
    b.dl->AddTriangleFilled(ImVec2(cx - 5.0f * s, lo.y - 1.0f), ImVec2(cx + 5.0f * s, lo.y - 1.0f),
                            ImVec2(cx, lo.y + 5.0f * s), COL_GOLD);
}

/* Quarter-circle protractor, pivot at its bottom-left: 0 deg points right, 90 deg straight up. */
static void elevation_dial(const Bar &b, ImVec2 pivot, float radius, float elev_deg, float alpha) {
    const float s = b.s;
    const float deg = B3_PI / 180.0f;
    ImDrawList *dl = b.dl;
    dl->PathLineTo(pivot);
    dl->PathArcTo(pivot, radius, -90.0f * deg, 0.0f, 32);
    dl->PathFillConvex(fade(COL_SOCKET, alpha));
    /* Settable range (TREB_RELEASE_MIN..MAX gives 15..75 deg of elevation). */
    dl->PathArcTo(pivot, radius * 0.9f, -75.0f * deg, -15.0f * deg, 32);
    dl->PathStroke(fade(IM_COL32(214, 170, 92, 80), alpha), radius * 0.2f);
    dl->PathArcTo(pivot, radius, -90.0f * deg, 0.0f, 32);
    dl->PathStroke(fade(COL_SOCKET_RIM, alpha), 1.2f * s);
    for (int d = 0; d <= 90; d += 15) {
        const ImVec2 dir(cosf(-static_cast<float>(d) * deg), sinf(-static_cast<float>(d) * deg));
        const float in = d % 45 == 0 ? 0.76f : 0.87f;
        dl->AddLine(pivot + dir * radius * in, pivot + dir * radius, fade(COL_DIM, alpha), 1.2f * s);
    }
    dl->AddLine(pivot, pivot + ImVec2(radius, 0.0f), fade(COL_SOCKET_RIM, alpha), 1.2f * s);
    dl->AddLine(pivot, pivot - ImVec2(0.0f, radius), fade(COL_SOCKET_RIM, alpha), 1.2f * s);
    const ImVec2 dir(cosf(-elev_deg * deg), sinf(-elev_deg * deg));
    dl->AddLine(pivot, pivot + dir * radius * 0.96f, fade(COL_GOLD, alpha), 3.0f * s);
    dl->AddCircleFilled(pivot, 4.0f * s, fade(COL_GOLD, alpha));
}

static void aim_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    const ImVec2 o = card(b, lo, hi, "AIM");
    const float inner = hi.x - 10.0f * s - o.x;
    char buf[16];

    const float heading = compass_deg(m->treb_yaw);
    const float num_w = 52.0f * s;
    heading_tape(b, o, inner - num_w, heading);
    snprintf(buf, sizeof buf, "%03.0f\xc2\xb0", static_cast<double>(heading));
    put(b, s_font_mono, b.f, ImVec2(hi.x - 10.0f * s, o.y + 1.0f * s), COL_TEXT, buf, 1.0f);

    const bool aiming = m->state == MATCH_AIMING || m->state == MATCH_FIRING;
    const float top = o.y + 20.0f * s + 8.0f * s;
    const float radius = hi.y - 8.0f * s - top;
    const ImVec2 pivot(o.x + 2.0f * s, hi.y - 8.0f * s);
    elevation_dial(b, pivot, radius, m->elevation_deg, aiming ? 1.0f : 0.45f);

    const float vx = pivot.x + radius + 16.0f * s;
    put(b, s_font_title, b.f * 0.75f, ImVec2(vx, top + 2.0f * s), COL_DIM, "ELEVATION");
    snprintf(buf, sizeof buf, "%.0f\xc2\xb0", static_cast<double>(m->elevation_deg));
    put(b, s_font_mono, b.f * 1.6f, ImVec2(vx, top + b.f * 0.9f), aiming ? COL_TEXT : COL_DIM, buf);
    if (aiming) {
        key_hint(b, ImVec2(vx, hi.y - b.f * 0.8f - 12.0f * s), "W/S", "adjust");
    }
}

static const char *bar_prompt(const HudModel *m) {
    const bool empty = !m->cargo || m->cargo->count == 0;
    switch (m->state) {
    case MATCH_DRIVING:
        if (m->nearest_cache >= 0) {
            return "Press E to open the cache";
        }
        if (m->nearest_stone >= 0) {
            return m->cargo && cargo_is_full(m->cargo) ? "Cargo full" : "Press E to pick up the stone";
        }
        return empty ? "Find stones to collect" : "Press X to brace and aim";
    case MATCH_AIMING:
        if (empty && m->selected_mass <= 0.0f) {
            return "No stones: X to unbrace and collect";
        }
        if (!m->legs_planted) {
            return "Bracing...";
        }
        return m->charging ? "Release to fire!" : "Hold Space to fire";
    case MATCH_FIRING:
        return "Firing";
    case MATCH_FLIGHT:
        return "Stone in flight";
    case MATCH_WON:
        return m->campaign_complete ? "Campaign complete!" : "Castle destroyed! R: to the workshop";
    case MATCH_LOST:
        return "Run over. R: start a new run";
    }
    return "";
}

/* "label value" pairs in one line: dim labels, bright monospace values. */
static float stat(const Bar &b, ImVec2 pos, const char *label, const char *value) {
    const float lw = put(b, s_font_body, b.f * 0.8f, ImVec2(pos.x, pos.y + b.f * 0.15f), COL_DIM, label);
    const float vw = put(b, s_font_mono, b.f, ImVec2(pos.x + lw + 4.0f * b.s, pos.y), COL_TEXT, value);
    return pos.x + lw + 4.0f * b.s + vw + 14.0f * b.s;
}

static void shot_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    ImVec2 o = card(b, lo, hi, "SHOT");
    const float right = hi.x - 10.0f * s;
    char buf[64];
    if (m->shot && m->shot->count > 0) {
        /* Settings behind the ghost arc, right-aligned in the title row. */
        const ShotLaunch &l = m->shot->launch;
        snprintf(buf, sizeof buf, "%.0f\xc2\xb0  %.0f kg  %.0f%%  %03.0f\xc2\xb0", static_cast<double>(l.elevation_deg),
                 static_cast<double>(l.mass), static_cast<double>(l.power * 100.0f),
                 static_cast<double>(compass_deg(l.yaw)));
        const float ts = b.f * 0.78f;
        const float vw = text_w(s_font_mono, ts, buf);
        const float lw = text_w(s_font_title, ts, "LAST ");
        const float x0 = right - vw - lw;
        if (x0 > lo.x + 10.0f * s + text_w(s_font_title, ts, "SHOT") + 16.0f * s) {
            put(b, s_font_title, ts, ImVec2(x0, lo.y + 6.0f * s), COL_DIM, "LAST ");
            put(b, s_font_mono, ts, ImVec2(right, lo.y + 6.0f * s), COL_TEXT, buf, 1.0f);
        }
    }
    const bool aiming = m->state == MATCH_AIMING || m->state == MATCH_FIRING;
    if (m->state == MATCH_AIMING && m->selected_mass > 0.0f) {
        const double v = static_cast<double>(m->predicted_speed);
        const double ke = 0.5 * static_cast<double>(m->selected_mass) * v * v / 1000.0;
        float x = o.x;
        snprintf(buf, sizeof buf, "%.0f kg", static_cast<double>(m->selected_mass));
        x = stat(b, ImVec2(x, o.y), "Stone", buf);
        snprintf(buf, sizeof buf, "%.0f m/s", v);
        x = stat(b, ImVec2(x, o.y), "Launch", buf);
        snprintf(buf, sizeof buf, "%.0f kJ", ke);
        if (x + text_w(s_font_mono, b.f, buf) + 30.0f * s < right) {
            stat(b, ImVec2(x, o.y), "Energy", buf);
        }
    } else if (m->cargo && m->cargo->count > 0) {
        snprintf(buf, sizeof buf, "%.0f kg", static_cast<double>(cargo_selected_mass(m->cargo)));
        stat(b, o, "Selected", buf);
    } else {
        put(b, s_font_body, b.f, o, COL_DIM, "No stones aboard");
    }
    o.y += b.f + 8.0f * s;
    put(b, s_font_body, b.f * 1.15f, o, COL_GOLD, bar_prompt(m));
    o.y += b.f * 1.15f + 8.0f * s;

    if (aiming) {
        const float lw = put(b, s_font_title, b.f * 0.75f, ImVec2(o.x, o.y), COL_DIM, "POWER");
        const ImVec2 plo(o.x + lw + 8.0f * s, o.y + 1.0f * s);
        const ImVec2 phi(right, plo.y + 10.0f * s);
        b.dl->AddRectFilled(plo, phi, COL_SOCKET, 3.0f * s);
        const float fill = m->state == MATCH_FIRING ? 1.0f : m->power;
        if (fill > 0.0f) {
            const ImU32 lo_col = IM_COL32(110, 200, 90, 255);
            const ImU32 hi_col = IM_COL32(static_cast<int>(110.0f + 145.0f * fill), static_cast<int>(200.0f - 110.0f * fill), 60, 255);
            b.dl->AddRectFilledMultiColor(plo, ImVec2(plo.x + (phi.x - plo.x) * fill, phi.y), lo_col, hi_col, hi_col, lo_col);
        }
        b.dl->AddRect(plo, phi, COL_SOCKET_RIM, 3.0f * s);
    }

    ImVec2 k(o.x, hi.y - b.f * 0.8f - 12.0f * s);
    if (aiming) {
        k.x = key_hint(b, k, "Space", "fire");
        k.x = key_hint(b, k, "A/D", "rotate");
        if (!m->range && k.x + 60.0f * s < right) {
            key_hint(b, k, "X", "unbrace");
        }
    } else if (m->state == MATCH_DRIVING) {
        k.x = key_hint(b, k, "WASD", "drive");
        k.x = key_hint(b, k, "E", "pick up");
        if (k.x + 60.0f * s < right) {
            key_hint(b, k, "X", "brace");
        }
    }
}

static ImVec2 map_point(const HudModel *m, ImVec2 origin, float size, float x, float z) {
    float u = 0.0f;
    float v = 0.0f;
    island_map_uv(m->island, x, z, &u, &v);
    return origin + ImVec2(u, v) * size;
}

static void map_card(const Bar &b, const HudModel *m, ImVec2 lo, ImVec2 hi) {
    const float s = b.s;
    ImDrawList *dl = b.dl;
    const ImVec2 o = card(b, lo, hi, nullptr);
    const float size = hi.x - 6.0f * s - o.x;
    dl->AddImage(ImTextureRef(static_cast<ImTextureID>(m->minimap_tex)), o, o + ImVec2(size, size));
    dl->AddRect(o, o + ImVec2(size, size), COL_CARD_EDGE);
    dl->PushClipRect(o, o + ImVec2(size, size), true);

    const ShotLog *sl = m->shot;
    for (int i = 1; sl && i < sl->count; ++i) {
        const b3Vec3 a = sl->samples[i - 1].pos;
        const b3Vec3 c = sl->samples[i].pos;
        dl->AddLine(map_point(m, o, size, a.x, a.z), map_point(m, o, size, c.x, c.z), COL_TRAIL, 1.5f);
    }
    for (int i = 0; m->scatter && i < m->scatter->stone_count; ++i) {
        const b3Vec3 sp = m->scatter->stones[i].pos;
        dl->AddCircleFilled(map_point(m, o, size, sp.x, sp.z), 2.5f * s, IM_COL32(200, 200, 200, 255));
    }
    const ImVec2 cs(4.0f * s, 4.0f * s);
    if (m->range && m->range_markers) {
        for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
            const ImVec2 q = map_point(m, o, size, m->range_markers[k].x, m->range_markers[k].z);
            dl->AddLine(q - ImVec2(3.0f * s, 0.0f), q + ImVec2(3.0f * s, 0.0f), (k & 1) ? COL_TEXT : COL_CASTLE, 2.0f * s);
        }
    } else {
        const ImVec2 c = map_point(m, o, size, m->castle_pos.x, m->castle_pos.z);
        dl->AddRectFilled(c - cs, c + cs, COL_CASTLE);
        dl->AddRect(c - cs, c + cs, COL_OUTLINE);
    }

    /* Map u follows +x and v follows +z, so the world forward (sin yaw, cos yaw) maps directly. */
    const ImVec2 p = map_point(m, o, size, m->treb_pos.x, m->treb_pos.z);
    const ImVec2 fwd(sinf(m->treb_yaw), cosf(m->treb_yaw));
    const ImVec2 side(-fwd.y, fwd.x);
    const ImVec2 tip = p + fwd * 10.0f * s;
    const ImVec2 left = p - fwd * 5.0f * s + side * 4.0f * s;
    const ImVec2 right = p - fwd * 5.0f * s - side * 4.0f * s;
    dl->AddTriangleFilled(tip, left, right, COL_TREB);
    dl->AddTriangle(tip, left, right, COL_OUTLINE);
    if (m->stone_in_flight) {
        dl->AddCircleFilled(map_point(m, o, size, m->stone_pos.x, m->stone_pos.z), 3.0f * s, COL_STONE);
    }
    for (int i = 0; m->show_caches && m->scatter && i < m->scatter->cache_count; ++i) {
        const b3Vec3 cp = m->scatter->caches[i].pos;
        if (hypotf(cp.x - m->treb_pos.x, cp.z - m->treb_pos.z) <= m->cache_reveal_radius) {
            const ImVec2 q = map_point(m, o, size, cp.x, cp.z);
            const ImVec2 h(3.0f * s, 3.0f * s);
            dl->AddRectFilled(q - h, q + h, COL_GOLD);
            dl->AddRect(q - h, q + h, COL_OUTLINE);
        }
    }
    dl->PopClipRect();
    put(b, s_font_title, b.f * 0.7f, o + ImVec2(4.0f * s, 2.0f * s), fade(COL_TEXT, 0.8f), "N");
}

enum { CARD_STATUS, CARD_CARGO, CARD_AIM, CARD_SHOT, CARD_MAP, CARD_COUNT };

static void bottom_bar(const HudModel *m) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    Bar b;
    b.s = layout_scale(disp);
    b.f = 16.0f * b.s;
    b.dl = ImGui::GetBackgroundDrawList();
    const float s = b.s;
    const float pad = 8.0f * s;
    const float gap = 8.0f * s;
    const float card_h = 132.0f * s;
    const float shot_max = 440.0f * s;
    const bool has_map = m->island && m->minimap_tex != 0;

    float w[CARD_COUNT];
    w[CARD_STATUS] = 150.0f * s;
    w[CARD_CARGO] = m->range ? 130.0f * s : (m->cargo ? cargo_card_w(b, m->cargo) : 0.0f);
    w[CARD_AIM] = 250.0f * s;
    w[CARD_SHOT] = 250.0f * s; /* minimum; grows to fill its row up to shot_max */
    w[CARD_MAP] = has_map ? card_h : 0.0f;

    /* Greedy rows, then stretch the shot card and center each row. */
    int row_of[CARD_COUNT];
    float row_used[CARD_COUNT] = {0.0f};
    int rows = 0;
    const float avail = disp.x - 2.0f * pad;
    for (int i = 0; i < CARD_COUNT; ++i) {
        if (w[i] <= 0.0f) {
            row_of[i] = -1;
            continue;
        }
        const float need = (row_used[rows] > 0.0f ? gap : 0.0f) + w[i];
        if (row_used[rows] > 0.0f && row_used[rows] + need > avail) {
            ++rows;
        }
        row_used[rows] += (row_used[rows] > 0.0f ? gap : 0.0f) + w[i];
        row_of[i] = rows;
    }
    ++rows;
    if (row_of[CARD_SHOT] >= 0) {
        const int r = row_of[CARD_SHOT];
        const float grow = fminf(avail - row_used[r], shot_max - w[CARD_SHOT]);
        if (grow > 0.0f) {
            w[CARD_SHOT] += grow;
            row_used[r] += grow;
        }
    }

    const float bar_h = 2.0f * pad + static_cast<float>(rows) * card_h + static_cast<float>(rows - 1) * gap;
    const ImVec2 bar_lo(0.0f, disp.y - bar_h);
    b.dl->AddRectFilledMultiColor(bar_lo, disp, IM_COL32(12, 15, 21, 170), IM_COL32(12, 15, 21, 170), COL_BAR_BG,
                                  COL_BAR_BG);
    b.dl->AddLine(bar_lo, ImVec2(disp.x, bar_lo.y), fade(COL_BRASS, 0.7f), 1.5f * s);

    float x[CARD_COUNT];
    float row_x[CARD_COUNT];
    for (int r = 0; r < rows; ++r) {
        row_x[r] = pad + fmaxf(0.0f, (avail - row_used[r]) * 0.5f);
    }
    for (int i = 0; i < CARD_COUNT; ++i) {
        if (row_of[i] < 0) {
            continue;
        }
        x[i] = row_x[row_of[i]];
        row_x[row_of[i]] += w[i] + gap;
        const float top = bar_lo.y + pad + static_cast<float>(row_of[i]) * (card_h + gap);
        const ImVec2 lo(x[i], top);
        const ImVec2 hi(x[i] + w[i], top + card_h);
        switch (i) {
        case CARD_STATUS:
            if (m->range) {
                range_status_card(b, m, lo, hi);
            } else {
                status_card(b, m, lo, hi);
            }
            break;
        case CARD_CARGO:
            if (m->range) {
                range_stone_card(b, m, lo, hi);
            } else {
                cargo_card(b, m->cargo, lo, hi);
            }
            break;
        case CARD_AIM:
            aim_card(b, m, lo, hi);
            break;
        case CARD_SHOT:
            shot_card(b, m, lo, hi);
            break;
        case CARD_MAP:
            map_card(b, m, lo, hi);
            break;
        }
    }
}

/* Victory (reward breakdown) or run over (summary): centered over a dimmed screen, styled like the bar's cards. */
static void result_overlay(const HudModel *m) {
    if (m->state != MATCH_WON && m->state != MATCH_LOST) {
        return;
    }
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    Bar b;
    b.s = 1.25f * layout_scale(disp); /* a step larger than the bar */
    b.f = 16.0f * b.s;
    b.dl = ImGui::GetForegroundDrawList();
    const float s = b.s;
    const bool won = m->state == MATCH_WON;
    const ImU32 accent = state_color(m->state);
    const float row = b.f + 7.0f * s;
    /* header + reward lines + run total, or two lines on ramming + run total, or best + islands + score */
    const int rows = won ? (m->rammed ? 3 : m->reward_count + 2) : 3;

    b.dl->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(0, 0, 0, 90));
    const ImVec2 size(fminf(460.0f * s, disp.x - 32.0f), 170.0f * s + static_cast<float>(rows) * row);
    const ImVec2 lo(floorf((disp.x - size.x) * 0.5f), floorf(fmaxf(16.0f, disp.y * 0.4f - size.y * 0.5f)));
    const ImVec2 hi = lo + size;
    const float cx = (lo.x + hi.x) * 0.5f;
    b.dl->AddRectFilled(lo, hi, COL_CARD | IM_COL32_A_MASK, 8.0f * s);
    b.dl->PushClipRect(lo, ImVec2(hi.x, lo.y + 4.0f * s), true); /* accent band: top of the rounded panel */
    b.dl->AddRectFilled(lo, hi, accent, 8.0f * s);
    b.dl->PopClipRect();
    b.dl->AddRect(lo, hi, fade(accent, 0.8f), 8.0f * s, 1.5f * s);

    char title[32];
    if (won) {
        snprintf(title, sizeof title, "ISLAND %d CLEARED", m->run ? m->run->island : 1);
    } else {
        snprintf(title, sizeof title, "RUN OVER");
    }
    float y = lo.y + 20.0f * s;
    put(b, s_font_title, b.f * 0.85f, ImVec2(cx, y), COL_BRASS, title, 0.5f);
    if (won && m->run && run_tier(m->run) > 1) {
        snprintf(title, sizeof title, "TIER %d  x%.1f", run_tier(m->run), static_cast<double>(run_tier_multiplier(m->run)));
        put(b, s_font_title, b.f * 0.75f, ImVec2(hi.x - 20.0f * s, y), COL_GOLD, title, 1.0f);
    }
    y += b.f * 0.85f + 8.0f * s;
    const float big = b.f * 2.4f;
    put(b, s_font_body, big, ImVec2(cx, y), accent, state_title(m->state), 0.5f);
    y += big + 4.0f * s;
    const char *reason = won ? (m->rammed ? "You rammed the castle down." : "The castle has fallen.")
                             : (m->lose_reason == LOSE_SUNK ? "Your trebuchet sank." : "Out of stones.");
    put(b, s_font_body, b.f, ImVec2(cx, y), COL_TEXT, reason, 0.5f);
    y += b.f + 12.0f * s;
    b.dl->AddLine(ImVec2(lo.x + 24.0f * s, y), ImVec2(hi.x - 24.0f * s, y), COL_CARD_EDGE, 1.0f * s);
    y += 10.0f * s;

    /* Two right-aligned numeric columns: Scrap and score. */
    const float left = lo.x + 28.0f * s;
    const float col_scrap = hi.x - 120.0f * s;
    const float col_score = hi.x - 28.0f * s;
    char buf[48];
    if (won && m->rammed) {
        put(b, s_font_body, b.f, ImVec2(cx, y), COL_GOLD, "No Scrap or score for ramming.", 0.5f);
        y += row;
        put(b, s_font_body, b.f, ImVec2(cx, y), COL_DIM, "Shoot it down to get paid.", 0.5f);
        y += row;
    }
    if (won && !m->rammed) {
        put(b, s_font_title, b.f * 0.7f, ImVec2(col_scrap, y), COL_DIM, "SCRAP", 1.0f);
        put(b, s_font_title, b.f * 0.7f, ImVec2(col_score, y), COL_DIM, "SCORE", 1.0f);
        y += b.f * 0.7f + 8.0f * s;
        for (int i = 0; i < m->reward_count; ++i) {
            const RewardLine &l = m->rewards[i];
            const float lw = put(b, s_font_body, b.f, ImVec2(left, y), COL_TEXT, REWARDS[l.id].label);
            if (l.count > 1) {
                snprintf(buf, sizeof buf, "x%d", l.count);
                put(b, s_font_mono, b.f * 0.85f, ImVec2(left + lw + 8.0f * s, y + b.f * 0.1f), COL_DIM, buf);
            }
            snprintf(buf, sizeof buf, "+%d", l.scrap);
            put(b, s_font_mono, b.f, ImVec2(col_scrap, y), COL_GOLD, buf, 1.0f);
            snprintf(buf, sizeof buf, "+%d", l.score);
            put(b, s_font_mono, b.f, ImVec2(col_score, y), COL_DIM, buf, 1.0f);
            y += row;
        }
    }
    if (won && m->run) {
        put(b, s_font_title, b.f * 0.85f, ImVec2(left, y + b.f * 0.1f), COL_BRASS, "RUN TOTAL");
        snprintf(buf, sizeof buf, "%d", m->run->scrap);
        put(b, s_font_mono, b.f, ImVec2(col_scrap, y), COL_GOLD, buf, 1.0f);
        snprintf(buf, sizeof buf, "%d", m->run->score);
        put(b, s_font_mono, b.f, ImVec2(col_score, y), COL_TEXT, buf, 1.0f);
    } else if (!won && m->run) {
        if (m->best_flags & (BEST_ENDLESS_ISLAND | BEST_ENDLESS_SCORE)) {
            const char *nb = (m->best_flags & BEST_ENDLESS_SCORE) ? "NEW BEST ENDLESS SCORE!" : "NEW BEST ENDLESS ISLAND!";
            put(b, s_font_title, b.f * 0.85f, ImVec2(cx, y - 6.0f * s), COL_GOLD, nb, 0.5f);
            y += b.f + 4.0f * s;
        }
        put(b, s_font_body, b.f, ImVec2(left, y), COL_DIM, "Islands cleared");
        snprintf(buf, sizeof buf, "%d", m->run->island - 1);
        put(b, s_font_mono, b.f, ImVec2(col_score, y), COL_TEXT, buf, 1.0f);
        y += row;
        put(b, s_font_body, b.f, ImVec2(left, y), COL_DIM, "Final score");
        snprintf(buf, sizeof buf, "%d", m->run->score);
        put(b, s_font_mono, b.f, ImVec2(col_score, y), COL_GOLD, buf, 1.0f);
    }

    const char *action = won ? "to the workshop" : "new run    Esc: menu";
    const float kw = fmaxf(text_w(s_font_mono, b.f * 0.8f, "R") + 8.0f * s, b.f * 0.8f + 4.0f * s);
    const float hint_w = kw + 5.0f * s + text_w(s_font_body, b.f * 0.8f, action);
    key_hint(b, ImVec2(cx - hint_w * 0.5f, hi.y - b.f * 0.8f - 20.0f * s), "R", action);
}

/* ---- Workshop: between islands, spend Scrap on upgrades (mouse-driven ImGui window) ---- */

static ImVec4 col4(ImU32 c) {
    return ImGui::ColorConvertU32ToFloat4(c);
}

/* One upgrade track: level pips, total effect, per-level benefit/drawback, next cost, Buy +1 / Remove -1. */
/* Workshop and menu windows: slate panel, brass border, brass buttons. Pair with pop_panel_style. */
static void push_panel_style(float s) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, col4(COL_CARD | IM_COL32_A_MASK));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col4(IM_COL32(18, 22, 30, 255)));
    ImGui::PushStyleColor(ImGuiCol_Border, col4(fade(COL_BRASS, 0.8f)));
    ImGui::PushStyleColor(ImGuiCol_Text, col4(COL_TEXT));
    ImGui::PushStyleColor(ImGuiCol_Button, col4(IM_COL32(70, 56, 32, 255)));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col4(IM_COL32(120, 92, 46, 255)));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col4(IM_COL32(160, 122, 58, 255)));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, col4(COL_SOCKET));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, col4(COL_BRASS));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, col4(COL_GOLD));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * s, 16.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f * s, 8.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 5.0f * s));
}

static void pop_panel_style(void) {
    ImGui::PopStyleVar(7);
    ImGui::PopStyleColor(10);
}

static const ImGuiWindowFlags PANEL_FLAGS = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;

static void upgrade_card(const Run *r, int id, ImVec2 size, float s, HudActions *act) {
    const UpgradeInfo &u = UPGRADES[id];
    const UpgradeId uid = static_cast<UpgradeId>(id);
    const int level = r->level[id];
    ImGui::PushStyleColor(ImGuiCol_Border, col4(level > 0 ? COL_GOLD : COL_CARD_EDGE));
    ImGui::PushID(id);
    ImGui::BeginChild("card", size, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
    ImDrawList *dl = ImGui::GetWindowDrawList();

    ImGui::PushFont(s_font_body, 17.0f * s);
    ImGui::TextUnformatted(u.name);
    ImGui::PopFont();
    /* Level pips, right-aligned on the name row. */
    {
        const float pr = 4.0f * s;
        const float step = 2.0f * pr + 4.0f * s;
        const ImVec2 row = ImGui::GetItemRectMin();
        const float h = ImGui::GetItemRectSize().y;
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (int k = 0; k < u.max_level; ++k) {
            const ImVec2 c(right - pr - static_cast<float>(u.max_level - 1 - k) * step, row.y + h * 0.5f);
            if (k < level) {
                dl->AddCircleFilled(c, pr, k >= level - r->this_visit[id] ? COL_GOLD : COL_BRASS);
            } else {
                dl->AddCircleFilled(c, pr, COL_SOCKET);
            }
            dl->AddCircle(c, pr, COL_SOCKET_RIM, 0, 1.0f * s);
        }
    }

    ImGui::PushFont(s_font_body, 15.0f * s);
    if (level > 0) {
        char total[48];
        snprintf(total, sizeof total, u.total_fmt, static_cast<double>(u.total_per_level * static_cast<float>(level)));
        ImGui::Text("Lv %d/%d   %s", level, u.max_level, total);
    } else {
        ImGui::TextColored(col4(COL_DIM), "Lv 0/%d   not fitted", u.max_level);
    }
    ImGui::PopFont();
    ImGui::PushFont(s_font_body, 14.0f * s);
    ImGui::TextColored(col4(IM_COL32(120, 210, 120, 255)), "+ %s", u.per_level);
    ImGui::TextColored(col4(IM_COL32(230, 110, 100, 255)), "- %s", u.drawback);
    ImGui::PopFont();
    ImGui::PushFont(s_font_mono, 14.0f * s);
    ImGui::TextColored(col4(COL_DIM), "Mass +%d", u.mass_per_level);
    ImGui::SameLine();
    char price[24];
    const int cost = run_next_cost(r, uid);
    if (cost > 0) {
        snprintf(price, sizeof price, "%d Scrap", cost);
    } else {
        snprintf(price, sizeof price, "MAX");
    }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(price).x);
    ImGui::TextColored(col4(COL_GOLD), "%s", price);
    ImGui::PopFont();

    /* Buttons pinned to the card's bottom edge; Remove appears beside Buy for levels bought this visit. */
    const float bh = ImGui::GetFrameHeight();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - bh);
    const bool removable = r->this_visit[id] > 0;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 bsize(removable ? (avail - gap) * 0.5f : avail, 0.0f);
    const RunBuyBlock why = run_buy_block(r, uid);
    char label[32];
    if (why == RUN_BUY_OK) {
        if (ImGui::Button("Buy +1", bsize)) {
            act->buy = id;
        }
    } else {
        if (why == RUN_BUY_MAX) {
            snprintf(label, sizeof label, "Max level");
        } else if (why == RUN_BUY_SCRAP) {
            snprintf(label, sizeof label, "Need %d", cost);
        } else {
            snprintf(label, sizeof label, "Too heavy");
        }
        ImGui::BeginDisabled();
        ImGui::Button(label, bsize);
        ImGui::EndDisabled();
    }
    if (removable) {
        ImGui::SameLine();
        snprintf(label, sizeof label, "Remove -1");
        if (ImGui::Button(label, bsize)) {
            act->refund = id;
        }
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleColor();
}

static void workshop_window(const HudModel *m, HudActions *act) {
    const Run *r = m->run;
    if (!r) {
        return;
    }
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float s = layout_scale(disp);
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(6, 8, 12, 170));

    const int cols = disp.x < 640.0f ? 2 : 3;
    const float width = fminf(cols == 3 ? 780.0f * s : 520.0f * s, disp.x - 24.0f);
    ImGui::SetNextWindowPos(disp * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, disp.y - 24.0f)); /* scrolls when short */
    push_panel_style(s);
    if (ImGui::Begin("Workshop", nullptr, PANEL_FLAGS)) {
        ImGui::PushFont(s_font_title, 15.0f * s);
        ImGui::TextColored(col4(COL_BRASS), "WORKSHOP");
        ImGui::SameLine();
        ImGui::TextColored(col4(COL_DIM), "  island %d cleared", r->island);
        ImGui::PopFont();

        ImGui::PushFont(s_font_body, 16.0f * s);
        ImGui::TextColored(col4(COL_DIM), "Scrap");
        ImGui::SameLine();
        ImGui::PushFont(s_font_mono, 20.0f * s);
        ImGui::TextColored(col4(COL_GOLD), "%d", r->scrap);
        ImGui::PopFont();
        ImGui::SameLine(0.0f, 28.0f * s);
        ImGui::TextColored(col4(COL_DIM), "Score");
        ImGui::SameLine();
        ImGui::PushFont(s_font_mono, 20.0f * s);
        ImGui::Text("%d", r->score);
        ImGui::PopFont();

        /* Equipment mass meter: one segment per unit of chassis capacity. */
        ImGui::SameLine(0.0f, 28.0f * s);
        const int used = run_mass_used(r);
        const int cap = run_mass_capacity(r);
        ImGui::TextColored(col4(COL_DIM), "Equipment %d / %d", used, cap);
        ImGui::SameLine();
        const ImVec2 p = ImGui::GetCursorScreenPos() + ImVec2(0.0f, 4.0f * s);
        const float seg_w = (cap > 10 ? 9.0f : 14.0f) * s;
        const float seg_h = ImGui::GetTextLineHeight() - 6.0f * s;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < cap; ++i) {
            const ImVec2 a(p.x + static_cast<float>(i) * (seg_w + 3.0f * s), p.y);
            dl->AddRectFilled(a, a + ImVec2(seg_w, seg_h), i < used ? COL_BRASS : COL_SOCKET, 2.0f * s);
            dl->AddRect(a, a + ImVec2(seg_w, seg_h), COL_SOCKET_RIM, 2.0f * s);
        }
        ImGui::Dummy(ImVec2(static_cast<float>(cap) * (seg_w + 3.0f * s), seg_h));
        ImGui::PopFont();
        ImGui::Spacing();

        const ImGuiStyle &st = ImGui::GetStyle();
        const float card_w = (ImGui::GetContentRegionAvail().x - st.ItemSpacing.x * static_cast<float>(cols - 1)) /
                             static_cast<float>(cols);
        const ImVec2 card_size(card_w, 168.0f * s);
        for (int i = 0; i < UPG_COUNT; ++i) {
            if (i % cols != 0) {
                ImGui::SameLine();
            }
            upgrade_card(r, i, card_size, s, act);
        }

        ImGui::Spacing();
        if (m->next_castle && m->next_castle->count > 0) {
            /* The next island starts a new tier: show how its castle grows. */
            ImGui::PushFont(s_font_title, 14.0f * s);
            ImGui::TextColored(col4(COL_BRASS), "NEXT CASTLE  |  TIER %d", run_tier(r) + 1);
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::PushFont(s_font_body, 14.0f * s);
            char grow[160];
            int n = 0;
            for (int i = 0; i < m->next_castle->count && n < static_cast<int>(sizeof grow) - 32; ++i) {
                n += snprintf(grow + n, sizeof grow - static_cast<size_t>(n), "%s+ %s", i ? "   " : "",
                              CASTLE_MUTATION_LABELS[m->next_castle->applied[i]]);
            }
            ImGui::TextColored(col4(IM_COL32(230, 150, 110, 255)), "%s", grow);
            ImGui::PopFont();
        }
        ImGui::PushFont(s_font_body, 14.0f * s);
        ImGui::TextColored(col4(COL_DIM), "Levels bought this visit can be removed. Unspent Scrap carries over.");
        ImGui::PopFont();
        ImGui::PushFont(s_font_body, 17.0f * s);
        char sail[48];
        snprintf(sail, sizeof sail, "Sail to island %d  (Enter)", r->island + 1);
        const float bw = ImGui::CalcTextSize(sail).x + 2.0f * st.FramePadding.x + 20.0f * s;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw);
        if (ImGui::Button(sail, ImVec2(bw, 0.0f))) {
            act->sail = true;
        }
        ImGui::PopFont();
    }
    ImGui::End();
    pop_panel_style();
}

/* ---- Main menu, pause menu, Options, campaign complete ---- */


/* A menu panel of the given width, centered at x_frac of the screen width; returns whether its contents
 * should be drawn (call end_menu either way). */
static bool begin_menu(const char *id, float width, float dim, float x_frac = 0.5f) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float s = layout_scale(disp);
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), disp, IM_COL32(6, 8, 12, static_cast<int>(dim)));
    const float w = fminf(width * s, disp.x - 24.0f);
    const float x = fminf(fmaxf(disp.x * x_frac, 12.0f + 0.5f * w), disp.x - 12.0f - 0.5f * w);
    ImGui::SetNextWindowPos(ImVec2(x, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(fminf(width * s, disp.x - 24.0f), 0.0f),
                                        ImVec2(fminf(width * s, disp.x - 24.0f), disp.y - 24.0f));
    push_panel_style(s);
    return ImGui::Begin(id, nullptr, PANEL_FLAGS);
}

static void end_menu(void) {
    ImGui::End();
    pop_panel_style();
}

static void centered_text(ImFont *font, float size, ImU32 col, const char *text) {
    ImGui::PushFont(font, size);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 0.5f * (ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text).x));
    ImGui::TextColored(col4(col), "%s", text);
    ImGui::PopFont();
}

static bool wide_button(const char *label, float s) {
    ImGui::PushFont(s_font_body, 18.0f * s);
    bool pressed = ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f));
    ImGui::PopFont();
    return pressed;
}

static void bests_footer(const Bests *b, float s) {
    if (!b) {
        return;
    }
    char line[96];
    ImGui::Spacing();
    ImGui::Separator();
    if (b->campaign_clears > 0) {
        snprintf(line, sizeof line, "Campaign best %d   |   cleared %dx", b->campaign_best_score, b->campaign_clears);
    } else {
        snprintf(line, sizeof line, "Campaign: not yet cleared");
    }
    centered_text(s_font_body, 14.0f * s, COL_DIM, line);
    if (b->endless_best_island > 0) {
        snprintf(line, sizeof line, "Endless best: island %d   |   %d", b->endless_best_island, b->endless_best_score);
    } else {
        snprintf(line, sizeof line, "Endless: no runs yet");
    }
    centered_text(s_font_body, 14.0f * s, COL_DIM, line);
}

static void options_window(HudActions *act) {
    Settings *st = act->settings;
    if (!s_options_open || !st) {
        return;
    }
    const float s = layout_scale(ImGui::GetIO().DisplaySize);
    if (begin_menu("Options", 460.0f, 0.0f)) {
        centered_text(s_font_title, 18.0f * s, COL_BRASS, "OPTIONS");
        ImGui::PushFont(s_font_body, 15.0f * s);
        ImGui::PushItemWidth(-160.0f * s);
        ImGui::SeparatorText("Controls");
        ImGui::SliderFloat("Orbit sensitivity", &st->orbit_sensitivity, 0.25f, 3.0f, "%.2fx");
        ImGui::Checkbox("Invert vertical orbit", &st->invert_orbit_y);
        ImGui::SliderFloat("Zoom speed", &st->zoom_speed, 0.25f, 3.0f, "%.2fx");
        ImGui::SeparatorText("Display");
        ImGui::Checkbox("Fullscreen", &st->fullscreen);
        ImGui::SliderFloat("UI scale", &st->ui_scale, 0.75f, 1.5f, "%.2fx");
        ImGui::Checkbox("Show shot graph at start (G toggles)", &st->show_shot_graph);
        ImGui::SeparatorText("Audio");
        ImGui::SliderFloat("Master volume", &st->master_volume, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Effects volume", &st->sfx_volume, 0.0f, 1.0f, "%.2f");
        ImGui::PopItemWidth();
        ImGui::PopFont();
        ImGui::Spacing();
        if (wide_button("Done", s) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            s_options_open = false;
            act->settings_changed = true;
        }
    }
    end_menu();
}

static void main_menu(const HudModel *m, HudActions *act) {
    if (s_options_open) {
        options_window(act);
        return;
    }
    const float s = layout_scale(ImGui::GetIO().DisplaySize);
    if (begin_menu("Main menu", 380.0f, 40.0f, 0.27f)) { /* left, so the castle shows */
        ImGui::Spacing();
        centered_text(s_font_title, 40.0f * s, COL_BRASS, "TREBUCHET");
        centered_text(s_font_body, 15.0f * s, COL_DIM, "Collect stones. Topple the keep. Grow stronger.");
        ImGui::Spacing();
        ImGui::Spacing();
        char label[48];
        snprintf(label, sizeof label, "New Campaign  (%d islands)", RUN_CAMPAIGN_ISLANDS);
        if (wide_button(label, s)) {
            act->new_campaign = true;
        }
        if (wide_button("Endless", s)) {
            act->new_endless = true;
        }
        if (wide_button("Range  (test a build)", s)) {
            act->new_range = true;
        }
        if (wide_button("Options", s)) {
            s_options_open = true;
        }
        if (!m->web && wide_button("Quit", s)) {
            act->quit = true;
        }
        bests_footer(m->bests, s);
    }
    end_menu();
}

static void pause_menu(const HudModel *m, HudActions *act) {
    if (s_options_open) {
        options_window(act);
        return;
    }
    const float s = layout_scale(ImGui::GetIO().DisplaySize);
    if (begin_menu("Paused", 340.0f, 120.0f)) {
        centered_text(s_font_title, 22.0f * s, COL_BRASS, "PAUSED");
        if (m->range) {
            centered_text(s_font_body, 14.0f * s, COL_DIM, "Range");
        } else if (m->run) {
            char line[64];
            snprintf(line, sizeof line, "%s  |  island %d  |  score %d", m->run->mode == RUN_ENDLESS ? "Endless" : "Campaign",
                     m->run->island, m->run->score);
            centered_text(s_font_body, 14.0f * s, COL_DIM, line);
        }
        ImGui::Spacing();
        if (wide_button("Resume  (Esc)", s)) {
            act->resume = true;
        }
        if (wide_button("Options", s)) {
            s_options_open = true;
        }
        if (wide_button(m->range ? "Leave range" : "Abandon run", s)) {
            act->abandon = true;
        }
        if (!m->web && wide_button("Quit game", s)) {
            act->quit = true;
        }
    }
    end_menu();
}

static void campaign_complete_window(const HudModel *m, HudActions *act) {
    const float s = layout_scale(ImGui::GetIO().DisplaySize);
    if (begin_menu("Campaign complete", 420.0f, 110.0f)) {
        ImGui::Spacing();
        centered_text(s_font_title, 15.0f * s, COL_BRASS, "CAMPAIGN COMPLETE");
        centered_text(s_font_body, 34.0f * s, IM_COL32(120, 220, 120, 255), "VICTORY");
        char line[64];
        snprintf(line, sizeof line, "%d islands conquered", RUN_CAMPAIGN_ISLANDS);
        centered_text(s_font_body, 16.0f * s, COL_TEXT, line);
        if (m->run) {
            snprintf(line, sizeof line, "Score %d   |   Scrap %d", m->run->score, m->run->scrap);
            centered_text(s_font_mono, 18.0f * s, COL_GOLD, line);
        }
        if (m->best_flags & BEST_CAMPAIGN_SCORE) {
            centered_text(s_font_title, 15.0f * s, COL_GOLD, "NEW BEST CAMPAIGN SCORE!");
        }
        ImGui::Spacing();
        if (wide_button("Keep going: endless  (Enter)", s)) {
            act->keep_going = true;
        }
        if (wide_button("Main menu", s)) {
            act->to_menu = true;
        }
    }
    end_menu();
}

/* Range: sandbox build levels, stone mass and distances, top left. */
static void range_panel(const HudModel *m, HudActions *act) {
    if (!m->range || !act->range_build || !act->range_mass) {
        return;
    }
    const float s = layout_scale(ImGui::GetIO().DisplaySize);
    ImGui::SetNextWindowPos(ImVec2(MARGIN, MARGIN), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(300.0f * s, 0.0f));
    push_panel_style(s);
    if (ImGui::Begin("Range", nullptr, PANEL_FLAGS)) {
        ImGui::PushFont(s_font_title, 15.0f * s);
        ImGui::TextColored(col4(COL_BRASS), "RANGE");
        ImGui::PopFont();
        ImGui::PushFont(s_font_body, 14.0f * s);
        ImGui::TextColored(col4(COL_DIM), "Markers every %.0f m.", static_cast<double>(RANGE_MARKER_STEP));
        ImGui::PushItemWidth(-130.0f * s);
        ImGui::SliderFloat("Stone (Q/E)", act->range_mass, RANGE_MASS_MIN, RANGE_MASS_MAX, "%.0f kg");
        ImGui::SeparatorText("Build (rebuilds the rig)");
        for (int i = 0; i < UPG_COUNT; ++i) {
            ImGui::SliderInt(UPGRADES[i].name, &act->range_build->level[i], 0, UPGRADES[i].max_level);
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                act->range_rebuild = true;
            }
        }
        ImGui::PopItemWidth();
        ImGui::PopFont();
        if (ImGui::Button("Reset field  (R)")) {
            act->range_reset = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Main menu")) {
            act->abandon = true;
        }
    }
    ImGui::End();
    pop_panel_style();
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
        ImGui::SameLine();
        ImGui::TextDisabled("  G: hide");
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
        ImGui::SeparatorText("Run");
        if (m->run) {
            ImGui::Text("Island %d  tier %d  castle D %.2f  seed %u", m->run->island, run_tier(m->run),
                        static_cast<double>(castle_difficulty(&m->run->castle)), m->run->castle_seed);
        }
        ImGui::SliderInt("Tier", &d->tier_input, 1, 8);
        ImGui::InputInt("Castle seed", &d->castle_seed_input);
        if (ImGui::Button("Jump to tier")) {
            d->jump_tier = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("+500 Scrap")) {
            d->add_scrap = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Win island")) {
            d->force_win = true;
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

void hud_frame(const HudModel *m, HudDebug *debug, HudActions *act) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    s_ui_scale = m->settings ? m->settings->ui_scale : 1.0f;
    if (m->world_error) {
        error_overlay();
    } else if (m->screen == HUD_SCREEN_MENU) {
        main_menu(m, act);
    } else if (m->paused) {
        pause_menu(m, act);
    } else if (m->workshop) {
        workshop_window(m, act);
    } else {
        if (m->cargo) {
            if (m->cargo->count > s_prev_cargo) {
                s_flash = FLASH_SECONDS;
            }
            s_prev_cargo = m->cargo->count;
        }
        s_flash = fmaxf(s_flash - ImGui::GetIO().DeltaTime, 0.0f);
        bottom_bar(m);
        stone_labels(m);
        range_tags(m);
        range_panel(m, act);
        if (m->show_shot_graph) {
            shot_graph_window(m);
        }
        if (m->campaign_complete) {
            campaign_complete_window(m, act);
        } else {
            result_overlay(m);
        }
    }
    debug_window(m, debug);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

} // extern "C"
