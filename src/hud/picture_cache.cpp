#include <fuhgame/hud/picture_cache.hpp>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace fuhgame::hud {
namespace {
constexpr char magic[] = "FUHPICTURES1";

bool read(const std::string& bytes, std::size_t at, std::vector<HudPicture>& pictures) {
    const auto number = [&](std::uint32_t& value) {
        if (bytes.size() - at < sizeof value) return false;
        std::memcpy(&value, bytes.data() + at, sizeof value);
        at += sizeof value;
        return true;
    };
    while (at < bytes.size()) {
        std::uint32_t name, size, height, count;
        if (!number(name) || !number(size) || !number(height) || !number(count) || size > std::uint32_t(HudPicture::largest) || height > std::uint32_t(HudPicture::largest) ||
            bytes.size() - at < std::uint64_t(name) + count) return false;
        HudPicture picture;
        picture.name.assign(bytes, at, name);
        picture.size = int(size), picture.height = int(height);
        at += name;
        picture.rgba.assign(bytes.begin() + std::ptrdiff_t(at), bytes.begin() + std::ptrdiff_t(at + count));
        at += count;
        pictures.push_back(std::move(picture));
    }
    return true;
}
} // namespace

std::vector<HudPicture> cachedPictures(const std::filesystem::path& file, const std::string& key,
                                       const std::function<std::vector<HudPicture>()>& draw) {
    const std::string head = std::string(magic) + '\n' + key + '\n';
    if (std::ifstream in(file, std::ios::binary); in) {
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        std::vector<HudPicture> pictures;
        if (bytes.compare(0, head.size(), head) == 0 && read(bytes, head.size(), pictures)) return pictures;
    }
    auto pictures = draw();
    std::string bytes = head;
    const auto number = [&](std::size_t value) { const auto v = std::uint32_t(value); bytes.append(reinterpret_cast<const char*>(&v), sizeof v); };
    for (const auto& picture : pictures) {
        number(picture.name.size()), number(std::size_t(picture.size)), number(std::size_t(picture.height)), number(picture.rgba.size());
        bytes += picture.name;
        bytes.append(picture.rgba.begin(), picture.rgba.end());
    }
    std::error_code code;
    std::filesystem::create_directories(file.parent_path(), code);
    auto temporary = file;
    temporary += ".tmp"; // whole or not at all
    std::ofstream to(temporary, std::ios::binary | std::ios::trunc);
    to.write(bytes.data(), std::streamsize(bytes.size()));
    to.close();
    if (to) std::filesystem::rename(temporary, file, code);
    if (!to || code) std::filesystem::remove(temporary, code);
    return pictures;
}

} // namespace fuhgame::hud
