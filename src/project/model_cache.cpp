#include <fuhgame/project/model_cache.hpp>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <type_traits>

namespace fuhgame::project {
namespace {
constexpr char magic[] = "FUHMODELS6";
constexpr std::uint64_t largest = std::uint64_t(1) << 31; // bytes in one block

// One description for both directions: Out appends, In checks every length against what is left.
struct Out {
    std::string bytes;
    void raw(const void* data, std::size_t size) { bytes.append(static_cast<const char*>(data), size); }
    template <class T> bool value(const T& v) { static_assert(std::is_trivially_copyable_v<T>); raw(&v, sizeof v); return true; }
    bool block(const std::string& v) { value(std::uint64_t(v.size())); raw(v.data(), v.size()); return true; }
    template <class T> bool block(const std::vector<T>& v) { value(std::uint64_t(v.size())); raw(v.data(), v.size() * sizeof(T)); return true; }
    template <class T, class Each> bool list(const std::vector<T>& v, Each each) {
        value(std::uint64_t(v.size()));
        for (const auto& item : v) each(item);
        return true;
    }
};
struct In {
    const char* at;
    const char* end;
    bool raw(void* data, std::size_t size) {
        if (std::size_t(end - at) < size) return false;
        if (size) std::memcpy(data, at, size);
        at += size;
        return true;
    }
    template <class T> bool value(T& v) { return raw(&v, sizeof v); }
    bool count(std::uint64_t& n, std::size_t each) { return value(n) && n < largest && n * each <= std::uint64_t(end - at); }
    bool block(std::string& v) { std::uint64_t n; if (!count(n, 1)) return false; v.assign(at, std::size_t(n)); at += n; return true; }
    template <class T> bool block(std::vector<T>& v) {
        std::uint64_t n;
        if (!count(n, sizeof(T))) return false;
        v.resize(std::size_t(n));
        return raw(v.data(), v.size() * sizeof(T));
    }
    template <class T, class Each> bool list(std::vector<T>& v, Each each) {
        std::uint64_t n;
        if (!count(n, 1)) return false;
        v.clear();
        for (std::uint64_t i = 0; i < n; ++i) { v.emplace_back(); if (!each(v.back())) return false; }
        return true;
    }
};

template <class Stream, class Mesh> bool mesh(Stream& s, Mesh& m) { return s.block(m.vertices) && s.block(m.indices); }
template <class Stream, class Model> bool model(Stream& s, Model& m) {
    return s.block(m.name) && s.list(m.frames, [&](auto& frame) { return mesh(s, frame); }) && s.value(m.stride) && mesh(s, m.surface) &&
           s.block(m.surfaceMaterial) && s.value(m.seconds) && s.value(m.lamp) &&
           s.list(m.materials, [&](auto& material) { return s.value(material.color) && s.block(material.material); }) && s.value(m.solid) && s.value(m.stand) && s.value(m.shine) && s.value(m.besideEffect) &&
           s.list(m.sockets, [&](auto& socket) { return s.block(socket.name) && s.value(socket.size) && s.block(socket.frames); }) && s.value(m.fit) &&
           s.list(m.marks, [&](auto& mark) { return s.value(mark.at) && s.block(mark.effect) && s.block(mark.sound) && s.block(mark.socket) && s.value(mark.offset) && s.value(mark.follow); }) &&
           s.list(m.distant, [&](auto& frame) { return mesh(s, frame); });
}
} // namespace

std::string fileStamp(const std::filesystem::path& file) {
    std::error_code code;
    const auto size = std::filesystem::file_size(file, code);
    if (code) return {};
    const auto time = std::filesystem::last_write_time(file, code);
    if (code) return {};
    return std::to_string(size) + '-' + std::to_string(static_cast<long long>(time.time_since_epoch().count()));
}

std::vector<ModelMesh> cachedModels(const std::filesystem::path& file, const std::string& key,
                                    const std::function<std::vector<ModelMesh>()>& build) {
    const std::string head = std::string(magic) + '\n' + key + '\n';
    if (std::ifstream in(file, std::ios::binary); in) {
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        std::vector<ModelMesh> models;
        In from{bytes.data() + head.size(), bytes.data() + bytes.size()};
        if (bytes.compare(0, head.size(), head) == 0 && from.list(models, [&](ModelMesh& m) { return model(from, m); }) && from.at == from.end)
            return models;
    }
    auto models = build();
    Out out;
    out.bytes = head;
    out.list(models, [&](const ModelMesh& m) { return model(out, m); });
    std::error_code code;
    std::filesystem::create_directories(file.parent_path(), code);
    auto temporary = file;
    temporary += ".tmp"; // whole or not at all
    std::ofstream to(temporary, std::ios::binary | std::ios::trunc);
    to.write(out.bytes.data(), std::streamsize(out.bytes.size()));
    to.close();
    if (to) std::filesystem::rename(temporary, file, code);
    if (!to || code) std::filesystem::remove(temporary, code);
    return models;
}

} // namespace fuhgame::project
