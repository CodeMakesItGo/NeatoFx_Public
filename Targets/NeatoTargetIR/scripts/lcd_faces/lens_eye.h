// =============================================================================
// LENS EYE — LCD face for the GC9A01 240x240 round display
// =============================================================================
// A camera-lens eye (black lens body, grey barrel ring, black pupil, white
// glare on the front glass) that:
//   - glimmers: every few seconds a sparkle sweeps along the main glare streak
//   - closes like a camera aperture on a hit (7-blade iris), holds shut while
//     the hit runs, then opens again
//
// Used by scripts/hit_script_lens_eye.yaml. Everything is drawn with display primitives —
// no bitmaps — so it costs no flash for images.
//
// Speed: the face is drawn in full only once (on entry / re-enable). Animation
// frames redraw just the region that changes, clipped with start_clipping(), so
// the ILI9xxx driver only flushes that rectangle over SPI — never the whole
// 240x240 frame that stalls the LED animation (see the display comment in
// boards/rev3_lcd_1_1.yaml).
//
// Colours are picked from what the panel's 8-bit (RGB332) palette can show:
// 3 bits red/green, 2 bits blue, so the greys lean slightly blue — which suits
// a lens.
// =============================================================================
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace lens_eye {

using esphome::Color;
using esphome::display::Rect;

// ── Geometry (240x240, centre 120,120) ──────────────────────────────────────
static const int CX = 120, CY = 120;
static const int R_RIM = 118;      // edge of the lens body
static const int R_OUT = 88;       // outer edge of the grey barrel ring
static const int R_IN  = 56;       // inner edge of the ring = aperture radius
static const int BLADES = 7;       // iris blades

// Main glare streak on the front glass, upper right (angles in radians,
// screen coords: 0 = right, negative = up).
static const float GLARE_R  = 102.0f;
static const float GLARE_A0 = -78.0f * M_PI / 180.0f;
static const float GLARE_A1 = -18.0f * M_PI / 180.0f;

// ── Timing (ms) ─────────────────────────────────────────────────────────────
static const uint32_t CLOSE_MS        = 350;   // aperture snaps shut
static const uint32_t OPEN_MS         = 650;   // and eases back open
static const uint32_t GLIMMER_MS      = 1100;  // one sparkle sweep
static const uint32_t GLIMMER_GAP_MS  = 3500;  // pause between sweeps...
static const uint32_t GLIMMER_JITTER  = 2500;  // ...plus up to this much random

// ── Palette (RGB332-exact values) ───────────────────────────────────────────
inline Color black()      { return Color(0, 0, 0); }
inline Color white()      { return Color(255, 255, 255); }
inline Color rim()        { return Color(73, 73, 85); }
inline Color ring()       { return Color(146, 146, 170); }
inline Color ring_dark()  { return Color(73, 73, 85); }
inline Color ring_light() { return Color(219, 219, 255); }
inline Color blade()      { return Color(73, 73, 85); }
inline Color blade_edge() { return Color(182, 182, 170); }

// Regions the animations redraw
inline Rect aperture_box() { return Rect(CX - R_IN - 2, CY - R_IN - 2, 2 * R_IN + 5, 2 * R_IN + 5); }
inline Rect glare_box()    { return Rect(112, 0, 128, 122); }
inline Rect full_box()     { return Rect(0, 0, 240, 240); }

inline bool overlaps(const Rect &r, int x0, int y0, int x1, int y1) {
  return !(x1 < r.x || y1 < r.y || x0 >= r.x + r.w || y0 >= r.y + r.h);
}
inline bool circle_visible(const Rect &r, int cx, int cy, int rad) {
  return overlaps(r, cx - rad, cy - rad, cx + rad, cy + rad);
}

// A tapered brush stroke along an arc: thin at both ends, wmax in the middle.
template<typename D>
void brush_arc(D &it, const Rect &clip, float r, float a0, float a1, float wmin, float wmax, Color c) {
  int steps = std::max(2, (int) (std::fabs(a1 - a0) * r / 1.5f));
  for (int i = 0; i <= steps; i++) {
    float u = (float) i / steps;
    float a = a0 + (a1 - a0) * u;
    int w = (int) lroundf(wmin + (wmax - wmin) * sinf(M_PI * u));
    int x = CX + (int) lroundf(r * cosf(a));
    int y = CY + (int) lroundf(r * sinf(a));
    if (circle_visible(clip, x, y, w)) it.filled_circle(x, y, w, c);
  }
}

// Four-point star sparkle centred on (x, y), arm length len.
template<typename D>
void sparkle(D &it, int x, int y, int len, Color c) {
  if (len < 2) return;
  int w = std::max(1, len / 6);
  it.filled_triangle(x, y - len, x + w, y, x - w, y, c);
  it.filled_triangle(x, y + len, x + w, y, x - w, y, c);
  it.filled_triangle(x - len, y, x, y - w, x, y + w, c);
  it.filled_triangle(x + len, y, x, y - w, x, y + w, c);
  int d = len / 2;  // shorter diagonal arms
  it.line(x - d / 2, y - d / 2, x + d / 2, y + d / 2, c);
  it.line(x - d / 2, y + d / 2, x + d / 2, y - d / 2, c);
  it.filled_circle(x, y, std::max(1, len / 5), c);
}

// The iris. open = 1 fully open (no blades showing), 0 = shut to a pinhole.
template<typename D>
void draw_aperture(D &it, float open) {
  const float a_max = R_IN / cosf(M_PI / BLADES) + 2.0f;  // polygon clears the circle
  const float a = 2.0f + (a_max - 2.0f) * open;           // opening "radius"
  const float rot = -M_PI / 2 + (1.0f - open) * 1.1f;     // blades rotate as they close

  if (open >= 0.999f) {
    it.filled_circle(CX, CY, R_IN, black());
    return;
  }

  it.filled_circle(CX, CY, R_IN, blade());

  int vx[BLADES], vy[BLADES];
  for (int i = 0; i < BLADES; i++) {
    float ang = rot + 2.0f * M_PI * i / BLADES;
    vx[i] = CX + (int) lroundf(a * cosf(ang));
    vy[i] = CY + (int) lroundf(a * sinf(ang));
  }
  // The opening (pupil)
  for (int i = 0; i < BLADES; i++) {
    int j = (i + 1) % BLADES;
    it.filled_triangle(CX, CY, vx[i], vy[i], vx[j], vy[j], black());
  }
  // Blade seams: each side of the opening continues past its corner out to the
  // rim — that sweep of overlapping edges is what makes it read as an iris.
  for (int i = 0; i < BLADES; i++) {
    int p = (i + BLADES - 1) % BLADES;
    float dx = vx[i] - vx[p], dy = vy[i] - vy[p];
    float len = sqrtf(dx * dx + dy * dy);
    float ox = vx[i] - CX, oy = vy[i] - CY;
    if (len < 0.5f) {  // shut: polygon collapsed, use the tangent direction
      float ang = rot + 2.0f * M_PI * i / BLADES;
      dx = -sinf(ang); dy = cosf(ang); len = 1.0f;
    }
    dx /= len; dy /= len;
    // Solve |o + t*d| = R_IN for t > 0
    float b = ox * dx + oy * dy;
    float cc = ox * ox + oy * oy - (float) R_IN * R_IN;
    float disc = b * b - cc;
    if (cc >= 0 || disc < 0) continue;  // corner already outside the rim
    float t = -b + sqrtf(disc);
    int ex = vx[i] + (int) lroundf(dx * t), ey = vy[i] + (int) lroundf(dy * t);
    it.line(vx[i], vy[i], ex, ey, blade_edge());
    // 1px shadow beside the edge gives each blade a little depth
    it.line(vx[i] + (int) lroundf(-dy), vy[i] + (int) lroundf(dx),
            ex + (int) lroundf(-dy), ey + (int) lroundf(dx), black());
  }
}

// Full face, limited to `clip` (pass full_box() for everything). glimmer_u in
// [0,1) draws the sparkle at that point of its sweep; < 0 draws none.
template<typename D>
void draw_face(D &it, const Rect &clip, float open, float glimmer_u = -1.0f) {
  it.start_clipping(clip);
  it.filled_rectangle(clip.x, clip.y, clip.w, clip.h, black());

  // Lens body edge
  if (circle_visible(clip, CX, CY, R_RIM)) it.filled_ring(CX, CY, R_RIM - 3, R_RIM, rim());

  // Grey barrel ring, darker bevel inside, light sheen upper left
  if (circle_visible(clip, CX, CY, R_OUT)) {
    it.filled_ring(CX, CY, R_IN, R_OUT, ring());
    it.filled_ring(CX, CY, R_IN, R_IN + 6, ring_dark());
    it.circle(CX, CY, R_OUT, ring_dark());
    brush_arc(it, clip, (R_IN + R_OUT) / 2.0f + 4, -165 * M_PI / 180, -110 * M_PI / 180, 1, 4, ring_light());
  }

  // Iris / pupil
  if (circle_visible(clip, CX, CY, R_IN)) draw_aperture(it, open);

  // Glare on the front glass — drawn last, it sits over the blades too.
  brush_arc(it, clip, GLARE_R, GLARE_A0, GLARE_A1, 1, 7, white());
  brush_arc(it, clip, GLARE_R, -98 * M_PI / 180, -88 * M_PI / 180, 1, 3, white());
  // The white "smile" inside the ring, lower left, with its little hook
  brush_arc(it, clip, R_IN - 8, 115 * M_PI / 180, 168 * M_PI / 180, 1, 3.5f, white());
  brush_arc(it, clip, R_IN - 13, 168 * M_PI / 180, 182 * M_PI / 180, 1, 2, white());

  // Glimmer: a sparkle sweeping along the streak, swelling then fading
  if (glimmer_u >= 0.0f && glimmer_u < 1.0f) {
    float e = glimmer_u * glimmer_u * (3 - 2 * glimmer_u);  // smoothstep
    float ang = GLARE_A0 + (GLARE_A1 - GLARE_A0) * e;
    float swell = sinf(M_PI * glimmer_u);
    // brighten / thicken the streak around the hotspot
    float span = 9.0f * M_PI / 180.0f;
    brush_arc(it, clip, GLARE_R, ang - span, ang + span, 2, 7 + 3 * swell, white());
    int x = CX + (int) lroundf(GLARE_R * cosf(ang));
    int y = CY + (int) lroundf(GLARE_R * sinf(ang));
    sparkle(it, x, y, (int) lroundf(4 + 14 * swell), white());
  }

  it.end_clipping();
}

// ── Animation state ─────────────────────────────────────────────────────────
struct State {
  bool drawn = false;        // full face painted since entry
  bool last_hit = false;
  float open = 1.0f, from = 1.0f, to = 1.0f;
  uint32_t anim_t0 = 0, anim_ms = 1;
  bool glimmer = false;
  uint32_t glimmer_t0 = 0, next_glimmer = 0;
};
inline State &state() { static State s; return s; }

// True while something is moving — scripts/hit_script_lens_eye.yaml polls this to run the
// display faster than its normal 100 ms tick, for a smooth aperture and sparkle.
inline bool animating() {
  State &s = state();
  return s.drawn && (s.open != s.to || s.glimmer);
}

// Call once per display update. hit = the target's hit_processing flag;
// force = repaint everything (entry / re-enabled).
template<typename D>
void frame(D &it, bool hit, bool force, uint32_t now) {
  State &s = state();

  if (force || !s.drawn) {
    s.drawn = true;
    s.last_hit = hit;
    s.open = s.from = s.to = hit ? 0.0f : 1.0f;
    s.glimmer = false;
    s.next_glimmer = now + 1500;
    draw_face(it, full_box(), s.open);
    return;
  }

  // Hit started / ended: aim the iris at shut / open from wherever it is now
  if (hit != s.last_hit) {
    s.last_hit = hit;
    s.from = s.open;
    s.to = hit ? 0.0f : 1.0f;
    s.anim_t0 = now;
    s.anim_ms = hit ? CLOSE_MS : OPEN_MS;
  }

  // A hit interrupts a sparkle: clean the glare area once
  if (s.glimmer && (hit || s.open != 1.0f)) {
    s.glimmer = false;
    draw_face(it, glare_box(), s.open);
  }

  if (s.open != s.to) {
    float u = (float) (now - s.anim_t0) / s.anim_ms;
    if (u >= 1.0f) {
      s.open = s.to;
    } else {
      // closing: accelerate into the snap; opening: ease out
      float e = hit ? u * u : 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
      s.open = s.from + (s.to - s.from) * e;
    }
    draw_face(it, aperture_box(), s.open);
    if (s.open == 1.0f) s.next_glimmer = now + 800;  // a sparkle soon after reopening
    return;
  }

  if (hit || s.open != 1.0f) return;

  // Idle, fully open: the glimmer
  if (!s.glimmer) {
    if ((int32_t) (now - s.next_glimmer) < 0) return;  // nothing to draw: no SPI traffic
    s.glimmer = true;
    s.glimmer_t0 = now;
  }
  float u = (float) (now - s.glimmer_t0) / GLIMMER_MS;
  if (u >= 1.0f) {
    s.glimmer = false;
    s.next_glimmer = now + GLIMMER_GAP_MS + (uint32_t) (rand() % GLIMMER_JITTER);
    draw_face(it, glare_box(), 1.0f);  // final clean frame
    return;
  }
  draw_face(it, glare_box(), 1.0f, u);
}

}  // namespace lens_eye
