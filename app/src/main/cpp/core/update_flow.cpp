#include "core/update_flow.h"

#include <algorithm>
#include <sstream>

namespace helix {
namespace {

constexpr std::size_t kMaxNoteLines = 60;

bool startsWith(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

// Retire la mise en forme qui ne se dessine pas : gras, code, liens.
std::string plain(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '*' || c == '`') continue;
        if (c == '[') {
            const auto middle = text.find("](", i);
            const auto end = middle == std::string::npos ? middle : text.find(')', middle);
            if (end != std::string::npos) {
                out += plain(text.substr(i + 1, middle - i - 1));
                i = end;
                continue;
            }
        }
        out += c;
    }
    return out;
}

}  // namespace

std::vector<NoteLine> readNotes(const std::string& markdown) {
    std::vector<NoteLine> lines;
    std::istringstream in(markdown);
    std::string raw;
    bool open = false;  // La ligne suivante prolonge peut-être celle-ci.
    while (std::getline(in, raw) && lines.size() < kMaxNoteLines) {
        const auto first = raw.find_first_not_of(" \t\r");
        const auto last = raw.find_last_not_of(" \t\r");
        if (first == std::string::npos) {
            open = false;
            continue;
        }
        const std::string text = raw.substr(first, last - first + 1);
        if (startsWith(text, "#")) {
            const auto title = text.find_first_not_of("# ");
            if (title != std::string::npos) {
                lines.push_back({NoteLine::Kind::Title, plain(text.substr(title))});
            }
            open = false;
        } else if (startsWith(text, "- ") || startsWith(text, "* ")) {
            lines.push_back({NoteLine::Kind::Item, plain(text.substr(2))});
            open = true;
        } else if (open) {
            // Le journal est coupé à 100 colonnes : la fenêtre refait ses propres lignes.
            lines.back().text += ' ' + plain(text);
        } else {
            lines.push_back({NoteLine::Kind::Text, plain(text)});
            open = true;
        }
    }
    return lines;
}

bool UpdateFlow::beginSearch() {
    if (search_ == Search::Running) return false;
    search_ = Search::Running;
    return true;
}

bool UpdateFlow::found(const Release& release) {
    // Une installation en cours va jusqu'au bout avec ce qu'elle a commencé.
    if (stage_ == Stage::Downloading || stage_ == Stage::Installing) return false;
    if (release.version <= current_ || release.url.empty()) {
        stage_ = Stage::None;
        release_.reset();
        if (search_ == Search::Running) search_ = Search::UpToDate;
        return false;
    }
    release_ = release;
    stage_ = Stage::Available;
    search_ = Search::None;  // La version trouvée est la réponse.
    return true;
}

bool UpdateFlow::shouldAnnounce(const Version& dismissed) const {
    return stage_ == Stage::Available && release_->version != dismissed;
}

bool UpdateFlow::start() {
    if (stage_ != Stage::Available && stage_ != Stage::Failed) return false;
    stage_ = Stage::Downloading;
    progress_ = 0;
    return true;
}

void UpdateFlow::downloaded(std::int64_t bytes) {
    if (stage_ != Stage::Downloading || release_->size <= 0) return;
    progress_ = std::clamp(static_cast<float>(bytes) / static_cast<float>(release_->size), 0.f, 1.f);
}

void UpdateFlow::stopped(bool failed) {
    if (stage_ != Stage::Downloading && stage_ != Stage::Installing) return;
    stage_ = failed ? Stage::Failed : Stage::Available;
    progress_ = 0;
}

}  // namespace helix
