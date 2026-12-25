#include "OCIOv2Context.h"

#include <DDImage/PixelIop.h>
#include <DDImage/NukeWrapper.h>
#include <DDImage/Row.h>
#include <DDImage/Knobs.h>
#include <DDImage/Enumeration_KnobI.h>
#include <DDImage/Hash.h>

#include <string>
#include <vector>

using namespace DD::Image;

namespace {

static const char* const kClassName = "OCIOv2ColorSpace";
static const char* const kHelp =
    "Convert between color spaces using OpenColorIO v2 (Nuke 17-aligned UI & math).";

class OCIOv2ColorSpaceOp : public PixelIop {
public:
    explicit OCIOv2ColorSpaceOp(Node* node) : PixelIop(node) {
        m_configPath = "";
        m_inIndex = 0;
        m_outIndex = 0;
        m_reloadCounter = 0;
        refreshConfig(false);
    }

    const char* Class() const override { return kClassName; }
    const char* node_help() const override { return kHelp; }
    static const Description description;

    void in_channels(int /*input*/, ChannelSet& mask) const override {
        ChannelSet needed;
        foreach (z, mask) {
            const int ci = colourIndex(z);
            if (ci >= 0 && ci <= 2) {
                Channel r = brother(z, 0);
                Channel g = brother(z, 1);
                Channel b = brother(z, 2);
                if (r != Chan_Black) needed += r;
                if (g != Chan_Black) needed += g;
                if (b != Chan_Black) needed += b;
            }
        }
        mask += needed;
    }

    void append(Hash& hash) override {
        hash.append(OCIOv2Nuke::resolveConfigURI(m_configPath ? m_configPath : ""));
        hash.append(m_inIndex);
        hash.append(m_outIndex);
        hash.append(m_inSpaceOverride);
        hash.append(m_outSpaceOverride);
        hash.append(m_reloadCounter);
        for (int i = 0; i < 4; ++i) {
            hash.append(m_ctxKeys[i]);
            hash.append(m_ctxVals[i]);
        }
    }

    void knobs(Knob_Callback f) override {
        m_inKnob = CascadingEnumeration_knob(f, &m_inIndex, m_menuPtrs.data(), "in_colorspace", "input");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Input color space.");

        m_outKnob = CascadingEnumeration_knob(f, &m_outIndex, m_menuPtrs.data(), "out_colorspace", "output");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Output color space.");

        Button(f, "swap", "swap input/output");
        SetFlags(f, Knob::STARTLINE);
        Tooltip(f, "Swap the input and output color spaces.");

        Divider(f);
        Text_knob(f, "OCIO Library", OCIO::GetVersion());

        // Hidden internal knobs for Project Settings sync and Python scripting
        File_knob(f, &m_configPath, "config_path", "OCIOv2 config");
        SetFlags(f, Knob::INVISIBLE);
        Button(f, "reload_config", "Reload");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_inSpaceOverride, "in_colorspace_name", "in name override");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_outSpaceOverride, "out_colorspace_name", "out name override");
        SetFlags(f, Knob::INVISIBLE);

        // Nuke 17-style separate Context tab
        Tab_knob(f, "Context");
        String_knob(f, &m_ctxKeys[0], "key1", "key1");
        String_knob(f, &m_ctxVals[0], "value1", "value1");
        ClearFlags(f, Knob::STARTLINE);
        String_knob(f, &m_ctxKeys[1], "key2", "key2");
        String_knob(f, &m_ctxVals[1], "value2", "value2");
        ClearFlags(f, Knob::STARTLINE);
        String_knob(f, &m_ctxKeys[2], "key3", "key3");
        String_knob(f, &m_ctxVals[2], "value3", "value3");
        ClearFlags(f, Knob::STARTLINE);
        String_knob(f, &m_ctxKeys[3], "key4", "key4");
        String_knob(f, &m_ctxVals[3], "value4", "value4");
        ClearFlags(f, Knob::STARTLINE);
    }

    int knob_changed(Knob* k) override {
        if (!k) return PixelIop::knob_changed(k);
        if (k->is("swap")) {
            if (m_inKnob && m_outKnob) {
                const int oldIn = static_cast<int>(m_inKnob->get_value());
                const int oldOut = static_cast<int>(m_outKnob->get_value());
                m_inKnob->set_value(oldOut);
                m_outKnob->set_value(oldIn);
            }
            if (!m_inSpaceOverride.empty() || !m_outSpaceOverride.empty()) {
                std::swap(m_inSpaceOverride, m_outSpaceOverride);
                if (Knob* ki = knob("in_colorspace_name")) ki->set_text(m_inSpaceOverride.c_str());
                if (Knob* ko = knob("out_colorspace_name")) ko->set_text(m_outSpaceOverride.c_str());
            }
            return 1;
        }
        if (k->is("config_path") || k->is("reload_config")) {
            const bool force = k->is("reload_config");
            if (force) ++m_reloadCounter;
            refreshConfig(force);
            populateMenus();
            return 1;
        }
        return PixelIop::knob_changed(k);
    }

    void _validate(bool for_real) override {
        copy_info();
        set_out_channels(Mask_All);
        m_cpuProc.reset();

        if (!for_real && !m_config) {
            refreshConfig(false);
        }

        try {
            const std::string resolvedUri = OCIOv2Nuke::resolveConfigURI(m_configPath ? m_configPath : "");
            if (!m_config || resolvedUri != m_loadedUri) {
                refreshConfig(false);
            }
            if (!m_config) {
                error("OCIOv2ColorSpace: Failed to load OCIO v2 config.");
                return;
            }

            std::string srcName = resolveSpaceName(m_inSpaceOverride, m_inKnob, m_inIndex);
            std::string dstName = resolveSpaceName(m_outSpaceOverride, m_outKnob, m_outIndex);

            if (srcName.empty() || dstName.empty() || srcName == dstName) {
                return;
            }

            std::vector<std::pair<std::string, std::string>> vars;
            for (int i = 0; i < 4; ++i) {
                if (!m_ctxKeys[i].empty()) vars.emplace_back(m_ctxKeys[i], m_ctxVals[i]);
            }
            OCIO::ConstContextRcPtr ctx = OCIOv2Nuke::makeContext(m_config, vars);
            OCIO::ConstProcessorRcPtr proc = m_config->getProcessor(ctx, srcName.c_str(), dstName.c_str());
            if (proc) {
                m_cpuProc = proc->getDefaultCPUProcessor();
            }
        } catch (const std::exception& e) {
            error("OCIOv2ColorSpace: %s", e.what());
        }
    }

    void pixel_engine(const Row& in, int /*y*/, int x, int r, ChannelMask channels, Row& out) override {
        OCIOv2Nuke::processScanlineRGB(m_cpuProc, in, x, r, channels, out);
    }

private:
    void refreshConfig(bool forceReload) {
        try {
            m_loadedUri = OCIOv2Nuke::resolveConfigURI(m_configPath ? m_configPath : "");
            m_config = OCIOv2Nuke::loadConfig(m_configPath ? m_configPath : "", forceReload);
            m_menu = OCIOv2Nuke::buildColorSpaceMenu(m_config, true);

            if (!forceReload && m_inIndex == 0 && m_outIndex == 0 && m_config) {
                const char* sceneLin = m_config->getCanonicalName(OCIO::ROLE_SCENE_LINEAR);
                if (sceneLin && sceneLin[0]) {
                    for (size_t i = 0; i < m_menu.rawNames.size(); ++i) {
                        if (m_menu.rawNames[i] == sceneLin) {
                            m_inIndex = static_cast<int>(i);
                            m_outIndex = static_cast<int>(i);
                            break;
                        }
                    }
                }
            }
        } catch (const std::exception&) {
            m_config.reset();
            m_menu = OCIOv2Nuke::ColorSpaceMenu{};
        }
        m_menuPtrs.clear();
        m_menuPtrs.reserve(m_menu.menuEntries.size() + 2);
        for (const auto& s : m_menu.menuEntries) m_menuPtrs.push_back(s.c_str());
        if (m_menuPtrs.empty()) m_menuPtrs.push_back("default");
        m_menuPtrs.push_back(nullptr);
    }

    void populateMenus() {
        if (m_menu.menuEntries.empty()) return;
        if (m_inKnob && m_inKnob->enumerationKnob()) {
            m_inKnob->enumerationKnob()->menu(m_menu.menuEntries);
        }
        if (m_outKnob && m_outKnob->enumerationKnob()) {
            m_outKnob->enumerationKnob()->menu(m_menu.menuEntries);
        }
    }

    std::string resolveSpaceName(const std::string& overrideName, Knob* enumKnob, int idx) const {
        if (!overrideName.empty()) return overrideName;
        if (enumKnob && enumKnob->enumerationKnob()) {
            std::string selected = enumKnob->enumerationKnob()->getSelectedItemString();
            if (!selected.empty()) return OCIOv2Nuke::extractRawName(selected, m_menu);
        }
        if (idx >= 0 && static_cast<size_t>(idx) < m_menu.rawNames.size()) {
            return m_menu.rawNames[static_cast<size_t>(idx)];
        }
        return {};
    }

    const char* m_configPath = "";
    std::string m_loadedUri;
    std::string m_inSpaceOverride;
    std::string m_outSpaceOverride;
    std::string m_ctxKeys[4];
    std::string m_ctxVals[4];
    int m_inIndex = 0;
    int m_outIndex = 0;
    int m_reloadCounter = 0;

    Knob* m_inKnob = nullptr;
    Knob* m_outKnob = nullptr;

    OCIO::ConstConfigRcPtr m_config;
    OCIOv2Nuke::ColorSpaceMenu m_menu;
    std::vector<const char*> m_menuPtrs;
    OCIO::ConstCPUProcessorRcPtr m_cpuProc;
};

static Iop* build(Node* node) {
    return new NukeWrapper(new OCIOv2ColorSpaceOp(node));
}

const Iop::Description OCIOv2ColorSpaceOp::description(kClassName, "Color/OCIOv2/OCIOv2ColorSpace", build);

} // namespace
