#include <fuhgame/project/media.hpp>
#include <fuhgame/project/manifest.hpp>

#include "document_files.hpp"
#include "document_validation.hpp"

#include <fuhglgraphics/io/image.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace fuhgame::project {
namespace fs = std::filesystem;
using namespace detail;
namespace {
constexpr std::uintmax_t largestFile = 64u * 1024u * 1024u;
std::string lower(std::string text) { for (auto& c : text) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a'); return text; }
bool endsWith(const std::string& text, const std::string& end) { return text.size() > end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0; }

bool loadPicture(const fs::path& root, const std::string& path, MediaPicture& out, std::string& error) {
    fs::path file;
    std::error_code ec;
    if (!resolveProjectFile(root, path, file, error)) return false;
    const auto size = fs::file_size(file, ec);
    if (ec || size > largestFile) return fail(error, (ec ? "Cannot read the picture " : "Picture file is too large: ") + path);
    std::ifstream in(file, std::ios::binary);
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in), {}};
    fuhglgraphics::io::ImageData image;
    std::string why;
    if (!fuhglgraphics::io::decodeImage(bytes, image, &why) || !image.valid()) return fail(error, "Cannot decode " + path + (why.empty() ? "" : ": " + why));
    out.width = image.width, out.height = image.height, out.rgba = std::move(image.rgba);
    return true;
}

class StillReader final : public MediaReader {
public:
    StillReader(fs::path root, std::string path) : root_(std::move(root)), path_(std::move(path)) {}
    bool next(MediaPicture& out, std::string& error) override {
        if (std::exchange(done_, true)) return false;
        out.at = 0.0;
        return loadPicture(root_, path_, out, error);
    }
    bool seek(double) override { done_ = false; return true; }
private:
    fs::path root_;
    std::string path_;
    bool done_ = false;
};
class FilmReader final : public MediaReader {
public:
    FilmReader(fs::path root, std::string document, FilmDefinition film) : root_(std::move(root)), document_(std::move(document)), film_(std::move(film)) {}
    bool next(MediaPicture& out, std::string& error) override {
        if (index_ >= film_.count) return false;
        out.at = double(index_) * 1000.0 / film_.rate;
        return loadPicture(root_, filmPicture(film_, document_, index_++), out, error);
    }
    bool seek(double ms) override { index_ = int(std::clamp(std::floor(ms * film_.rate / 1000.0 + 1e-6), 0.0, double(film_.count - 1))); return true; }
private:
    fs::path root_;
    std::string document_;
    FilmDefinition film_;
    int index_ = 0;
};
} // namespace

bool isFilmPath(std::string_view path) noexcept {
    constexpr std::string_view end = ".film.json";
    if (path.size() <= end.size()) return false;
    path.remove_prefix(path.size() - end.size());
    return std::equal(path.begin(), path.end(), end.begin(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? char(a - 'A' + 'a') : a) == b; });
}

bool parseFilm(const std::string& json, FilmDefinition& output, std::string& error) {
    using fuhglgraphics::io::Json;
    Json root;
    if (!fuhglgraphics::io::parseJson(json, root, &error)) return fail(error, "Film: " + error);
    if (!root.isObject()) return fail(error, "Film: expected an object");
    for (const auto& one : root.obj)
        if (one.first != "formatVersion" && one.first != "pictures" && one.first != "first" && one.first != "count" && one.first != "rate") return fail(error, "Film: unknown field " + one.first);
    const auto number = [&](const char* name, double least, double most, bool whole, double& out) {
        if (!root.contains(name)) return fail(error, std::string("Film: ") + name + " is missing");
        const auto& at = root.at(name);
        if (!at.isNumber() || !std::isfinite(at.number) || at.number < least || at.number > most || (whole && at.number != std::floor(at.number))) return fail(error, std::string("Film: ") + name + " is out of range");
        out = at.number;
        return true;
    };
    double version = 0.0, first = 0.0, count = 0.0;
    FilmDefinition film;
    if (!number("formatVersion", 1, FilmDefinition::currentFormatVersion, true, version) || !number("first", 0, 1e6, true, first) || !number("count", 1, FilmDefinition::maxCount, true, count) || !number("rate", 1, 60, false, film.rate)) return false;
    film.first = int(first), film.count = int(count);
    if (!root.contains("pictures") || !root.at("pictures").isString()) return fail(error, "Film: pictures is missing");
    film.pictures = root.at("pictures").str;
    const auto digits = std::count(film.pictures.begin(), film.pictures.end(), '#');
    const auto at = film.pictures.find('#');
    if (digits < 1 || digits > 8 || film.pictures.compare(at, std::size_t(digits), std::string(std::size_t(digits), '#')) != 0) return fail(error, "Film: pictures needs one group of # for the number");
    const auto name = lower(film.pictures);
    if (!endsWith(name, ".png") && !endsWith(name, ".jpg") && !endsWith(name, ".jpeg")) return fail(error, "Film: pictures must be .png or .jpg");
    if (film.pictures.find("..") != std::string::npos || film.pictures.find_first_of("\\:") != std::string::npos || film.pictures.front() == '/') return fail(error, "Film: pictures must be a path below the document");
    output = std::move(film);
    error.clear();
    return true;
}

std::string filmPicture(const FilmDefinition& film, const std::string& document, int index) {
    const auto at = film.pictures.find('#'), digits = std::size_t(std::count(film.pictures.begin(), film.pictures.end(), '#'));
    auto number = std::to_string(film.first + index);
    if (number.size() < digits) number.insert(0, digits - number.size(), '0');
    const auto slash = document.rfind('/');
    return (slash == std::string::npos ? std::string() : document.substr(0, slash + 1)) + film.pictures.substr(0, at) + number + film.pictures.substr(at + digits);
}

bool filmFiles(const fs::path& root, const std::string& document, std::vector<std::string>& files, std::string& error) {
    std::string text;
    FilmDefinition film;
    if (!readProjectDocument(root, document, 65536, text, error)) return false;
    if (!parseFilm(text, film, error)) return fail(error, document + ": " + error);
    files.clear();
    for (int i = 0; i < film.count; ++i) files.push_back(filmPicture(film, document, i));
    return true;
}

MediaFormats::MediaFormats() {
    for (const char* ending : {".png", ".jpg", ".jpeg"})
        add(ending, [](const fs::path& root, const std::string& path, std::string&) { return std::make_unique<StillReader>(root, path); });
    add(".film.json", [](const fs::path& root, const std::string& path, std::string& error) -> std::unique_ptr<MediaReader> {
        std::string text;
        FilmDefinition film;
        if (!readProjectDocument(root, path, 65536, text, error) || !parseFilm(text, film, error)) return nullptr;
        return std::make_unique<FilmReader>(root, path, std::move(film));
    });
}
void MediaFormats::add(std::string ending, MediaOpener opener) { if (ending.size() > 1 && opener) openers_.insert(openers_.begin(), {lower(std::move(ending)), std::move(opener)}); }
const MediaOpener* MediaFormats::find(const std::string& path) const {
    const auto name = lower(path);
    for (const auto& [ending, opener] : openers_) if (endsWith(name, ending)) return &opener;
    return nullptr;
}
bool MediaFormats::knows(const std::string& path) const { return find(path) != nullptr; }
std::unique_ptr<MediaReader> MediaFormats::open(const fs::path& root, const std::string& path, std::string& error) const {
    const auto* opener = find(path);
    if (!opener) { error = "No reader for " + path; return nullptr; }
    error.clear();
    auto reader = (*opener)(root, path, error);
    if (!reader && error.empty()) error = "Cannot open " + path;
    return reader;
}

MediaPlayer::MediaPlayer(std::unique_ptr<MediaReader> reader) : reader_(std::move(reader)) { thread_ = std::thread([this] { work(); }); }
MediaPlayer::~MediaPlayer() {
    { const std::lock_guard<std::mutex> lock(mutex_); stop_ = true; }
    changed_.notify_all();
    thread_.join();
}
void MediaPlayer::work() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stop_) {
        changed_.wait(lock, [&] { return stop_ || jump_ || (!done_ && ready_.size() < ahead); });
        if (stop_) return;
        const bool jump = std::exchange(jump_, false);
        const double to = wanted_;
        lock.unlock();
        MediaPicture one;
        std::string why;
        bool good = reader_ != nullptr;
        try { // a reader of a game must not end the program
            if (good && jump) good = reader_->seek(to);
            if (good) good = reader_->next(one, why);
        } catch (const std::exception& problem) { good = false, why = problem.what(); }
        if (good && (one.width <= 0 || one.height <= 0 || one.width > MediaReader::largest || one.height > MediaReader::largest || one.rgba.size() != std::size_t(one.width) * std::size_t(one.height) * 4)) good = false, why = "Picture size is not supported, at most 2048 pixels per side";
        lock.lock();
        if (jump_ && (!good || one.at > wanted_)) continue; // meanwhile somewhere else
        if (good) ready_.push_back(std::move(one)); else done_ = true, error_ = why;
        changed_.notify_all();
    }
}
bool MediaPlayer::take(double ms, MediaPicture& output, bool wait) {
    std::unique_lock<std::mutex> lock(mutex_);
    const bool back = ms < wanted_ - 1.0;
    const bool far = !done_ && ms > std::max({ready_.empty() ? 0.0 : ready_.back().at, shown_, target_}) + 1000.0; // reading every picture up to there would take longer
    wanted_ = ms;
    if (back || far) target_ = ms, jump_ = true, done_ = false, shown_ = -1.0, ready_.clear(), changed_.notify_all();
    bool found = false;
    for (;;) {
        while (!ready_.empty() && ready_.front().at <= ms + 1e-6) {
            if (found) ++leftOut_;
            output = std::move(ready_.front());
            ready_.pop_front();
            found = true;
        }
        changed_.notify_all();
        if (!wait || (!jump_ && (done_ || !ready_.empty()))) break; // what is ready now comes later
        changed_.wait(lock);
    }
    if (found) shown_ = output.at;
    return found;
}
std::string MediaPlayer::error() const { const std::lock_guard<std::mutex> lock(mutex_); return error_; }
std::size_t MediaPlayer::leftOut() const { const std::lock_guard<std::mutex> lock(mutex_); return leftOut_; }

} // namespace fuhgame::project
