#pragma once

/// @file simplify_cache.hpp
/// @brief Remembers how meshes were simplified for the distance, so that only the first start has to work it out.
/// A level of detail keeps some of the original points, hence a few numbers per level are enough.

#include <fuhgl/render/mesh.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace fuhgame::project {

class SimplifyCache {
public:
    using Frames = std::vector<fuhgl::render::MeshData>;

    /// Use this file. `stamp` must change with the program (fileStamp(executablePath(argv[0]))): a new simplifier may
    /// decide differently. A missing, damaged or foreign file only costs time. Without open() nothing is stored.
    void open(const std::filesystem::path& file, const std::string& stamp);
    /// `levels` simpler versions of the frames of one animation or of one still mesh, each with about half the triangles of the
    /// one before, colours and edges preserved. `chained`: made from the one before (faster), else from the original (finer).
    std::vector<Frames> simpler(const Frames& frames, int levels, bool chained);
    /// Write what is new. Does nothing when all was known.
    void save();
    std::size_t computed() const noexcept { return computed_; } ///< meshes that were not in the file

private:
    struct Level { std::vector<std::uint32_t> sources, indices; };
    std::filesystem::path file_;
    std::string head_;
    std::unordered_map<std::uint64_t, std::vector<Level>> known_;
    std::size_t computed_ = 0;
    bool changed_ = false;
};

} // namespace fuhgame::project
