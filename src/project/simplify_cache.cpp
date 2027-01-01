#include <fuhgame/project/simplify_cache.hpp>

#include <fuhgl/render/simplify.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace fuhgame::project {
namespace {
using fuhgl::render::MeshData;
constexpr std::size_t floats = MeshData::kFloatsPerVertex;
constexpr char magic[] = "FUHSIMPLER1";
constexpr std::size_t largest = 256u << 20; // bytes of a file worth reading

std::uint64_t mixed(std::uint64_t hash, std::uint64_t word) {
    hash = (hash ^ word) * 0x9E3779B97F4A7C15ull;
    return hash ^ (hash >> 29);
}
template <class T> std::uint64_t hashOf(std::uint64_t hash, const T* data, std::size_t count) {
    const auto* bytes = reinterpret_cast<const char*>(data);
    std::size_t size = count * sizeof(T);
    hash = mixed(hash, size);
    for (; size >= 8; size -= 8, bytes += 8) { std::uint64_t word; std::memcpy(&word, bytes, 8); hash = mixed(hash, word); }
    std::uint64_t rest = 0;
    std::memcpy(&rest, bytes, size);
    return mixed(hash, rest);
}
/// The same point in every frame.
std::uint64_t pointOf(const SimplifyCache::Frames& frames, std::size_t v) {
    std::uint64_t hash = 1;
    for (const auto& frame : frames) hash = hashOf(hash, &frame.vertices[v * floats], floats);
    return hash;
}
bool alike(const SimplifyCache::Frames& frames) {
    return std::all_of(frames.begin(), frames.end(), [&](const auto& f) { return f.vertices.size() == frames[0].vertices.size() && f.indices == frames[0].indices; });
}
SimplifyCache::Frames rebuilt(const SimplifyCache::Frames& from, const std::vector<std::uint32_t>& sources, const std::vector<std::uint32_t>& indices) {
    SimplifyCache::Frames out(from.size());
    for (std::size_t f = 0; f < from.size(); ++f) {
        out[f].indices = indices;
        out[f].vertices.resize(sources.size() * floats);
        for (std::size_t i = 0; i < sources.size(); ++i) std::copy_n(&from[f].vertices[sources[i] * floats], floats, &out[f].vertices[i * floats]);
    }
    return out;
}
} // namespace

void SimplifyCache::open(const std::filesystem::path& file, const std::string& stamp) {
    file_ = file;
    head_ = std::string(magic) + '\n' + stamp + '\n';
    known_.clear();
    changed_ = false;
    std::error_code code;
    if (const auto size = std::filesystem::file_size(file, code); code || size > largest) return;
    std::ifstream in(file, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    if (bytes.compare(0, head_.size(), head_) != 0) return;
    std::size_t at = head_.size();
    const auto number = [&](std::uint64_t& value) {
        if (bytes.size() - at < 8) return false;
        std::memcpy(&value, bytes.data() + at, 8);
        at += 8;
        return true;
    };
    const auto list = [&](std::vector<std::uint32_t>& values) {
        std::uint64_t count;
        if (!number(count) || count > (bytes.size() - at) / 4) return false;
        values.resize(std::size_t(count));
        if (count) std::memcpy(values.data(), bytes.data() + at, values.size() * 4);
        at += values.size() * 4;
        return true;
    };
    decltype(known_) found;
    while (at < bytes.size()) {
        std::uint64_t key, levels;
        if (!number(key) || !number(levels) || levels > 8) return; // damaged: none of it
        auto& entry = found[key];
        entry.resize(std::size_t(levels));
        for (auto& level : entry) if (!list(level.sources) || !list(level.indices)) return;
    }
    known_ = std::move(found);
}

std::vector<SimplifyCache::Frames> SimplifyCache::simpler(const Frames& frames, int levels, bool chained) {
    std::vector<Frames> result;
    levels = std::clamp(levels, 0, 8);
    if (frames.empty() || levels == 0) return result;
    if (!alike(frames)) { // clouds and flames: every frame is a mesh of its own, as for the simplifier
        result.assign(std::size_t(levels), {});
        for (const auto& frame : frames) {
            auto one = simpler({frame}, levels, chained);
            for (std::size_t l = 0; l < result.size(); ++l) result[l].push_back(std::move(one[l][0]));
        }
        return result;
    }
    const bool storable = !file_.empty() && !frames[0].vertices.empty();
    std::uint64_t key = mixed(std::uint64_t(levels) * 2 + chained, frames.size());
    if (storable) {
        key = hashOf(key, frames[0].indices.data(), frames[0].indices.size());
        for (const auto& frame : frames) key = hashOf(key, frame.vertices.data(), frame.vertices.size());
        if (const auto known = known_.find(key); known != known_.end()) {
            for (const auto& level : known->second) {
                const auto& from = chained && !result.empty() ? result.back() : frames;
                const auto points = from[0].vertexCount();
                const auto count = level.sources.size();
                if (std::any_of(level.sources.begin(), level.sources.end(), [&](auto v) { return v >= points; }) ||
                    std::any_of(level.indices.begin(), level.indices.end(), [&](auto v) { return v >= count; })) break;
                result.push_back(rebuilt(from, level.sources, level.indices));
            }
            if (result.size() == std::size_t(levels)) return result;
            result.clear();
        }
    }
    ++computed_;
    std::vector<Level> entry;
    for (int i = 0; i < levels; ++i) {
        const auto& from = chained && i > 0 ? result.back() : frames;
        fuhgl::render::SimplifyOptions options;
        options.targetRatio = chained ? 0.5f : std::pow(0.5f, float(i + 1));
        options.preserveDetail = 1.f;
        auto made = fuhgl::render::simplifyFrames(from, options);
        if (storable) { // which points were kept?
            std::unordered_map<std::uint64_t, std::uint32_t> points;
            for (std::size_t v = 0; v < from[0].vertexCount(); ++v) points.emplace(pointOf(from, v), std::uint32_t(v));
            Level level;
            level.indices.assign(made[0].indices.begin(), made[0].indices.end());
            for (std::size_t v = 0; v < made[0].vertexCount(); ++v)
                if (const auto source = points.find(pointOf(made, v)); source != points.end()) level.sources.push_back(source->second);
            const auto again = rebuilt(from, level.sources, level.indices);
            const bool exact = std::equal(made.begin(), made.end(), again.begin(), [](const auto& a, const auto& b) { return a.indices == b.indices && a.vertices == b.vertices; });
            if (exact) entry.push_back(std::move(level));
        }
        result.push_back(std::move(made));
    }
    if (entry.size() == std::size_t(levels)) known_[key] = std::move(entry), changed_ = true;
    return result;
}

void SimplifyCache::save() {
    if (!changed_ || file_.empty()) return;
    changed_ = false;
    std::string bytes = head_;
    const auto number = [&](std::uint64_t value) { bytes.append(reinterpret_cast<const char*>(&value), 8); };
    const auto list = [&](const std::vector<std::uint32_t>& values) {
        number(values.size());
        bytes.append(reinterpret_cast<const char*>(values.data()), values.size() * 4);
    };
    for (const auto& [key, levels] : known_) {
        number(key), number(levels.size());
        for (const auto& level : levels) list(level.sources), list(level.indices);
    }
    if (bytes.size() > largest) { known_.clear(); return; } // starts afresh the next time
    std::error_code code;
    std::filesystem::create_directories(file_.parent_path(), code);
    auto temporary = file_;
    temporary += ".tmp"; // whole or not at all
    std::ofstream to(temporary, std::ios::binary | std::ios::trunc);
    to.write(bytes.data(), std::streamsize(bytes.size()));
    to.close();
    if (to) std::filesystem::rename(temporary, file_, code);
    if (!to || code) std::filesystem::remove(temporary, code);
}

} // namespace fuhgame::project
