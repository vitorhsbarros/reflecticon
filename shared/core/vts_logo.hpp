// The VTS maker's plate for the VT-branded AMS-style panels (VT Reverb RMX16, VT Delay DMX 15-80S):
// a white plate with a toothed top and bottom edge and an inner rule, and the letters V T S in
// double-outlined block capitals. Drawn as kit Path elements (SVG path data in panel millimetres),
// so the JUCE editor and the web page render it alike. Our own artwork, not the maker's logo.
#pragma once
#include "panel.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace kit {

namespace vts_detail {

struct Pt {
    float x, y;
};
using Poly = std::vector<Pt>;

// A convex polygon moved in by d on every edge (d < 0 moves it out).
inline Poly inset(const Poly& p, float d) {
    const size_t n = p.size();
    float area = 0;
    for (size_t i = 0; i < n; i++) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
    const float sgn = area > 0 ? 1.0f : -1.0f;
    struct Line {
        Pt a, dir;
    };
    std::vector<Line> lines(n);
    for (size_t i = 0; i < n; i++) {
        Pt a = p[i], b = p[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        float nx = -dy / len * sgn, ny = dx / len * sgn;   // inward normal
        lines[i] = {{a.x + nx * d, a.y + ny * d}, {dx, dy}};
    }
    Poly out(n);
    for (size_t i = 0; i < n; i++) {
        const Line& l1 = lines[(i + n - 1) % n];
        const Line& l2 = lines[i];
        float den = l1.dir.x * l2.dir.y - l1.dir.y * l2.dir.x;
        float t = ((l2.a.x - l1.a.x) * l2.dir.y - (l2.a.y - l1.a.y) * l2.dir.x) / den;
        out[i] = {l1.a.x + l1.dir.x * t, l1.a.y + l1.dir.y * t};
    }
    return out;
}

inline Poly rect(float x0, float y0, float x1, float y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

inline std::string path(const std::vector<Poly>& polys) {
    std::string s;
    char b[48];
    for (auto& p : polys) {
        for (size_t i = 0; i < p.size(); i++) {
            std::snprintf(b, sizeof b, "%s%.2f %.2f ", i == 0 ? "M" : "L", double(p[i].x), double(p[i].y));
            s += b;
        }
        s += "Z ";
    }
    return s;
}

}  // namespace vts_detail

// The plate filling x0..x1, y0..y1 (mm).
inline void add_vts_logo(PanelLayout& L, float x0, float y0, float x1, float y1) {
    using namespace vts_detail;
    using E = PanelElement;
    const uint32_t white = 0xfff2f0ea, black = 0xff111111;
    auto put = [&](const std::vector<Poly>& polys, uint32_t col) {
        E e;
        e.kind = E::Path;
        e.x = x0, e.y = y0, e.w = x1 - x0, e.h = y1 - y0;
        e.text = path(polys);
        e.colour = col;
        L.elements.push_back(std::move(e));
    };
    const float w = x1 - x0, h = y1 - y0;
    const float tooth = h * 0.09f;   // the teeth on the top and bottom edges
    const float py0 = y0 + tooth, py1 = y1 - tooth;

    // the plate and its teeth (five on top, five below)
    std::vector<Poly> plate{rect(x0, py0, x1, py1)};
    for (int i = 0; i < 5; i++) {
        const float cx = x0 + w * (0.14f + 0.18f * float(i)), tw = w * 0.07f;
        plate.push_back(rect(cx - tw / 2, y0, cx + tw / 2, py0 + 0.1f));
        plate.push_back(rect(cx - tw / 2, py1 - 0.1f, cx + tw / 2, y1));
    }
    put(plate, white);
    // the inner rule
    const float m = h * 0.07f, rule = 0.55f;
    put({rect(x0 + m, py0 + m, x1 - m, py1 - m)}, black);
    put({rect(x0 + m + rule, py0 + m + rule, x1 - m - rule, py1 - m - rule)}, white);

    // the letters in a 10 x 10 cell each, stroke 2.6, 1.6 apart
    std::vector<Poly> glyphs;
    auto R = [&](float ox, float a, float b, float c, float d) { glyphs.push_back(rect(ox + a, b, ox + c, d)); };
    const float s = 2.6f;
    // V: two strokes meeting at the foot
    glyphs.push_back({{0, 0}, {s + 0.3f, 0}, {5 + s / 2 + 0.25f, 10}, {5 - s / 2 - 0.25f, 10}});
    glyphs.push_back({{10 - s - 0.3f, 0}, {10, 0}, {5 + s / 2 + 0.25f, 10}, {5 - s / 2 - 0.25f, 10}});
    // T
    R(11.6f, 0, 0, 10, s);
    R(11.6f, 5 - s / 2, 0, 5 + s / 2, 10);
    // S, square-cornered
    R(23.2f, 0, 0, 10, s);
    R(23.2f, 0, 0, s, 5 + s / 2);
    R(23.2f, 0, 5 - s / 2, 10, 5 + s / 2);
    R(23.2f, 10 - s, 5 - s / 2, 10, 10);
    R(23.2f, 0, 10 - s, 10, 10);

    // fit the 33.2 x 10 word into the plate's inside, a little wider than tall (as block lettering)
    const float iw = w - 2 * m - 2 * rule, ih = (py1 - py0) - 2 * m - 2 * rule;
    const float ky = ih * 0.74f / 10.0f, kx = std::fmin(iw * 0.9f / 33.2f, ky * 1.5f);
    const float ox = x0 + w / 2 - 33.2f * kx / 2, oy = (py0 + py1) / 2 - 5.0f * ky;
    auto layer = [&](float d) {   // d in units of the vertical scale
        std::vector<Poly> out;
        for (auto& g : glyphs) {
            Poly q = g;
            for (auto& p : q) p = {ox + p.x * kx, oy + p.y * ky};
            out.push_back(inset(q, d * ky));
        }
        return out;
    };
    put(layer(0.0f), black);    // the outer line
    put(layer(0.42f), white);
    put(layer(0.78f), black);   // the inner line
    put(layer(1.12f), white);
}

}  // namespace kit
