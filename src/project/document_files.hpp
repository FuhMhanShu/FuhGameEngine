#pragma once

#include <filesystem>
#include <string>

namespace fuhgame::project::detail {
/// Bounded reads of existing project files and atomic replacement of a
/// regular file in an existing project directory, sharing manifest checks.
bool readProjectDocument(const std::filesystem::path& root, const std::string& relativePath,
                         std::size_t limit, std::string& output, std::string& error);
bool writeProjectDocument(const std::filesystem::path& root, const std::string& relativePath,
                          const std::string& text, std::string& error);
/// Publish a complete new file without replacing an existing entry, including
/// a dangling symlink. Fails cleanly on filesystems without hard-link support.
bool createProjectDocument(const std::filesystem::path& root, const std::string& relativePath,
                           const std::string& text, std::string& error);
} // namespace fuhgame::project::detail
