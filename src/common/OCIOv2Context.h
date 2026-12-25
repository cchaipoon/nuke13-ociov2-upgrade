#pragma once

#include <OpenColorIO/OpenColorIO.h>
#include <DDImage/Row.h>
#include <DDImage/ChannelSet.h>

#include <string>
#include <vector>
#include <utility>

namespace OCIO = OCIO_NAMESPACE;

namespace OCIOv2Nuke {

// Default built-in config URI (resolves to latest Studio ACES config in OCIO 2.6+)
constexpr const char* kDefaultConfigURI = "ocio://studio-config-latest";
constexpr const char* kEnvVarName       = "OCIO_V2";

// Resolve effective config URI: explicit knob -> OCIO_V2 env -> built-in studio-config-latest
std::string resolveConfigURI(const std::string& explicitPath);

// Load (with thread-safe cache) an OCIO v2 Config from a file path or ocio:// URI.
// Throws OCIO::Exception on error.
OCIO::ConstConfigRcPtr loadConfig(const std::string& explicitPath, bool forceReload = false);

// Clear the in-memory config cache (called on explicit Reload).
void clearConfigCache();

// Create an OCIO::Context populated with optional up-to-4 key/value pairs.
OCIO::ConstContextRcPtr makeContext(
    const OCIO::ConstConfigRcPtr& config,
    const std::vector<std::pair<std::string, std::string>>& vars);

// Build CascadingEnumeration-friendly menu list (Family/Name) and parallel raw names.
struct ColorSpaceMenu {
    std::vector<std::string> menuEntries; // e.g. "ACES/ACEScg" or "Utility/Raw"
    std::vector<std::string> rawNames;    // e.g. "ACEScg"
};

ColorSpaceMenu buildColorSpaceMenu(const OCIO::ConstConfigRcPtr& config, bool includeNamedTransforms = true);

// Build Display and View lists from an OCIO v2 config.
std::vector<std::string> getDisplays(const OCIO::ConstConfigRcPtr& config);
std::vector<std::string> getViews(const OCIO::ConstConfigRcPtr& config, const std::string& display);
std::vector<std::string> getLooks(const OCIO::ConstConfigRcPtr& config);
std::vector<std::string> getNamedTransforms(const OCIO::ConstConfigRcPtr& config);

// Extract raw colorspace name from a cascading menu entry (or return as-is if already raw).
std::string extractRawName(const std::string& menuOrRaw, const ColorSpaceMenu& menu);

// High-speed, thread-safe scanline RGB processor for DD::Image::PixelIop::pixel_engine.
void processScanlineRGB(
    const OCIO::ConstCPUProcessorRcPtr& cpuProc,
    const DD::Image::Row& in,
    int x,
    int r,
    DD::Image::ChannelMask channels,
    DD::Image::Row& out);

} // namespace OCIOv2Nuke
