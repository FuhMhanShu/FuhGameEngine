#include <fuhgame/project/audio_definition.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/project/media.hpp>
#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/native_modules.hpp>

#include <algorithm>
#include <fstream>
#include <cctype>
#include <set>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fuhgame::project {
namespace fs = std::filesystem;
namespace {

bool fail(std::string& error, const std::string& message) { error = message; return false; }

/// `inner` lies in `outer` (or is it), compared on normalised absolute paths.
bool inside(const fs::path& inner, const fs::path& outer) {
    std::error_code ec;
    const auto a = fs::weakly_canonical(inner, ec).lexically_normal();
    const auto b = fs::weakly_canonical(outer, ec).lexically_normal();
    auto i = a.begin();
    for (auto o = b.begin(); o != b.end(); ++o, ++i) {
        if (o->empty()) continue; // trailing separator
        if (i == a.end() || *i != *o) return false;
    }
    return true;
}

bool writeText(const fs::path& path, const std::string& text, std::uintmax_t& bytes, std::string& error) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out) return fail(error, "Cannot write " + path.string());
    bytes += text.size();
    return true;
}

bool copyFile(const fs::path& from, const fs::path& to, std::uintmax_t& bytes, std::string& error) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    if (ec) return fail(error, "Cannot create " + to.parent_path().string() + ": " + ec.message());
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) return fail(error, "Cannot copy " + from.string() + ": " + ec.message());
    bytes += fs::file_size(to, ec);
    return true;
}

std::string readMe(const Manifest& manifest, const std::string& player) {
    return manifest.name + "\n" + std::string(manifest.name.size(), '=') + "\n\n"
        "Starten\n"
        "  Linux/macOS: ./start.sh    Windows: start.bat\n"
        "  (oder: " + player + " game)\n\n"
        "Steuerung\n"
        "  W A S D / Pfeiltasten  laufen      Leertaste  springen\n"
        "  Maus                   Kamera      C          Kamera wechseln\n"
        "  E                      Tür, benutzen   R      neu anfangen\n"
        "  1 ... 9                Gegenstand benutzen\n"
        "  F5                     speichern   F9         laden\n"
        "  Esc                    Menü (weiter, speichern, laden, neu, beenden)\n\n"
        "Spielstände liegen im Benutzerordner (Linux ~/.local/share/FuhGame/" + manifest.projectId + ",\n"
        "macOS ~/Library/Application Support/FuhGame/" + manifest.projectId + ", Windows %APPDATA%\\FuhGame\\" +
        manifest.projectId + ").\n\n"
        "Benötigt OpenGL 3.1 oder neuer.\n\n"
        "Mitwirkende und Lizenzen\n"
        "  Powered by FuhGameEngine by FuhMhanShu\n"
        "  https://github.com/FuhMhanShu/FuhGameEngine\n"
        "  Powered by FuhGlGraphics by FuhMhanShu\n"
        "  https://github.com/FuhMhanShu/FuhGlGraphics\n"
        "  Powered by FuhGLCore by FuhMhanShu\n"
        "  https://github.com/FuhMhanShu/FuhGLCore\n"
        "  Lizenz dieser drei: PolyForm Noncommercial 1.0.0, nur nichtkommerzielle Nutzung.\n"
        "  Verkauf oder andere kommerzielle Nutzung braucht eine eigene Lizenz: licenses/LICENSING.md\n"
        "  Weitere Bibliotheken (Bullet Physics, miniaudio, stb_vorbis) und ihre\n"
        "  Lizenztexte: Ordner licenses/ (THIRD_PARTY.md).\n";
}
} // namespace

bool collectExportFiles(const fs::path& root, const Manifest& manifest, std::vector<std::string>& files,
                        std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    std::set<std::string> found{"project.json", manifest.startLevel};
    for (const auto& asset : manifest.assets) {
        found.insert(asset.path);
        if (!isFilmPath(asset.path)) continue;
        std::vector<std::string> pictures; // a film is one asset with many files
        if (!filmFiles(root, asset.path, pictures, error)) return false;
        found.insert(pictures.begin(), pictures.end());
    }
    for (const auto& level : manifest.levels) found.insert(level);
    if (!manifest.game.empty()) found.insert(manifest.game);
    if (!manifest.audio.empty()) {
        AudioDefinition audio;
        if (!loadAudioDefinition(root, manifest, audio, error)) return false;
        found.insert(manifest.audio);
        for (const auto& file : audioFiles(audio)) found.insert(file);
    }
    for (const auto& mesh : manifest.meshes) if (!mesh.file.empty()) found.insert(mesh.file);
    std::error_code ec;
    const auto base = fs::weakly_canonical(root, ec);
    // Companions of an asset: its sidecar (<name>.json, e.g. the scale of a
    // heightmap) and the credit files of its folder (README, LICENSE, ...).
    std::set<std::string> companions;
    for (const auto& asset : manifest.assets) {
        const auto relative = fs::u8path(asset.path);
        auto sidecar = relative;
        sidecar.replace_extension(".json");
        if (sidecar != relative) companions.insert(sidecar.generic_u8string());
        const auto folder = relative.parent_path();
        if (folder.empty()) continue;
        for (const auto& entry : fs::directory_iterator(root / folder, ec)) {
            auto name = entry.path().filename().u8string();
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (name.rfind("readme", 0) == 0 || name.rfind("license", 0) == 0 || name.rfind("licence", 0) == 0 ||
                name.rfind("credits", 0) == 0 || name.rfind("attribution", 0) == 0 || name.rfind("copying", 0) == 0)
                companions.insert((folder / entry.path().filename()).generic_u8string());
        }
    }
    for (const auto& relative : companions) {
        const auto path = root / fs::u8path(relative);
        const auto status = fs::symlink_status(path, ec);
        if (!ec && fs::is_regular_file(status) && inside(path, base)) found.insert(relative);
    }
    for (const auto& relative : found) {
        const auto path = root / fs::u8path(relative);
        const auto status = fs::symlink_status(path, ec);
        if (ec || !fs::exists(status)) return fail(error, "Missing project file: " + relative);
        if (fs::is_symlink(status) || !fs::is_regular_file(status))
            return fail(error, "Not a plain file: " + relative);
        if (!inside(path, base)) return fail(error, "File outside the project: " + relative);
    }
    files.assign(found.begin(), found.end());
    error.clear();
    return true;
}

bool exportProject(const fs::path& root, const Manifest& manifest, const fs::path& folder, const ExportSettings& settings,
                   ExportReport& report, std::string& error) {
    if (hasNativeModules(manifest)) return fail(error, "Native modules require a linked game host; stock export is not supported yet");
    std::error_code ec;
    if (folder.empty() || !folder.is_absolute()) return fail(error, "Export folder must be an absolute path");
    if (inside(folder, root) || inside(root, folder))
        return fail(error, "Export folder must be outside the project folder");
    const auto playerStatus = fs::status(settings.player, ec);
    if (settings.player.empty() || !fs::is_regular_file(playerStatus))
        return fail(error, "Player program not found: " + settings.player.string());
    if (settings.licenses.empty() || !fs::is_regular_file(settings.licenses / "LICENSE", ec) ||
        !fs::is_regular_file(settings.licenses / "THIRD_PARTY.md", ec))
        return fail(error, "Licence texts not found (LICENSE, THIRD_PARTY.md) in " + settings.licenses.string());
    bool created = false;
    if (fs::exists(folder, ec)) {
        if (!fs::is_directory(folder, ec) || !fs::is_empty(folder, ec))
            return fail(error, "Export folder must be new or empty: " + folder.string());
    } else {
        if (!fs::create_directories(folder, ec) || ec) return fail(error, "Cannot create " + folder.string());
        created = true;
    }
    ExportReport result;
    result.folder = folder;
    // From here on, a failure removes what was written.
    const auto cleanUp = [&] {
        if (created) fs::remove_all(folder, ec);
        else for (const auto& entry : fs::directory_iterator(folder, ec)) fs::remove_all(entry.path(), ec);
        return false;
    };
    if (!collectExportFiles(root, manifest, result.gameFiles, error)) return cleanUp();
    for (const auto& relative : result.gameFiles)
        if (!copyFile(root / fs::u8path(relative), folder / "game" / fs::u8path(relative), result.bytes, error))
            return cleanUp();
    const auto playerName = settings.player.filename();
    if (!copyFile(settings.player, folder / playerName, result.bytes, error)) return cleanUp();
    fs::permissions(folder / playerName, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add, ec);
    for (auto it = fs::recursive_directory_iterator(settings.licenses, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const auto relative = fs::relative(it->path(), settings.licenses, ec);
        if (!copyFile(it->path(), folder / "licenses" / relative, result.bytes, error)) return cleanUp();
    }
    const std::string player = playerName.string();
    const std::string unixName = player.size() > 4 && player.substr(player.size() - 4) == ".exe"
        ? player.substr(0, player.size() - 4) : player;
    if (!writeText(folder / "start.sh", "#!/bin/sh\ncd \"$(dirname \"$0\")\" || exit 1\nexec ./" + unixName + " game \"$@\"\n",
                   result.bytes, error) ||
        !writeText(folder / "start.bat", "@echo off\r\ncd /d \"%~dp0\"\r\n" + unixName + ".exe game %*\r\n", result.bytes, error) ||
        !writeText(folder / "LIESMICH.txt", readMe(manifest, player), result.bytes, error))
        return cleanUp();
    fs::permissions(folder / "start.sh", fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add, ec);
    // The copy must load on its own.
    Manifest copied;
    LevelDocument level;
    GameProject game;
    if (!loadManifest(folder / "game", copied, error) || !loadStartLevel(folder / "game", copied, level, error) ||
        !loadGameProject(folder / "game", copied, game, error)) {
        error = "The exported game does not load: " + error;
        return cleanUp();
    }
    report = std::move(result);
    error.clear();
    return true;
}

fs::path executablePath(const char* argv0) {
    std::error_code ec;
#if defined(_WIN32)
    wchar_t buffer[32768];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, DWORD(sizeof buffer / sizeof buffer[0]));
    if (length > 0 && length < sizeof buffer / sizeof buffer[0]) return fs::path(std::wstring(buffer, length));
#elif defined(__APPLE__)
    char buffer[4096];
    std::uint32_t size = sizeof buffer;
    if (_NSGetExecutablePath(buffer, &size) == 0) {
        const auto path = fs::weakly_canonical(fs::path(buffer), ec);
        if (!ec) return path;
    }
#else
    const auto self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return self;
#endif
    if (!argv0 || !*argv0) return {};
    const auto path = fs::weakly_canonical(fs::path(argv0), ec);
    return ec ? fs::path(argv0) : path;
}

} // namespace fuhgame::project
