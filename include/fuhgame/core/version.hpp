#pragma once

namespace fuhgame {

/// Version strings from the linked libraries. Both point to immutable storage
/// valid for the lifetime of the program and require no graphics context.
struct BuildInfo {
    const char* engineVersion;
    const char* graphicsVersion;
};

/// Read the runtime versions for startup diagnostics and package verification.
BuildInfo buildInfo() noexcept;

} // namespace fuhgame
