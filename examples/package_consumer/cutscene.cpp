// A cutscene in a program that knows nothing but the installed SDK: no window, no Player, no graphics card.
// Plays examples/cutscene_demo from a folder, decides at the question, hears the event and reads the film of the journey.
#include <fuhgame/project/media.hpp>
#include <fuhgame/runtime/cinematic.hpp>

#include <iostream>

int main(int argc, char** argv) {
    namespace project = fuhgame::project;
    namespace runtime = fuhgame::runtime;
    const std::filesystem::path root = argc > 1 ? argv[1] : "examples/cutscene_demo";
    std::string error;
    project::Manifest manifest;
    runtime::CinematicHost scenes;
    if (!project::loadManifest(root, manifest, error) || !scenes.load(root, manifest, error)) { std::cerr << error << '\n'; return 1; }

    runtime::CinematicStage stage; // where things are is the business of the game
    stage.place = [](const std::string&, fuhgl::math::Vec3& at, float& yaw) { at = {}, yaw = 0.f; return true; };
    fuhgame::entity::Registry registry;
    registry.emplace<runtime::PlayCinematic>(registry.create(), runtime::PlayCinematic{"story"});
    std::size_t voices = 0, pictures = 0;
    std::string heard;
    for (int step = 0; step < 60 * 60; ++step) {
        const auto out = scenes.step(registry, 1.0 / 60.0);
        voices += out.voices.size();
        if (scenes.choosing()) scenes.choose(1); // "I have to move on"
        pictures += scenes.frame(stage).view.has_value();
        registry.each<runtime::CinematicEvent>([&](fuhgame::entity::Entity, runtime::CinematicEvent& event) { if (heard.find(event.event) == std::string::npos) heard += event.event + " "; });
        if (out.ended) break;
    }
    if (scenes.playing() || voices != 2 || pictures < 1000 || heard != "leave story-told ") { std::cerr << "Unexpected: " << voices << " voices, " << pictures << " pictures, events " << heard << '\n'; return 1; }

    // A format of its own beside the built-in ones, then the film as it stands in the project.
    struct Blank final : project::MediaReader {
        bool next(project::MediaPicture& out, std::string&) override { out = {0.0, 1, 1, {0, 0, 0, 255}}; return !std::exchange(done, true); }
        bool seek(double) override { done = false; return true; }
        bool done = false;
    };
    project::MediaFormats formats;
    formats.add(".blank", [](const std::filesystem::path&, const std::string&, std::string&) { return std::make_unique<Blank>(); });
    if (!formats.open(root, "any.blank", error)) { std::cerr << error << '\n'; return 1; }
    project::MediaPlayer film(formats.open(root, "pictures/dawn.film.json", error));
    project::MediaPicture picture;
    if (!film.take(2500.0, picture, true) || picture.width != 480 || picture.at != 2500.0) { std::cerr << "The film does not play: " << film.error() << '\n'; return 1; }
    std::cout << "Cutscene played: " << pictures << " pictures, " << voices << " voices, events " << heard << '\n';
    return 0;
}
