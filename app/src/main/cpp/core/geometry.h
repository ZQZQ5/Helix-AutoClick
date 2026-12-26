#pragma once

#include <algorithm>
#include <cmath>

namespace helix {

struct Point {
    float x = 0;
    float y = 0;

    friend bool operator==(const Point&, const Point&) = default;
    friend Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
    friend Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
    friend Point operator*(Point a, float k) { return {a.x * k, a.y * k}; }
};

inline float dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
inline float length(Point a) { return std::sqrt(dot(a, a)); }

struct Size {
    float w = 0;
    float h = 0;

    friend bool operator==(const Size&, const Size&) = default;
};

struct Rect {
    float x = 0;
    float y = 0;
    float w = 0;
    float h = 0;

    float right() const { return x + w; }
    float bottom() const { return y + h; }
    Point center() const { return {x + w / 2, y + h / 2}; }
    bool contains(Point p) const {
        return p.x >= x && p.x < right() && p.y >= y && p.y < bottom();
    }
    Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }

    static Rect around(Point c, float w, float h) { return {c.x - w / 2, c.y - h / 2, w, h}; }
    friend bool operator==(const Rect&, const Rect&) = default;
};

struct Insets {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;

    friend bool operator==(const Insets&, const Insets&) = default;
};

// std::clamp est indéfini quand hi < lo, ce qui arrive sur de très petites fenêtres.
inline float clampSafe(float v, float lo, float hi) { return std::max(lo, std::min(v, hi)); }

inline float distanceToSegment(Point p, Point from, Point to) {
    const Point way = to - from;
    const float square = way.x * way.x + way.y * way.y;
    const Point offset = p - from;
    const float along =
        square > 0 ? clampSafe((offset.x * way.x + offset.y * way.y) / square, 0, 1) : 0;
    return length(offset - way * along);
}

}  // namespace helix
