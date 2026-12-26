#include "core/screen_text.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace helix {
namespace {

// Lettres latines accentuées ramenées à leur base, de U+00C0 à U+017F. « * » : voir plus bas.
constexpr std::string_view kBase =
    "aaaaaa*ceeeeiiiidnoooooxouuuuyt*"
    "aaaaaa*ceeeeiiiidnooooo.ouuuuyty"
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkk"
    "llllllllllnnnnnnnnnoooooo**rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
constexpr char32_t kFirstAccent = 0xC0;
static_assert(kBase.size() == 0x180 - 0xC0);

struct Letter {
    char32_t code = 0;
    std::size_t begin = 0;  // En octets.
    std::size_t end = 0;
};

// Lit de l'UTF-8 ; un octet égaré compte pour un signe quelconque.
std::vector<Letter> decode(std::string_view text) {
    std::vector<Letter> out;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto byte = static_cast<unsigned char>(text[i]);
        const std::size_t length = byte < 0x80 ? 1 : byte >> 5 == 6 ? 2 : byte >> 4 == 14 ? 3 : byte >> 3 == 30 ? 4 : 1;
        char32_t code = length == 1 ? byte : byte & (0xFFu >> (length + 1));
        std::size_t end = i + 1;
        for (; end < std::min(text.size(), i + length); ++end) {
            const auto next = static_cast<unsigned char>(text[end]);
            if (next >> 6 != 2) break;
            code = code << 6 | (next & 0x3Fu);
        }
        if ((length == 1 && byte >= 0x80) || end != i + length) code = 0xFFFD;
        out.push_back({code, i, end});
        i = end;
    }
    return out;
}

bool isDigit(char32_t c) { return c >= '0' && c <= '9'; }

// La lettre, en minuscule et sans accent ; vide si ce n'en est pas une.
std::string plainLetter(char32_t c) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c >= 'a' && c <= 'z') return {static_cast<char>(c)};
    if (c == 0xC6 || c == 0xE6) return "ae";
    if (c == 0xDF) return "ss";
    if (c == 0x152 || c == 0x153) return "oe";
    if (c >= kFirstAccent && c < kFirstAccent + kBase.size()) {
        const char base = kBase[c - kFirstAccent];
        return base == '.' ? std::string() : std::string(1, base);
    }
    return {};
}

// D'autres alphabets, gardés tels quels.
bool isOtherLetter(char32_t c) { return (c >= 0x180 && c < 0x2000) || (c >= 0x3040 && c < 0xE000); }

Rect together(const Rect& a, const Rect& b) {
    const float x = std::min(a.x, b.x);
    const float y = std::min(a.y, b.y);
    return {x, y, std::max(a.right(), b.right()) - x, std::max(a.bottom(), b.bottom()) - y};
}

// Les mots d'une ligne, dans [from, to[.
struct Span {
    std::size_t from;
    std::size_t to;
};

std::vector<Span> spansOf(const Words& words) {
    std::vector<Span> spans;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (i == 0 || words[i].line != words[i - 1].line) spans.push_back({i, i});
        spans.back().to = i + 1;
    }
    return spans;
}

Piece join(const Words& words, Span span) {
    Piece piece{words[span.from].text, words[span.from].box};
    for (std::size_t i = span.from + 1; i < span.to; ++i) {
        piece.text += ' ' + words[i].text;
        piece.box = together(piece.box, words[i].box);
    }
    return piece;
}

// Sépare l'étiquette de sa valeur, « Or: » et « 1250 », et ce qui est entre parenthèses. Mais « 12:30 »
// reste entier. Les places sont estimées d'après le nombre de lettres.
Words separated(const Words& words) {
    Words out;
    for (const Word& word : words) {
        const std::vector<Letter> letters = decode(word.text);
        const auto count = static_cast<float>(letters.size());
        const auto push = [&](std::size_t from, std::size_t to) {
            const std::size_t begin = letters[from].begin;
            out.push_back({word.text.substr(begin, letters[to - 1].end - begin),
                           {word.box.x + word.box.w * static_cast<float>(from) / count, word.box.y,
                            word.box.w * static_cast<float>(to - from) / count, word.box.h},
                           word.line});
        };
        std::size_t from = 0;
        for (std::size_t i = 1; i < letters.size(); ++i) {
            const char32_t before = letters[i - 1].code;
            const char32_t here = letters[i].code;
            const bool time = before == ':' && i >= 2 && isDigit(letters[i - 2].code) && isDigit(here);
            const bool after = (before == ':' || before == '=' || before == ')') && !time;
            if (!after && here != '(') continue;
            push(from, i);
            from = i;
        }
        if (!letters.empty()) push(from, letters.size());
    }
    return out;
}

// Un nombre écrit à cheval sur plusieurs mots, comme « 1 250 ».
bool splitsNumber(const Word& left, const Word& right) {
    const std::string both = left.text + ' ' + right.text;
    const std::size_t space = left.text.size();
    const auto numbers = numbersIn(both);
    return std::any_of(numbers.begin(), numbers.end(),
                       [&](const Number& n) { return n.begin < space && n.end > space + 1; });
}

}  // namespace

// ---- Textes ----

std::vector<TextLine> linesOf(const Words& read) {
    const Words words = separated(read);
    std::vector<TextLine> lines;
    for (const Span span : spansOf(words)) {
        TextLine line{join(words, span), {}};
        if (essence(line.whole.text).empty()) continue;
        Span part{span.from, span.from};
        for (std::size_t i = span.from; i < span.to; ++i) {
            part.to = i + 1;
            if (part.to < span.to && splitsNumber(words[i], words[i + 1])) continue;
            Piece piece = join(words, part);
            if (!essence(piece.text).empty()) line.parts.push_back(std::move(piece));
            part.from = i + 1;
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

std::string essence(std::string_view text) {
    const std::vector<Letter> letters = decode(text);
    std::string out;
    for (std::size_t i = 0; i < letters.size(); ++i) {
        const char32_t c = letters[i].code;
        if (isDigit(c) || c == '+' || c == '%' || c == '/') {
            out += static_cast<char>(c);
        } else if (c == '|') {
            out += '1';
        } else if (c == '.' || c == ',') {
            const bool decimal = i > 0 && i + 1 < letters.size() && isDigit(letters[i - 1].code) &&
                                 isDigit(letters[i + 1].code);
            if (decimal) out += '.';
        } else if (isOtherLetter(c)) {
            out += text.substr(letters[i].begin, letters[i].end - letters[i].begin);
        } else {
            for (const char plain : plainLetter(c)) {
                out += plain == 'o' ? '0' : plain == 'l' || plain == 'i' ? '1' : plain;
            }
        }
    }
    return out;
}

std::optional<Rect> findText(const Words& read, std::string_view wanted) {
    const Words words = separated(read);
    const std::string sought = essence(wanted);
    if (sought.empty()) return std::nullopt;
    std::vector<std::string> plain;
    plain.reserve(words.size());
    for (const Word& word : words) plain.push_back(essence(word.text));

    std::optional<Rect> highest;
    for (const Span span : spansOf(words)) {
        for (std::size_t from = span.from; from < span.to; ++from) {
            if (plain[from].empty()) continue;
            // Mot après mot, sans les espaces : la lecture coupe ou colle parfois deux mots.
            std::size_t done = 0;
            std::size_t to = from;
            while (to < span.to && done < sought.size() && sought.compare(done, plain[to].size(), plain[to]) == 0) {
                done += plain[to++].size();
            }
            if (done != sought.size()) continue;
            const Rect box = join(words, {from, to}).box;
            if (!highest || box.y < highest->y) highest = box;
        }
    }
    return highest;
}

// ---- Nombres ----

namespace {

enum class Sign { Digit, Space, Point, Comma, Quote, Minus, Letter, Other };

struct Cell {
    Sign sign;
    char value;  // Le chiffre, ou la lettre si elle est simple.
    std::size_t begin;
    std::size_t end;
};

bool looksLikeDigit(char32_t c) { return c == 'O' || c == 'o' || c == 'l' || c == 'I' || c == '|'; }

std::vector<Cell> cellsOf(std::string_view text) {
    const std::vector<Letter> letters = decode(text);
    std::vector<Cell> cells;
    for (const auto& [c, begin, end] : letters) {
        const auto add = [&, b = begin, e = end](Sign sign, char value = 0) {
            cells.push_back({sign, value, b, e});
        };
        if (isDigit(c)) add(Sign::Digit, static_cast<char>(c));
        else if (c == ' ' || c == 0xA0 || c == 0x2009 || c == 0x202F) add(Sign::Space);
        else if (c == '.') add(Sign::Point);
        else if (c == ',') add(Sign::Comma);
        else if (c == '\'' || c == 0x2019) add(Sign::Quote);
        else if (c == '-' || c == 0x2212 || c == 0x2013) add(Sign::Minus);
        else if (c < 0x80 && (!plainLetter(c).empty() || c == '|')) add(Sign::Letter, static_cast<char>(c));
        else if (!plainLetter(c).empty() || isOtherLetter(c)) add(Sign::Letter);
        else add(Sign::Other);
    }
    // « 1O5 » est 105. Mais « lvl5 » reste un mot : il a une vraie lettre.
    for (std::size_t i = 0; i < cells.size();) {
        std::size_t end = i;
        bool digits = false;
        bool letters_ = false;
        while (end < cells.size() && (cells[end].sign == Sign::Digit || cells[end].sign == Sign::Letter)) {
            const bool digit = cells[end].sign == Sign::Digit;
            const bool alike = !digit && looksLikeDigit(static_cast<unsigned char>(cells[end].value));
            // « K » ou « M » à la fin du mot : une unité, pas une lettre qui gêne.
            const bool last = end + 1 == cells.size() || (cells[end + 1].sign != Sign::Digit && cells[end + 1].sign != Sign::Letter);
            const bool unit = last && end > i && std::string_view("KkMmBbT").find(cells[end].value) != std::string_view::npos;
            digits = digits || digit;
            letters_ = letters_ || !(digit || alike || unit);
            ++end;
        }
        for (std::size_t k = i; digits && !letters_ && k < end; ++k) {
            if (cells[k].sign != Sign::Letter || !looksLikeDigit(static_cast<unsigned char>(cells[k].value))) continue;
            cells[k].value = cells[k].value == 'O' || cells[k].value == 'o' ? '0' : '1';
            cells[k].sign = Sign::Digit;
        }
        i = std::max(end, i + 1);
    }
    return cells;
}

}  // namespace

std::vector<Number> numbersIn(std::string_view text) {
    const std::vector<Cell> cells = cellsOf(text);
    const auto is = [&](std::size_t i, Sign sign) { return i < cells.size() && cells[i].sign == sign; };
    const auto digitsFrom = [&](std::size_t i) {
        std::string digits;
        while (is(i, Sign::Digit)) digits += cells[i++].value;
        return digits;
    };

    std::vector<Number> numbers;
    for (std::size_t i = 0; i < cells.size();) {
        if (!is(i, Sign::Digit)) {
            ++i;
            continue;
        }
        const std::size_t start = i;
        std::string whole = digitsFrom(i);
        std::string decimals;
        const std::size_t head = whole.size();
        i += head;
        // Les groupes de trois chiffres, tant que le même signe les sépare.
        std::optional<Sign> grouping;
        int groups = 0;
        while (i + 1 < cells.size() && is(i + 1, Sign::Digit)) {
            const Sign sign = cells[i].sign;
            const std::string next = digitsFrom(i + 1);
            const bool point = sign == Sign::Point || sign == Sign::Comma;
            if (!point && sign != Sign::Space && sign != Sign::Quote) break;
            const bool group = next.size() == 3 && head <= 3 && whole != "0" && (!grouping || *grouping == sign);
            if (group) {
                whole += next;
                grouping = sign;
                ++groups;
                i += 4;
            } else if (point) {
                decimals = next;
                i += 1 + next.size();
                break;
            } else {
                break;
            }
        }
        // « 1.2K », « 3,5 M », « 2 Md ».
        double scale = 1;
        const std::size_t unit = is(i, Sign::Space) ? i + 1 : i;
        if (is(unit, Sign::Letter)) {
            const char c = cells[unit].value;
            const bool billion = c == 'M' && is(unit + 1, Sign::Letter) && cells[unit + 1].value == 'd';
            const std::size_t after = unit + (billion ? 2 : 1);
            // « 5m » est plutôt cinq minutes ; « 1.2m », un million deux.
            const bool precise = !decimals.empty();
            if (!is(after, Sign::Letter)) {
                scale = billion || c == 'B' || (c == 'b' && precise) ? 1e9
                        : c == 'K' || c == 'k'                       ? 1e3
                        : c == 'M' || (c == 'm' && precise)          ? 1e6
                        : c == 'T'                                   ? 1e12
                                                                     : 1;
                if (scale > 1) i = after;
            }
        }
        const bool pointGroup = grouping == Sign::Point || grouping == Sign::Comma;
        if (scale > 1 && groups == 1 && pointGroup && decimals.empty()) {  // « 1.250M » : 1,25 million.
            decimals = whole.substr(head);
            whole.resize(head);
        }
        double value = std::strtod(whole.c_str(), nullptr);
        double step = 1;
        for (const char digit : decimals) value += (digit - '0') * (step /= 10);
        const bool minus = start > 0 && is(start - 1, Sign::Minus) &&
                           (start == 1 || is(start - 2, Sign::Space));
        numbers.push_back({value * scale * (minus ? -1 : 1), cells[start].begin, cells[i - 1].end});
    }
    return numbers;
}

bool isCounter(std::string_view text) {
    const std::vector<Number> numbers = numbersIn(text);
    if (numbers.size() != 1 || !essence(text.substr(numbers[0].end)).empty()) return false;
    const std::string_view label = text.substr(0, numbers[0].begin);
    return essence(label).empty() || label.find_first_of(":=") != std::string_view::npos;
}

std::optional<double> numberAt(const Words& read, const Rect& zone) {
    const Words words = separated(read);
    std::optional<double> best;
    float most = 0;
    for (const Span span : spansOf(words)) {
        const Piece line = join(words, span);
        for (const Number& number : numbersIn(line.text)) {
            // La boîte des mots qui le portent.
            std::optional<Rect> box;
            std::size_t begin = 0;
            for (std::size_t i = span.from; i < span.to; ++i) {
                const std::size_t end = begin + words[i].text.size();
                if (number.begin < end && number.end > begin) {
                    box = box ? together(*box, words[i].box) : words[i].box;
                }
                begin = end + 1;
            }
            if (!box || std::fabs(box->center().y - zone.center().y) > zone.h * 0.75f) continue;
            const float shared = std::min(box->right(), zone.right()) - std::max(box->x, zone.x);
            const float share = shared / std::max(1.f, std::min(box->w, zone.w));
            // « 12 / 50 » : le premier. Un voisin qui dépasse à peine dans la zone ne compte pas.
            if (share >= 0.34f) return number.value;
            if (share > most) {
                most = share;
                best = number.value;
            }
        }
    }
    return best;
}

}  // namespace helix
