#include "OCIOv2Context.h"

#include <DDImage/Channel.h>

#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#include <algorithm>

namespace OCIOv2Nuke {

namespace {

struct CachedConfig {
    OCIO::ConstConfigRcPtr config;
    std::filesystem::file_time_type mtime{};
    bool isFile = false;
};

std::mutex g_cacheMutex;
std::unordered_map<std::string, CachedConfig> g_configCache;

bool startsWith(const std::string& str, const char* prefix) {
    const size_t len = std::char_traits<char>::length(prefix);
    return str.size() >= len && str.compare(0, len, prefix) == 0;
}

std::string sanitizeMenuPart(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        // Nuke cascading menus split on '/'; escape or replace stray backslashes
        if (c == '\\') {
            out.push_back('/');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

} // namespace

std::string resolveConfigURI(const std::string& explicitPath) {
    if (!explicitPath.empty()) {
        return explicitPath;
    }
    const char* envV2 = std::getenv(kEnvVarName);
    if (envV2 && envV2[0] != '\0') {
        return std::string(envV2);
    }
    return std::string(kDefaultConfigURI);
}

void clearConfigCache() {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    g_configCache.clear();
}

OCIO::ConstConfigRcPtr loadConfig(const std::string& explicitPath, bool forceReload) {
    const std::string uri = resolveConfigURI(explicitPath);
    const bool isBuiltin = startsWith(uri, "ocio://");

    std::filesystem::file_time_type currentMtime{};
    bool hasFile = false;
    if (!isBuiltin) {
        std::error_code ec;
        if (std::filesystem::exists(uri, ec)) {
            currentMtime = std::filesystem::last_write_time(uri, ec);
            hasFile = !ec;
        }
    }

    {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        if (!forceReload) {
            auto it = g_configCache.find(uri);
            if (it != g_configCache.end()) {
                if (!it->second.isFile || !hasFile || it->second.mtime == currentMtime) {
                    return it->second.config;
                }
            }
        }
    }

    OCIO::ConstConfigRcPtr cfg = OCIO::Config::CreateFromFile(uri.c_str());

    {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        CachedConfig entry;
        entry.config = cfg;
        entry.mtime = currentMtime;
        entry.isFile = hasFile;
        g_configCache[uri] = std::move(entry);
    }

    return cfg;
}

OCIO::ConstContextRcPtr makeContext(
    const OCIO::ConstConfigRcPtr& config,
    const std::vector<std::pair<std::string, std::string>>& vars) {
    OCIO::ContextRcPtr ctx = config->getCurrentContext()->createEditableCopy();
    for (const auto& kv : vars) {
        if (!kv.first.empty()) {
            ctx->setStringVar(kv.first.c_str(), kv.second.c_str());
        }
    }
    return ctx;
}

ColorSpaceMenu buildColorSpaceMenu(const OCIO::ConstConfigRcPtr& config, bool includeNamedTransforms) {
    ColorSpaceMenu result;
    if (!config) return result;

    // 1. Active ColorSpaces (both scene-referred and display-referred)
    const int numCS = config->getNumColorSpaces(OCIO::SEARCH_REFERENCE_SPACE_ALL, OCIO::COLORSPACE_ACTIVE);
    result.menuEntries.reserve(static_cast<size_t>(numCS) + 16);
    result.rawNames.reserve(static_cast<size_t>(numCS) + 16);

    for (int i = 0; i < numCS; ++i) {
        const char* name = config->getColorSpaceNameByIndex(
            OCIO::SEARCH_REFERENCE_SPACE_ALL, OCIO::COLORSPACE_ACTIVE, i);
        if (!name || !name[0]) continue;
        OCIO::ConstColorSpaceRcPtr cs = config->getColorSpace(name);
        std::string family = (cs && cs->getFamily() && cs->getFamily()[0])
                                 ? sanitizeMenuPart(cs->getFamily())
                                 : std::string();
        std::string entry = family.empty() ? std::string(name) : (family + "/" + std::string(name));
        result.menuEntries.push_back(std::move(entry));
        result.rawNames.emplace_back(name);
    }

    // 2. Roles (grouped under Roles/)
    const int numRoles = config->getNumRoles();
    for (int i = 0; i < numRoles; ++i) {
        const char* roleName = config->getRoleName(i);
        const char* csName = config->getRoleColorSpace(i);
        if (!roleName || !roleName[0]) continue;
        std::string label = std::string("Roles/") + roleName;
        if (csName && csName[0]) {
            label += " (" + std::string(csName) + ")";
        }
        result.menuEntries.push_back(std::move(label));
        result.rawNames.emplace_back(roleName);
    }

    // 3. Optional Named Transforms (OCIO v2.2+)
    if (includeNamedTransforms) {
        const int numNT = config->getNumNamedTransforms();
        for (int i = 0; i < numNT; ++i) {
            const char* ntName = config->getNamedTransformNameByIndex(i);
            if (!ntName || !ntName[0]) continue;
            result.menuEntries.push_back(std::string("Named Transforms/") + ntName);
            result.rawNames.emplace_back(ntName);
        }
    }

    return result;
}

std::vector<std::string> getDisplays(const OCIO::ConstConfigRcPtr& config) {
    std::vector<std::string> displays;
    if (!config) return displays;
    const int n = config->getNumDisplays();
    displays.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const char* d = config->getDisplay(i);
        if (d && d[0]) displays.emplace_back(d);
    }
    return displays;
}

std::vector<std::string> getViews(const OCIO::ConstConfigRcPtr& config, const std::string& display) {
    std::vector<std::string> views;
    if (!config || display.empty()) return views;
    const int n = config->getNumViews(display.c_str());
    views.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const char* v = config->getView(display.c_str(), i);
        if (v && v[0]) views.emplace_back(v);
    }
    return views;
}

std::vector<std::string> getLooks(const OCIO::ConstConfigRcPtr& config) {
    std::vector<std::string> looks;
    if (!config) return looks;
    const int n = config->getNumLooks();
    looks.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const char* l = config->getLookNameByIndex(i);
        if (l && l[0]) looks.emplace_back(l);
    }
    return looks;
}

std::vector<std::string> getNamedTransforms(const OCIO::ConstConfigRcPtr& config) {
    std::vector<std::string> nts;
    if (!config) return nts;
    const int n = config->getNumNamedTransforms();
    nts.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const char* nt = config->getNamedTransformNameByIndex(i);
        if (nt && nt[0]) nts.emplace_back(nt);
    }
    return nts;
}

std::string extractRawName(const std::string& menuOrRaw, const ColorSpaceMenu& menu) {
    for (size_t i = 0; i < menu.menuEntries.size(); ++i) {
        if (menu.menuEntries[i] == menuOrRaw) {
            return menu.rawNames[i];
        }
    }
    for (size_t i = 0; i < menu.rawNames.size(); ++i) {
        if (menu.rawNames[i] == menuOrRaw) {
            return menu.rawNames[i];
        }
    }
    // Fallback: strip cascading prefix if present
    auto slash = menuOrRaw.rfind('/');
    if (slash != std::string::npos && slash + 1 < menuOrRaw.size()) {
        return menuOrRaw.substr(slash + 1);
    }
    return menuOrRaw;
}

void processScanlineRGB(
    const OCIO::ConstCPUProcessorRcPtr& cpuProc,
    const DD::Image::Row& in,
    int x,
    int r,
    DD::Image::ChannelMask channels,
    DD::Image::Row& out) {

    const int width = r - x;
    if (width <= 0) return;

    if (!cpuProc || cpuProc->isNoOp()) {
        foreach (z, channels) {
            out.copy(z, in, z, x, r);
        }
        return;
    }

    // Track which channels have already been processed as part of an RGB triplet.
    DD::Image::ChannelSet done(DD::Image::Mask_None);

    // Thread-local scratch buffer to avoid per-scanline heap churn.
    thread_local std::vector<float> rgbBuf;
    const size_t needed = static_cast<size_t>(width) * 3;
    if (rgbBuf.size() < needed) {
        rgbBuf.resize(needed);
    }

    foreach (z, channels) {
        if (done.contains(z)) continue;

        const int ci = DD::Image::colourIndex(z);
        if (ci < 0 || ci > 2) {
            // Non-RGB channel (alpha, depth, motion, etc.) -> pass through unchanged
            out.copy(z, in, z, x, r);
            done += z;
            continue;
        }

        const DD::Image::Channel rChan = DD::Image::brother(z, 0);
        const DD::Image::Channel gChan = DD::Image::brother(z, 1);
        const DD::Image::Channel bChan = DD::Image::brother(z, 2);

        const bool hasR = (rChan != DD::Image::Chan_Black) && channels.contains(rChan);
        const bool hasG = (gChan != DD::Image::Chan_Black) && channels.contains(gChan);
        const bool hasB = (bChan != DD::Image::Chan_Black) && channels.contains(bChan);

        if (rChan != DD::Image::Chan_Black) done += rChan;
        if (gChan != DD::Image::Chan_Black) done += gChan;
        if (bChan != DD::Image::Chan_Black) done += bChan;

        const float* inR = (rChan != DD::Image::Chan_Black) ? (in[rChan] + x) : nullptr;
        const float* inG = (gChan != DD::Image::Chan_Black) ? (in[gChan] + x) : nullptr;
        const float* inB = (bChan != DD::Image::Chan_Black) ? (in[bChan] + x) : nullptr;

        float* dst = rgbBuf.data();
        for (int i = 0; i < width; ++i) {
            dst[i * 3 + 0] = inR ? inR[i] : 0.0f;
            dst[i * 3 + 1] = inG ? inG[i] : 0.0f;
            dst[i * 3 + 2] = inB ? inB[i] : 0.0f;
        }

        OCIO::PackedImageDesc imgDesc(
            dst,
            width,
            1,
            3,
            OCIO::BIT_DEPTH_F32,
            sizeof(float),
            3 * sizeof(float),
            static_cast<ptrdiff_t>(width) * 3 * sizeof(float));

        cpuProc->apply(imgDesc);

        float* outR = hasR ? (out.writable(rChan) + x) : nullptr;
        float* outG = hasG ? (out.writable(gChan) + x) : nullptr;
        float* outB = hasB ? (out.writable(bChan) + x) : nullptr;

        for (int i = 0; i < width; ++i) {
            if (outR) outR[i] = dst[i * 3 + 0];
            if (outG) outG[i] = dst[i * 3 + 1];
            if (outB) outB[i] = dst[i * 3 + 2];
        }
    }
}

} // namespace OCIOv2Nuke
