#include "core/changelog.h"

#include <sstream>

namespace helix {

std::string notesOf(const std::string& changelog, const Version& version) {
    std::istringstream lines(changelog);
    std::string notes;
    bool inside = false;
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind("## ", 0) == 0) {
            if (inside) break;
            std::istringstream title(line.substr(3));
            std::string number;
            title >> number;
            inside = parseVersion(number) == version;
        } else if (inside && !(notes.empty() && line.empty())) {
            notes += line + '\n';
        }
    }
    return notes;
}

}  // namespace helix
