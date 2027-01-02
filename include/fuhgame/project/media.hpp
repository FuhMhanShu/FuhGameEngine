#pragma once

/// @file media.hpp
/// @brief Pictures and films of a project (CIN-10): one small interface for everything that delivers pictures over time, the engine's own
/// film format and a player that reads ahead on a thread of its own. No graphics and no codec of somebody else: a film is a series of
/// .png or .jpg files, its sound is an ordinary sound or voice of the scene. A game may add a format with MediaFormats::add.

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fuhgame::project {

/// *.film.json:  {"formatVersion": 1, "pictures": "intro/####.jpg", "first": 1, "count": 96, "rate": 12}
/// `pictures` is relative to the document, #### stands for the number with at least so many digits.
struct FilmDefinition {
    static constexpr int currentFormatVersion = 1, maxCount = 20000;
    std::string pictures;
    int first = 1, count = 1;
    double rate = 12.0;                 ///< pictures per second, 1..60
    bool operator==(const FilmDefinition& other) const noexcept { return pictures == other.pictures && first == other.first && count == other.count && rate == other.rate; }
};
bool isFilmPath(std::string_view path) noexcept;
bool parseFilm(const std::string& json, FilmDefinition& output, std::string& error);
/// Project path of a picture, `index` from 0. `document`: the project path of the film.
std::string filmPicture(const FilmDefinition& film, const std::string& document, int index);
/// Reads the document and returns the project paths of all its pictures, e.g. for an export. Does not open them.
bool filmFiles(const std::filesystem::path& root, const std::string& document, std::vector<std::string>& files, std::string& error);

struct MediaPicture {
    double at = 0.0;                    ///< milliseconds from the start
    int width = 0, height = 0;
    std::vector<unsigned char> rgba;    ///< the first row is the top one
};
/// One opened picture or film. Only the thread of its player calls it.
class MediaReader {
public:
    static constexpr int largest = 2048; ///< pixels per side; a player refuses more
    virtual ~MediaReader() = default;
    /// The next picture in order. False: the end, or with an `error` a broken file.
    virtual bool next(MediaPicture& output, std::string& error) = 0;
    /// next() goes on with the picture that is shown at this moment.
    virtual bool seek(double milliseconds) = 0;
};
using MediaOpener = std::function<std::unique_ptr<MediaReader>(const std::filesystem::path& root, const std::string& path, std::string& error)>;

/// Who reads which file. Knows .png, .jpg, .jpeg and .film.json from the start.
class MediaFormats {
public:
    MediaFormats();
    /// `ending` with the dot, lower case. The last one added wins.
    void add(std::string ending, MediaOpener opener);
    bool knows(const std::string& path) const;
    std::unique_ptr<MediaReader> open(const std::filesystem::path& root, const std::string& path, std::string& error) const;
private:
    const MediaOpener* find(const std::string& path) const;
    std::vector<std::pair<std::string, MediaOpener>> openers_;
};

/// Plays one file to the clock of somebody else: late pictures are left out, never more than `ahead` are kept.
class MediaPlayer {
public:
    static constexpr std::size_t ahead = 4;
    MediaPlayer(std::unique_ptr<MediaReader> reader);
    ~MediaPlayer();
    MediaPlayer(const MediaPlayer&) = delete;
    MediaPlayer& operator=(const MediaPlayer&) = delete;
    /// True and a new picture, when another one has to be shown at this moment. After the end the last one stays. `wait`: until it is there, for tests and recordings.
    bool take(double milliseconds, MediaPicture& output, bool wait = false);
    /// Why it stopped early, "" = it did not.
    std::string error() const;
    std::size_t leftOut() const;        ///< pictures that came too late
private:
    void work();
    std::unique_ptr<MediaReader> reader_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<MediaPicture> ready_;
    double wanted_ = 0.0, shown_ = -1.0, target_ = 0.0;
    bool done_ = false, stop_ = false, jump_ = false;
    std::size_t leftOut_ = 0;
    std::string error_;
    std::thread thread_;                ///< last: starts when everything else is there
};

} // namespace fuhgame::project
