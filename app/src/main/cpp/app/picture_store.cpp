#include "app/picture_store.h"

#include <cstdio>

namespace helix {

PictureStore::PictureStore(const std::string& configPath) : base_(configPath) {}

std::string PictureStore::pathOf(int id) const { return base_ + ".image" + std::to_string(id); }

std::optional<int> PictureStore::add(Picture picture, Config& config) {
    const int id = config.nextImage;
    if (!savePicture(picture, pathOf(id))) {
        std::remove(pathOf(id).c_str());
        return std::nullopt;
    }
    ++config.nextImage;
    loaded_[id] = std::make_unique<const Picture>(std::move(picture));
    return id;
}

const Picture* PictureStore::find(int id) const {
    if (id <= 0) return nullptr;
    const auto known = loaded_.find(id);
    if (known != loaded_.end()) return known->second.get();
    std::optional<Picture> read = loadPicture(pathOf(id));
    auto& kept = loaded_[id];
    if (read) kept = std::make_unique<const Picture>(std::move(*read));
    return kept.get();
}

void PictureStore::clean(const Config& config) {
    const std::set<int> used = config.images();
    for (int id = 1; id < config.nextImage; ++id) {
        if (used.contains(id) || !gone_.insert(id).second) continue;
        loaded_.erase(id);
        std::remove(pathOf(id).c_str());
    }
}

}  // namespace helix
