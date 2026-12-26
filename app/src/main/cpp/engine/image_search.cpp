#include "engine/image_search.h"

#include <algorithm>
#include <cmath>

namespace helix {
namespace {

constexpr int kLight = 3;          // Le plan de la clarté.
constexpr int kCandidates = 24;    // Endroits examinés de plus près, par partie comparée.
constexpr std::size_t kFinalists = 4;  // Ceux qui le sont en pleine taille.
constexpr std::size_t kMostKept = 12;  // Et au plus, à chaque étape, quand ils se valent.
// Écart au meilleur sous lequel un endroit garde sa chance, par niveau. De loin, deux boutons identiques
// ne tombent pas pareil sur les pixels réduits.
constexpr std::array kStillInRace{0.1f, 0.15f, 0.3f, 0.5f};
static_assert(kStillInRace.size() == Pyramid::kLevels);
constexpr int kMinSide = 6;        // Au niveau le plus réduit, en dessous on ne reconnaît plus rien.
constexpr float kSameScore = 0.02f;  // Écart sous lequel deux boutons sont le même.
// Des écarts de clarté plus petits que celui-ci sont du bruit : un aplat ressemble à un aplat.
constexpr double kNoise = 6;
// Bord laissé de côté par chaque cœur, en part du petit côté de l'image.
constexpr std::array kHearts{0.12f, 0.24f};
constexpr double kPlain = 14;  // Écart type de clarté en dessous duquel un cœur est trop uni pour compter.
constexpr double kColorReach = 64;  // Écart moyen de couleur, sur 255, où plus rien ne ressemble.

struct Tally {
    std::uint32_t sum = 0;
    std::uint32_t square = 0;
    std::uint32_t product = 0;
};

// Séparé pour que le compilateur le traite par paquets de pixels.
inline Tally tally(const std::uint8_t* a, const std::uint8_t* b, int count) {
    Tally t;
    for (int i = 0; i < count; ++i) {
        const std::uint32_t p = a[i];
        t.sum += p;
        t.square += p * p;
        t.product += p * b[i];
    }
    return t;
}

struct Spot {
    int x;
    int y;
    float score;
};

// Ressemblance d'un endroit de l'écran, sur les plans [from, to[ : mêmes formes au même endroit
// (corrélation), même contraste, et mêmes couleurs.
float compare(const Planes& screen, int x, int y, const Planes& pattern, const PatternPart& part,
              int from, int to) {
    const auto& [left, top, width, height, total, square] = part;
    const double count = static_cast<double>(width) * height;
    double covariance = 0;
    double spread = 0;
    double drift = 0;
    for (int plane = from; plane < to; ++plane) {
        const auto k = static_cast<std::size_t>(plane);
        double sum = 0;
        double squares = 0;
        double products = 0;
        for (int row = top; row < top + height; ++row) {
            const Tally t = tally(screen.row(plane, y + row) + x + left, pattern.row(plane, row) + left, width);
            sum += t.sum;
            squares += t.square;
            products += t.product;
        }
        covariance += products - sum * total[k] / count;
        spread += squares - sum * sum / count + square[k] - total[k] * total[k] / count;
        drift += std::fabs(sum - total[k]) / count;
    }
    const double planes = to - from;
    const double noise = kNoise * kNoise * count * planes;
    const double shape = (2 * covariance + noise) / (spread + noise);
    const double color = 1 - drift / planes / kColorReach;
    return static_cast<float>(std::max(0.0, shape) * std::max(0.0, color));
}

// Les meilleurs endroits, chacun à distance des autres.
std::vector<Spot> peaks(const std::vector<float>& scores, int columns, int rows, int apart) {
    // Par blocs : le maximum de chacun, puis tri. Deux blocs voisins peuvent tenir le même sommet.
    std::vector<Spot> all;
    const int block = std::max(1, apart);
    for (int by = 0; by < rows; by += block) {
        for (int bx = 0; bx < columns; bx += block) {
            Spot best{bx, by, -1};
            for (int y = by; y < std::min(rows, by + block); ++y) {
                const float* line = scores.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(columns);
                for (int x = bx; x < std::min(columns, bx + block); ++x) {
                    if (line[x] > best.score) best = {x, y, line[x]};
                }
            }
            all.push_back(best);
        }
    }
    std::sort(all.begin(), all.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
    std::vector<Spot> kept;
    for (const Spot& spot : all) {
        const bool taken = std::any_of(kept.begin(), kept.end(), [&](const Spot& other) {
            return std::abs(other.x - spot.x) < apart && std::abs(other.y - spot.y) < apart;
        });
        if (!taken) kept.push_back(spot);
        if (kept.size() == kCandidates) break;
    }
    return kept;
}

// Écarte les endroits déjà battus. Des boutons identiques restent tous en course.
void dropBeaten(std::vector<Spot>& spots, int level) {
    std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
    std::size_t kept = std::min(spots.size(), kFinalists);
    while (kept < std::min(spots.size(), kMostKept) &&
           spots.front().score - spots[kept].score < kStillInRace[static_cast<std::size_t>(level)]) {
        ++kept;
    }
    spots.resize(kept);
}

PatternPart measure(const Planes& planes, int inset) {
    PatternPart part{inset, inset, planes.width - 2 * inset, planes.height - 2 * inset, {}, {}};
    for (int plane = 0; plane < 4; ++plane) {
        const auto k = static_cast<std::size_t>(plane);
        for (int y = part.top; y < part.top + part.height; ++y) {
            const std::uint8_t* line = planes.row(plane, y) + part.left;
            for (int x = 0; x < part.width; ++x) {
                part.total[k] += line[x];
                part.square[k] += static_cast<double>(line[x]) * line[x];
            }
        }
    }
    return part;
}

bool plain(const PatternPart& part) {
    const double count = static_cast<double>(part.width) * part.height;
    const double mean = part.total[kLight] / count;
    return part.square[kLight] / count - mean * mean < kPlain * kPlain;
}

Planes split(const void* pixels, int width, int height, std::size_t stride) {
    Planes out{width, height, {}};
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (auto& plane : out.data) plane.resize(count);
    std::uint8_t* r = out.data[0].data();
    std::uint8_t* g = out.data[1].data();
    std::uint8_t* b = out.data[2].data();
    std::uint8_t* light = out.data[3].data();
    for (int y = 0; y < height; ++y) {
        const auto* line = static_cast<const std::uint8_t*>(pixels) + static_cast<std::size_t>(y) * stride;
        for (int x = 0; x < width; ++x) {
            const std::uint32_t red = line[4 * x], green = line[4 * x + 1], blue = line[4 * x + 2];
            r[x] = static_cast<std::uint8_t>(red);
            g[x] = static_cast<std::uint8_t>(green);
            b[x] = static_cast<std::uint8_t>(blue);
            light[x] = static_cast<std::uint8_t>((red * 77 + green * 150 + blue * 29) >> 8);
        }
        r += width, g += width, b += width, light += width;
    }
    return out;
}

Planes half(const Planes& from) {
    Planes out{from.width / 2, from.height / 2, {}};
    for (int plane = 0; plane < 4; ++plane) {
        auto& data = out.data[static_cast<std::size_t>(plane)];
        data.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
        for (int y = 0; y < out.height; ++y) {
            const std::uint8_t* a = from.row(plane, 2 * y);
            const std::uint8_t* b = from.row(plane, 2 * y + 1);
            std::uint8_t* line = data.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width);
            for (int x = 0; x < out.width; ++x) {
                line[x] = static_cast<std::uint8_t>(
                    (a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1] + 2) >> 2);
            }
        }
    }
    return out;
}

}  // namespace

Pyramid::Pyramid(const void* pixels, int width, int height, std::size_t stride, int levels) {
    levels_.push_back(split(pixels, width, height, stride));
    while (static_cast<int>(levels_.size()) < levels && levels_.back().width >= 2 &&
           levels_.back().height >= 2) {
        levels_.push_back(half(levels_.back()));
    }
}

Pattern::Pattern(const Picture& picture)
    : pyramid_(picture.pixels.data(), picture.width, picture.height,
               static_cast<std::size_t>(picture.width) * 4) {
    std::vector<float> hearts;
    for (const float share : kHearts) {
        const auto inset = static_cast<int>(share * static_cast<float>(std::min(width(), height())));
        if (inset > 0 && !plain(measure(pyramid_.at(0), inset))) hearts.push_back(share);
    }
    for (int level = 0; level < pyramid_.levels(); ++level) {
        const Planes& planes = pyramid_.at(level);
        const int side = std::min(planes.width, planes.height);
        auto& parts = parts_.emplace_back();
        parts.push_back(measure(planes, 0));
        if (side < kMinSide) continue;
        coarsest_ = level;
        for (const float share : hearts) {
            const int inset = std::min(static_cast<int>(std::ceil(share * static_cast<float>(side))),
                                       (side - kMinSide) / 2);
            if (inset > parts.back().left) parts.push_back(measure(planes, inset));
        }
    }
}

std::optional<Match> findPicture(const Pyramid& screen, const Pattern& pattern) {
    const Planes& full = screen.at(0);
    if (full.width < pattern.width() || full.height < pattern.height()) return std::nullopt;

    // De loin d'abord, à la clarté seule : partout.
    const int start = std::min(pattern.coarsest_, screen.levels() - 1);
    const Planes& far = screen.at(start);
    const Planes& small = pattern.pyramid_.at(start);
    const auto& rough = pattern.parts_[static_cast<std::size_t>(start)];
    const int columns = far.width - small.width + 1;
    const int rows = far.height - small.height + 1;
    if (columns <= 0 || rows <= 0) return std::nullopt;
    std::vector<float> scores(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    std::vector<Spot> spots;
    const auto scan = [&](const PatternPart& part) {
        for (int y = 0; y < rows; ++y) {
            float* line = scores.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(columns);
            for (int x = 0; x < columns; ++x) line[x] = compare(far, x, y, small, part, kLight, kLight + 1);
        }
        const auto found = peaks(scores, columns, rows, std::max(2, std::min(small.width, small.height) / 2));
        for (const Spot& spot : found) {
            const bool known = std::any_of(spots.begin(), spots.end(), [&](const Spot& other) {
                return std::abs(other.x - spot.x) <= 1 && std::abs(other.y - spot.y) <= 1;
            });
            if (!known) spots.push_back(spot);
        }
    };
    scan(rough.front());
    if (rough.size() > 1) scan(rough.back());

    // Puis de plus en plus près, en couleur, autour des meilleurs endroits.
    for (int level = start; level >= 0; --level) {
        const Planes& near = screen.at(level);
        const Planes& shape = pattern.pyramid_.at(level);
        const auto& parts = pattern.parts_[static_cast<std::size_t>(level)];
        const int reach = level == start ? 0 : level == 0 ? 1 : 2;
        for (Spot& spot : spots) {
            const Spot from = level == start ? spot : Spot{spot.x * 2, spot.y * 2, 0};
            spot = {from.x, from.y, -1};
            for (int y = from.y - reach; y <= from.y + reach; ++y) {
                for (int x = from.x - reach; x <= from.x + reach; ++x) {
                    if (x < 0 || y < 0 || x + shape.width > near.width || y + shape.height > near.height) {
                        continue;
                    }
                    for (const PatternPart& part : parts) {
                        const float score = compare(near, x, y, shape, part, 0, 3);
                        if (score > spot.score) spot = {x, y, score};
                    }
                }
            }
        }
        // Au premier niveau, la couleur vient tout juste d'être regardée, et de loin : tous continuent.
        if (level < start || level == 0) dropBeaten(spots, level);
    }
    if (spots.empty() || spots.front().score < 0) return std::nullopt;

    // Une liste de boutons identiques se vide toujours dans le même ordre : par le haut.
    Spot chosen = spots.front();
    for (const Spot& spot : spots) {
        if (spots.front().score - spot.score > kSameScore) break;
        if (spot.y < chosen.y || (spot.y == chosen.y && spot.x < chosen.x)) chosen = spot;
    }
    return Match{chosen.x, chosen.y, chosen.score};
}

}  // namespace helix
