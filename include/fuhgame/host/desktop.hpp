#pragma once

#include <fuhgame/project/native_modules.hpp>

namespace fuhgame::host {

/// Run the existing desktop editor (including --mcp and --screenshot) with
/// game-owned, statically linked native modules. Call once from main on the
/// platform's UI thread using the original argc/argv. No dynamic code loading.
int runEditor(int argc, char** argv, project::NativeModuleCatalog modules = {});

/// Run the existing standalone desktop player with the same linked catalog.
/// The original player CLI, rendering and lifecycle are retained. Native
/// module projects cannot save/load or use the stock export until the custom
/// state and export contracts have been implemented.
int runPlayer(int argc, char** argv, project::NativeModuleCatalog modules = {});

} // namespace fuhgame::host
