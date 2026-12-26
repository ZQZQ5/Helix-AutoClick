#include "gfx/canvas.h"

#include <algorithm>
#include <cmath>

namespace helix {
namespace {

float saturate(float v) { return std::max(0.f, std::min(v, 1.f)); }

// Distance signée au bord, négative à l'intérieur ; un pixel de transition pour l'anticrénelage.
float edge(float distance) { return saturate(0.5f - distance); }

std::uint32_t toByte(float v) { return static_cast<std::uint32_t>(saturate(v) * 255.f + 0.5f); }

std::uint32_t mul255(std::uint32_t a, std::uint32_t b) {
    const std::uint32_t t = a * b + 128;
    return (t + (t >> 8)) >> 8;
}

std::uint32_t pack(std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t a) {
    return r | g << 8 | b << 16 | a << 24;
}

float roundRectDistance(Point p, Point center, float halfW, float halfH, float radius) {
    const float qx = std::fabs(p.x - center.x) - halfW + radius;
    const float qy = std::fabs(p.y - center.y) - halfH + radius;
    const float ox = std::max(qx, 0.f);
    const float oy = std::max(qy, 0.f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - radius;
}

float segmentDistance(Point p, Point a, Point b) {
    const Point ab = b - a;
    const float len2 = dot(ab, ab);
    const float t = len2 > 0 ? saturate(dot(p - a, ab) / len2) : 0.f;
    return length(p - (a + ab * t));
}

float cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }

}  // namespace

Canvas::Paint Canvas::premultiply(Color c) {
    return {toByte(c.r * c.a), toByte(c.g * c.a), toByte(c.b * c.a), toByte(c.a)};
}

inline void Canvas::blend(std::uint32_t& dst, const Paint& p, std::uint32_t coverage) {
    if (coverage == 0) return;
    std::uint32_t r = p.r, g = p.g, b = p.b, a = p.a;
    if (coverage != 255) {
        r = mul255(r, coverage);
        g = mul255(g, coverage);
        b = mul255(b, coverage);
        a = mul255(a, coverage);
    }
    if (a != 255) {
        const std::uint32_t d = dst;
        const std::uint32_t keep = 255 - a;
        r += mul255(d & 0xFF, keep);
        g += mul255(d >> 8 & 0xFF, keep);
        b += mul255(d >> 16 & 0xFF, keep);
        a += mul255(d >> 24, keep);
    }
    dst = pack(std::min(r, 255u), std::min(g, 255u), std::min(b, 255u), std::min(a, 255u));
}

template <class Coverage>
void Canvas::fill(Rect bounds, Color c, Coverage&& coverage) {
    const Paint paint = premultiply(c);
    if (paint.a == 0) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(bounds.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(bounds.y)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(bounds.right())));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(bounds.bottom())));
    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(y);
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = x0; x < x1; ++x) {
            blend(line[x], paint, toByte(coverage(static_cast<float>(x) + 0.5f, py)));
        }
    }
}

void Canvas::clear(Color c) {
    const Paint p = premultiply(c);
    const std::uint32_t value = pack(p.r, p.g, p.b, p.a);
    for (int y = 0; y < height_; ++y) std::fill_n(row(y), width_, value);
}

void Canvas::copy(const Layer& layer, int x, int y) {
    const int x0 = std::max(0, -x);
    const int x1 = std::min(layer.width(), width_ - x);
    const int y0 = std::max(0, -y);
    const int y1 = std::min(layer.height(), height_ - y);
    if (x1 <= x0) return;
    for (int i = y0; i < y1; ++i) std::copy(layer.row(i) + x0, layer.row(i) + x1, row(y + i) + x + x0);
}

void Canvas::copyPart(const Layer& layer, Rect part) {
    const int x0 = std::max(0, static_cast<int>(part.x));
    const int y0 = std::max(0, static_cast<int>(part.y));
    const int x1 = std::min({width_, layer.width(), static_cast<int>(part.right())});
    const int y1 = std::min({height_, layer.height(), static_cast<int>(part.bottom())});
    if (x1 <= x0) return;
    for (int y = y0; y < y1; ++y) std::copy(layer.row(y) + x0, layer.row(y) + x1, row(y) + x0);
}

void Canvas::picture(const std::uint32_t* pixels, int width, int height, Rect r, float radius) {
    if (width <= 0 || height <= 0 || r.w <= 0 || r.h <= 0) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(r.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(r.y)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(r.right())));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(r.bottom())));
    const float stepX = static_cast<float>(width) / r.w;
    const float stepY = static_cast<float>(height) / r.h;
    const Point center = r.center();
    radius = std::min({radius, r.w / 2, r.h / 2});
    const auto clampTo = [](float v, int count) {
        return std::clamp(static_cast<int>(v), 0, count - 1);
    };
    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(y);
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = x0; x < x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const std::uint32_t coverage =
                toByte(edge(roundRectDistance({px, py}, center, r.w / 2, r.h / 2, radius)));
            if (coverage == 0) continue;
            // La moyenne de quatre points répartis dans le pixel : assez doux pour une vignette.
            std::uint32_t sum[3] = {};
            for (const float dy : {-0.25f, 0.25f}) {
                const std::uint32_t* source =
                    pixels + static_cast<std::size_t>(clampTo((py + dy - r.y) * stepY, height)) *
                                 static_cast<std::size_t>(width);
                for (const float dx : {-0.25f, 0.25f}) {
                    const std::uint32_t c = source[clampTo((px + dx - r.x) * stepX, width)];
                    for (int k = 0; k < 3; ++k) sum[k] += c >> (8 * k) & 0xFF;
                }
            }
            blend(line[x], {(sum[0] + 2) / 4, (sum[1] + 2) / 4, (sum[2] + 2) / 4, 255}, coverage);
        }
    }
}

void Canvas::magnify(const Layer& layer, Point focus, Point center, float radius, float cell) {
    const int x0 = std::max(0, static_cast<int>(std::floor(center.x - radius)));
    const int y0 = std::max(0, static_cast<int>(std::floor(center.y - radius)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(center.x + radius)));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(center.y + radius)));
    const Point pixel{std::floor(focus.x), std::floor(focus.y)};
    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(y);
        const float dy = static_cast<float>(y) + 0.5f - center.y;
        const int sourceY = static_cast<int>(pixel.y + std::floor(dy / cell + 0.5f));
        const bool rowInside = sourceY >= 0 && sourceY < layer.height();
        for (int x = x0; x < x1; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - center.x;
            const std::uint32_t coverage = toByte(edge(std::sqrt(dx * dx + dy * dy) - radius));
            if (coverage == 0) continue;
            const int sourceX = static_cast<int>(pixel.x + std::floor(dx / cell + 0.5f));
            // Au-delà du bord de l'écran, du noir.
            const std::uint32_t source =
                rowInside && sourceX >= 0 && sourceX < layer.width() ? layer.row(sourceY)[sourceX] : 0;
            blend(line[x], {source & 0xFF, source >> 8 & 0xFF, source >> 16 & 0xFF, 255}, coverage);
        }
    }
}

void Canvas::roundRect(Rect r, float radius, Color c) {
    if (r.w <= 0 || r.h <= 0) return;
    radius = std::min({radius, r.w / 2, r.h / 2});
    const Paint paint = premultiply(c);
    if (paint.a == 0) return;

    const Point center = r.center();
    const auto distance = [&](float x, float y) {
        return roundRectDistance({x, y}, center, r.w / 2, r.h / 2, radius);
    };
    const int x0 = std::max(0, static_cast<int>(std::floor(r.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(r.y)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(r.right())));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(r.bottom())));
    // Entre les coins la couverture ne dépend que de la ligne : une seule évaluation suffit.
    const int innerL = std::clamp(static_cast<int>(std::ceil(r.x + radius)) + 1, x0, std::max(x0, x1));
    const int innerR =
        std::clamp(static_cast<int>(std::floor(r.right() - radius)) - 1, innerL, std::max(innerL, x1));

    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(y);
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = x0; x < innerL; ++x) {
            blend(line[x], paint, toByte(edge(distance(static_cast<float>(x) + 0.5f, py))));
        }
        const std::uint32_t inner = toByte(edge(std::fabs(py - center.y) - r.h / 2));
        if (inner == 255 && paint.a == 255) {
            std::fill(line + innerL, line + innerR, pack(paint.r, paint.g, paint.b, 255));
        } else {
            for (int x = innerL; x < innerR; ++x) blend(line[x], paint, inner);
        }
        for (int x = innerR; x < x1; ++x) {
            blend(line[x], paint, toByte(edge(distance(static_cast<float>(x) + 0.5f, py))));
        }
    }
}

void Canvas::roundRectOutline(Rect r, float radius, float width, Color c) {
    const Point center = r.center();
    radius = std::min({radius, r.w / 2, r.h / 2});
    fill(r.inset(-1), c, [&](float x, float y) {
        const float d = roundRectDistance({x, y}, center, r.w / 2, r.h / 2, radius);
        return edge(std::fabs(d + width / 2) - width / 2);
    });
}

void Canvas::shadow(Rect r, float radius, float blur, Color c) {
    const Point center = r.center();
    radius = std::min({radius, r.w / 2, r.h / 2});
    const auto falloff = [&](float x, float y) {
        const float d = roundRectDistance({x, y}, center, r.w / 2, r.h / 2, radius);
        const float t = saturate(1.f - d / blur);
        return t * t * (d < 0 ? 1.f : 0.75f + 0.25f * t);
    };
    // Quatre bandes autour du centre, à bords entiers pour ne compter aucun pixel deux fois.
    const float x0 = std::floor(r.x - blur), x3 = std::ceil(r.right() + blur);
    const float y0 = std::floor(r.y - blur), y3 = std::ceil(r.bottom() + blur);
    const float x1 = std::ceil(r.x + radius), x2 = std::max(x1, std::floor(r.right() - radius));
    const float y1 = std::ceil(r.y + radius), y2 = std::max(y1, std::floor(r.bottom() - radius));
    fill({x0, y0, x3 - x0, y1 - y0}, c, falloff);
    fill({x0, y2, x3 - x0, y3 - y2}, c, falloff);
    fill({x0, y1, x1 - x0, y2 - y1}, c, falloff);
    fill({x2, y1, x3 - x2, y2 - y1}, c, falloff);
}

void Canvas::glow(Point center, float radius, Color c) {
    const int x0 = std::max(0, static_cast<int>(std::floor(center.x - radius)));
    const int y0 = std::max(0, static_cast<int>(std::floor(center.y - radius)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(center.x + radius)));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(center.y + radius)));
    if (c.a <= 0 || radius <= 0) return;
    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(y);
        const float dy = static_cast<float>(y) + 0.5f - center.y;
        const float reach = radius * radius - dy * dy;
        if (reach <= 0) continue;
        const float half = std::sqrt(reach);
        const int from = std::max(x0, static_cast<int>(center.x - half));
        const int to = std::min(x1, static_cast<int>(center.x + half) + 1);
        for (int x = from; x < to; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - center.x;
            const float t = std::sqrt(dx * dx + dy * dy) / radius;
            if (t >= 1) continue;
            // Deux pentes, comme le dégradé du site : vive au centre, puis longue traîne.
            const float a = c.a * (t < 0.66f ? 1 - t * 1.082f : (1 - t) * 0.841f);
            const float n = 0.06711056f * static_cast<float>(x) + 0.00583715f * static_cast<float>(y);
            const float m = 52.9829189f * (n - std::floor(n));
            const float dither = m - std::floor(m);
            const std::uint32_t d = line[x];
            const auto channel = [&](int shift, float value) {
                const float base = static_cast<float>(d >> shift & 0xFF);
                const float out = base + (value * 255 - base) * a + dither;
                return static_cast<std::uint32_t>(std::min(out, 255.f));
            };
            line[x] = pack(channel(0, c.r), channel(8, c.g), channel(16, c.b), channel(24, 1));
        }
    }
}

void Canvas::dotGrid(Rect area, float pitch, float radius, Color c) {
    const Point center = area.center();
    for (float y = area.y + pitch / 2; y < area.bottom(); y += pitch) {
        for (float x = area.x + pitch / 2; x < area.right(); x += pitch) {
            const float t = length({(x - center.x) / (area.w / 2), (y - center.y) / (area.h / 2)});
            const float strength = saturate((1 - t) / 0.73f);
            if (strength > 0) circle({x, y}, radius, c.fade(strength));
        }
    }
}

void Canvas::circle(Point center, float radius, Color c) {
    fill(Rect::around(center, 2 * radius + 2, 2 * radius + 2), c, [&](float x, float y) {
        return edge(length(Point{x, y} - center) - radius);
    });
}

void Canvas::ring(Point center, float radius, float width, Color c) {
    const float outer = 2 * (radius + width / 2) + 2;
    fill(Rect::around(center, outer, outer), c, [&](float x, float y) {
        return edge(std::fabs(length(Point{x, y} - center) - radius) - width / 2);
    });
}

void Canvas::arc(Point center, float radius, float width, float start, float sweep, Color c) {
    const float outer = 2 * (radius + width / 2) + 2;
    const float middle = start + sweep / 2;
    const Point axis{std::cos(middle), std::sin(middle)};
    const Point half{std::cos(sweep / 2), std::sin(sweep / 2)};
    fill(Rect::around(center, outer, outer), c, [&](float x, float y) {
        // Repère tourné pour que l'arc soit symétrique autour de l'axe x.
        const Point p = Point{x, y} - center;
        const Point q{dot(p, axis), std::fabs(cross(axis, p))};
        const bool within = cross(half, q) <= 0;
        const float d = within ? std::fabs(length(q) - radius) : length(q - half * radius);
        return edge(d - width / 2);
    });
}

void Canvas::line(Point from, Point to, float width, Color c) {
    const float pad = width / 2 + 1;
    const Rect bounds{std::min(from.x, to.x) - pad, std::min(from.y, to.y) - pad,
                      std::fabs(from.x - to.x) + 2 * pad, std::fabs(from.y - to.y) + 2 * pad};
    fill(bounds, c, [&](float x, float y) {
        return edge(segmentDistance({x, y}, from, to) - width / 2);
    });
}

void Canvas::triangle(Point a, Point b, Point c, float rounding, Color color) {
    const float left = std::min({a.x, b.x, c.x}) - rounding - 1;
    const float top = std::min({a.y, b.y, c.y}) - rounding - 1;
    const float right = std::max({a.x, b.x, c.x}) + rounding + 1;
    const float bottom = std::max({a.y, b.y, c.y}) + rounding + 1;
    fill({left, top, right - left, bottom - top}, color, [&](float x, float y) {
        const Point p{x, y};
        const float ab = cross(b - a, p - a);
        const float bc = cross(c - b, p - b);
        const float ca = cross(a - c, p - c);
        const bool inside = (ab >= 0 && bc >= 0 && ca >= 0) || (ab <= 0 && bc <= 0 && ca <= 0);
        const float d = std::min(
            {segmentDistance(p, a, b), segmentDistance(p, b, c), segmentDistance(p, c, a)});
        return edge((inside ? -d : d) - rounding);
    });
}

void Canvas::text(const TextMask& mask, float x, float baseline, Color c) {
    const Paint paint = premultiply(c);
    const int left = static_cast<int>(std::lround(x));
    const int top = static_cast<int>(std::lround(baseline)) - mask.baseline;
    const int x0 = std::max(0, -left);
    const int x1 = std::min(mask.width, width_ - left);
    const int y0 = std::max(0, -top);
    const int y1 = std::min(mask.height, height_ - top);
    for (int y = y0; y < y1; ++y) {
        std::uint32_t* line = row(top + y);
        const std::uint8_t* src =
            mask.coverage.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(mask.width);
        for (int i = x0; i < x1; ++i) blend(line[left + i], paint, src[i]);
    }
}

Picture Layer::cut(Rect part) const {
    Picture out{static_cast<int>(part.w), static_cast<int>(part.h), {}};
    const int left = static_cast<int>(part.x);
    const int top = static_cast<int>(part.y);
    for (int y = 0; y < out.height; ++y) {
        const std::uint32_t* from = row(top + y) + left;
        out.pixels.insert(out.pixels.end(), from, from + out.width);
    }
    return out;
}

void Layer::dim(float light) {
    const auto scale = static_cast<std::uint32_t>(clampSafe(light, 0, 1) * 256);
    for (std::uint32_t& pixel : pixels_) {
        const std::uint32_t redBlue = (pixel & 0xFF00FF) * scale >> 8 & 0xFF00FF;
        const std::uint32_t green = (pixel & 0x00FF00) * scale >> 8 & 0x00FF00;
        pixel = 0xFF000000u | redBlue | green;
    }
}

void Layer::assign(const void* pixels, int width, int height, std::size_t stride) {
    resize(width, height);
    const auto* source = static_cast<const std::uint8_t*>(pixels);
    for (int y = 0; y < height; ++y) {
        const auto* line = reinterpret_cast<const std::uint32_t*>(
            source + static_cast<std::size_t>(y) * stride);
        std::copy(line, line + width,
                  pixels_.begin() + static_cast<std::ptrdiff_t>(y) * static_cast<std::ptrdiff_t>(width));
    }
}

}  // namespace helix
