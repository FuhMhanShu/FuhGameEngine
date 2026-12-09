#pragma once

#include <fuhglgraphics/io/json.hpp>

namespace fuhgame {

/// Resolve a flat JSON object of named engine/game settings. The defaults
/// declare each setting's name and JSON type. Dots in names are literal,
/// e.g. "phys.debug". An override replaces the entire value at that key.
///
/// Pass the argument count and vector after removing the executable name.
/// Accepts one optional --config PATH and repeated --set KEY=JSON pairs.
/// File settings always precede command-line overrides, regardless of argument
/// order. Later --set values win. On failure, error describes the problem and
/// output retains its previous value. Defaults and output may be the same object.
bool loadConfiguration(const fuhglgraphics::io::Json& defaults, int argumentCount,
                       const char* const arguments[], fuhglgraphics::io::Json& output,
                       std::string& error);

} // namespace fuhgame
