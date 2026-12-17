#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <string>

namespace fuhgame::editor {

/// A validated download request of the geo_import tool (WGS84 degrees).
struct GeoRequest {
    std::array<double, 4> bbox{}; ///< lonMin, latMin, lonMax, latMax
    int zoom = 13;                ///< Terrain tile zoom (~15 m per pixel at 13).
    bool features = true;         ///< Also fetch OpenStreetMap features (Overpass API).
};

/// Writes <prefix>.png + <prefix>.json (heightmap and sidecar) and, with
/// features, <prefix>_osm.json. Must not touch any other file.
using GeoFetcher = std::function<bool(const GeoRequest&, const std::filesystem::path& prefix, std::string& error)>;

/// The FuhGlGraphics geo tools (fetch_terrarium.py, fetch_osm.py from
/// tools/geo_prep) run as child processes without a shell. Child output goes
/// to stderr so a stdio MCP channel stays clean. Network access is needed.
GeoFetcher scriptGeoFetcher(std::filesystem::path python, std::filesystem::path scriptsDirectory);

/// Python and script locations from FUHGAME_PYTHON / FUHGAME_GEO_PREP_DIR, else
/// from the build (the FuhGlGraphics source used for this engine). Empty when
/// neither is available; geo_import then reports that downloads are not set up.
GeoFetcher defaultGeoFetcher();

/// Resolves a place name to a WGS84 bbox and display name (runs geocode.py,
/// Nominatim). Used by geo_import's `place` argument.
using GeoResolver = std::function<bool(const std::string& query, std::array<double, 4>& bbox,
                                       std::string& displayName, std::string& error)>;

/// Downloads a square OSM raster map preview around a center (map_preview.py):
/// writes <prefix>.png + <prefix>.json (webmercator sidecar). Drives the editor's
/// interactive map; must not touch any other file.
using MapPreviewFetcher = std::function<bool(double lon, double lat, int zoom, int size,
                                             const std::filesystem::path& prefix, std::string& error)>;

GeoResolver scriptGeoResolver(std::filesystem::path python, std::filesystem::path scriptsDirectory);
GeoResolver defaultGeoResolver();
MapPreviewFetcher scriptMapPreviewFetcher(std::filesystem::path python, std::filesystem::path scriptsDirectory);
MapPreviewFetcher defaultMapPreviewFetcher();

/// Pure math: square bbox around (lon, lat) covering `radiusMeters` in each
/// direction (WGS84 degree deltas via the haversine scale). False on bad input.
bool bboxFromCenterRadius(double lon, double lat, double radiusMeters, std::array<double, 4>& bbox);

} // namespace fuhgame::editor
