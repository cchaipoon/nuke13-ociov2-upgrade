#include <OpenColorIO/OpenColorIO.h>

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace OCIO = OCIO_NAMESPACE;

namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

void printStringArray(std::ostream& os, const std::vector<std::string>& items) {
    os << "[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) os << ",";
        os << "\"" << jsonEscape(items[i]) << "\"";
    }
    os << "]";
}

void printBuiltinConfigs(std::ostream& os) {
    const auto& reg = OCIO::BuiltinConfigRegistry::Get();
    os << "[";
    for (size_t i = 0; i < reg.getNumBuiltinConfigs(); ++i) {
        if (i > 0) os << ",";
        os << "{"
           << "\"name\":\"" << jsonEscape(reg.getBuiltinConfigName(i)) << "\","
           << "\"ui_name\":\"" << jsonEscape(reg.getBuiltinConfigUIName(i)) << "\","
           << "\"uri\":\"ocio://" << jsonEscape(reg.getBuiltinConfigName(i)) << "\","
           << "\"recommended\":" << (reg.isBuiltinConfigRecommended(i) ? "true" : "false")
           << "}";
    }
    os << "]";
}

} // namespace

int main(int argc, char** argv) {
    std::string mode = "inspect";
    std::string configUri = "ocio://studio-config-latest";
    std::string filepathToParse;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--version") {
            mode = "version";
        } else if (arg == "--builtins") {
            mode = "builtins";
        } else if (arg == "--config" && i + 1 < argc) {
            configUri = argv[++i];
        } else if (arg == "--parse-file" && i + 1 < argc) {
            mode = "parse-file";
            filepathToParse = argv[++i];
        }
    }

    try {
        if (mode == "version") {
            std::cout << "{\"ocio_version\":\"" << jsonEscape(OCIO::GetVersion())
                      << "\",\"ocio_version_hex\":" << OCIO::GetVersionHex() << "}\n";
            return 0;
        }

        if (mode == "builtins") {
            std::cout << "{\"ocio_version\":\"" << jsonEscape(OCIO::GetVersion())
                      << "\",\"default_builtin\":\"studio-config-latest\",\"builtins\":";
            printBuiltinConfigs(std::cout);
            std::cout << "}\n";
            return 0;
        }

        OCIO::ConstConfigRcPtr cfg = OCIO::Config::CreateFromFile(configUri.c_str());

        if (mode == "parse-file") {
            const char* cs = cfg->getColorSpaceFromFilepath(filepathToParse.c_str());
            std::cout << "{\"filepath\":\"" << jsonEscape(filepathToParse)
                      << "\",\"colorspace\":\"" << jsonEscape(cs ? cs : "") << "\"}\n";
            return 0;
        }

        // Full config inspection JSON
        std::cout << "{";
        std::cout << "\"ocio_version\":\"" << jsonEscape(OCIO::GetVersion()) << "\",";
        std::cout << "\"config_uri\":\"" << jsonEscape(configUri) << "\",";
        std::cout << "\"config_name\":\"" << jsonEscape(cfg->getName() ? cfg->getName() : "") << "\",";
        std::cout << "\"config_major\":" << cfg->getMajorVersion() << ",";
        std::cout << "\"config_minor\":" << cfg->getMinorVersion() << ",";
        std::cout << "\"description\":\"" << jsonEscape(cfg->getDescription() ? cfg->getDescription() : "") << "\",";

        // Default display / view
        const char* defDisp = cfg->getDefaultDisplay();
        const char* defView = (defDisp && defDisp[0]) ? cfg->getDefaultView(defDisp) : "";
        std::cout << "\"default_display\":\"" << jsonEscape(defDisp ? defDisp : "") << "\",";
        std::cout << "\"default_view\":\"" << jsonEscape(defView ? defView : "") << "\",";

        // Displays & Views
        std::cout << "\"displays\":[";
        for (int i = 0; i < cfg->getNumDisplays(); ++i) {
            if (i > 0) std::cout << ",";
            const char* d = cfg->getDisplay(i);
            std::cout << "{\"name\":\"" << jsonEscape(d) << "\",\"views\":[";
            for (int j = 0; j < cfg->getNumViews(d); ++j) {
                if (j > 0) std::cout << ",";
                std::cout << "\"" << jsonEscape(cfg->getView(d, j)) << "\"";
            }
            std::cout << "]}";
        }
        std::cout << "],";

        // Active ColorSpaces
        std::cout << "\"colorspaces\":[";
        const int numCS = cfg->getNumColorSpaces(OCIO::SEARCH_REFERENCE_SPACE_ALL, OCIO::COLORSPACE_ACTIVE);
        for (int i = 0; i < numCS; ++i) {
            if (i > 0) std::cout << ",";
            const char* name = cfg->getColorSpaceNameByIndex(
                OCIO::SEARCH_REFERENCE_SPACE_ALL, OCIO::COLORSPACE_ACTIVE, i);
            OCIO::ConstColorSpaceRcPtr cs = cfg->getColorSpace(name);
            const char* fam = (cs && cs->getFamily()) ? cs->getFamily() : "";
            std::cout << "{\"name\":\"" << jsonEscape(name) << "\",\"family\":\"" << jsonEscape(fam) << "\"}";
        }
        std::cout << "],";

        // Roles
        std::cout << "\"roles\":{";
        for (int i = 0; i < cfg->getNumRoles(); ++i) {
            if (i > 0) std::cout << ",";
            std::cout << "\"" << jsonEscape(cfg->getRoleName(i)) << "\":\""
                      << jsonEscape(cfg->getRoleColorSpace(i)) << "\"";
        }
        std::cout << "},";

        // Looks
        std::vector<std::string> looks;
        for (int i = 0; i < cfg->getNumLooks(); ++i) {
            looks.emplace_back(cfg->getLookNameByIndex(i));
        }
        std::cout << "\"looks\":";
        printStringArray(std::cout, looks);
        std::cout << ",";

        // Named Transforms
        std::vector<std::string> nts;
        for (int i = 0; i < cfg->getNumNamedTransforms(); ++i) {
            nts.emplace_back(cfg->getNamedTransformNameByIndex(i));
        }
        std::cout << "\"named_transforms\":";
        printStringArray(std::cout, nts);
        std::cout << ",";

        // Builtin configs available in this OCIO build
        std::cout << "\"builtins\":";
        printBuiltinConfigs(std::cout);

        std::cout << "}\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "{\"error\":\"" << jsonEscape(e.what()) << "\"}\n";
        return 1;
    }
}
