#include "OCIOv2Context.h"

#include <DDImage/PixelIop.h>
#include <DDImage/NukeWrapper.h>
#include <DDImage/Row.h>
#include <DDImage/Knobs.h>
#include <DDImage/Enumeration_KnobI.h>
#include <DDImage/Hash.h>

#include <cmath>
#include <string>
#include <vector>

using namespace DD::Image;

namespace {

static const char* const kClassName = "OCIOv2Display";
static const char* const kHelp =
    "Apply an OpenColorIO v2 Display/View transform (Nuke 17-aligned UI & bit-exact LegacyViewingPipeline math).";

static const char* const kChannelViewNames[] = {
    "RGB", "R", "G", "B", "A", "Luminance", nullptr
};

class OCIOv2DisplayOp : public PixelIop {
public:
    explicit OCIOv2DisplayOp(Node* node) : PixelIop(node) {
        m_configPath = "";
        m_inIndex = 0;
        m_displayIndex = 0;
        m_viewIndex = 0;
        m_invert = false;
        m_saturation = 1.0f;
        m_gain = 1.0f;
        m_gamma = 1.0f;
        m_channelView = 0;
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
        hash.append(m_displayIndex);
        hash.append(m_viewIndex);
        hash.append(m_inSpaceOverride);
        hash.append(m_displayOverride);
        hash.append(m_viewOverride);
        hash.append(m_invert);
        hash.append(m_saturation);
        hash.append(m_gain);
        hash.append(m_gamma);
        hash.append(m_channelView);
        hash.append(m_reloadCounter);
        for (int i = 0; i < 4; ++i) {
            hash.append(m_ctxKeys[i]);
            hash.append(m_ctxVals[i]);
        }
    }

    void knobs(Knob_Callback f) override {
        m_inKnob = CascadingEnumeration_knob(f, &m_inIndex, m_inMenuPtrs.data(), "colorspace", "input");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Scene-linear working color space of the input image (e.g. ACEScg).");

        m_displayKnob = Enumeration_knob(f, &m_displayIndex, m_displayPtrs.data(), "display", "display device");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Target display device defined in the OCIO v2 config.");

        m_viewKnob = Enumeration_knob(f, &m_viewIndex, m_viewPtrs.data(), "view", "view transform");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "View transform (e.g. ACES 2.0 - SDR 100 nits (Rec.709)) for the selected display.");

        Bool_knob(f, &m_invert, "invert", "invert direction");
        SetFlags(f, Knob::STARTLINE);
        Tooltip(f, "Invert the display/view transform (display -> scene-linear).");

        Float_knob(f, &m_saturation, IRange(0.0, 4.0), "saturation", "saturation");
        SetFlags(f, Knob::STARTLINE);
        Tooltip(f, "Pre-display saturation adjustment.");

        Float_knob(f, &m_gain, IRange(0.0, 4.0), "gain", "gain");
        SetFlags(f, Knob::STARTLINE);
        Tooltip(f, "Pre-display linear gain adjustment.");

        Float_knob(f, &m_gamma, IRange(0.0, 4.0), "gamma", "gamma");
        SetFlags(f, Knob::STARTLINE);
        Tooltip(f, "Post-display gamma adjustment.");

        Enumeration_knob(f, &m_channelView, kChannelViewNames, "channel_selector", "channel view");
        SetFlags(f, Knob::STARTLINE);

        Divider(f);
        Text_knob(f, "OCIO Library", OCIO::GetVersion());

        // Hidden internal knobs for Project Settings sync, ViewerProcess, and Python scripting
        File_knob(f, &m_configPath, "config_path", "OCIOv2 config");
        SetFlags(f, Knob::INVISIBLE);
        Button(f, "reload_config", "Reload");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_inSpaceOverride, "colorspace_name", "input space name");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_displayOverride, "display_name", "display name");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_viewOverride, "view_name", "view name");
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
        if (k->is("config_path") || k->is("reload_config")) {
            const bool force = k->is("reload_config");
            if (force) ++m_reloadCounter;
            refreshConfig(force);
            populateAllMenus();
            return 1;
        }
        if (k->is("display")) {
            refreshViewsForCurrentDisplay();
            populateViewMenu();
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
                error("OCIOv2Display: Failed to load OCIO v2 config.");
                return;
            }

            std::string srcSpace = resolveInputSpace();
            std::string display = resolveDisplay();
            std::string view = resolveView(display);

            if (srcSpace.empty()) srcSpace = OCIO::ROLE_SCENE_LINEAR;
            if (display.empty()) display = m_config->getDefaultDisplay();
            if (view.empty() && !display.empty()) view = m_config->getDefaultView(display.c_str());
            if (display.empty() || view.empty()) return;

            // Match Nuke 17 OCIODisplay exactly via OCIO::LegacyViewingPipeline
            OCIO::DisplayViewTransformRcPtr dvt = OCIO::DisplayViewTransform::Create();
            dvt->setSrc(srcSpace.c_str());
            dvt->setDisplay(display.c_str());
            dvt->setView(view.c_str());
            dvt->setDirection(m_invert ? OCIO::TRANSFORM_DIR_INVERSE : OCIO::TRANSFORM_DIR_FORWARD);

            OCIO::LegacyViewingPipelineRcPtr vp = OCIO::LegacyViewingPipeline::Create();
            vp->setDisplayViewTransform(dvt);

            // Pre-display linearCC: gain + saturation (matches Nuke 17 OCIODisplay)
            if (std::fabs(m_gain - 1.0f) > 1e-6f || std::fabs(m_saturation - 1.0f) > 1e-6f) {
                OCIO::GroupTransformRcPtr linGroup = OCIO::GroupTransform::Create();
                if (std::fabs(m_gain - 1.0f) > 1e-6f) {
                    const double g = static_cast<double>(m_gain);
                    double m44[16] = {
                        g, 0.0, 0.0, 0.0,
                        0.0, g, 0.0, 0.0,
                        0.0, 0.0, g, 0.0,
                        0.0, 0.0, 0.0, 1.0
                    };
                    OCIO::MatrixTransformRcPtr mat = OCIO::MatrixTransform::Create();
                    mat->setMatrix(m44);
                    linGroup->appendTransform(mat);
                }
                if (std::fabs(m_saturation - 1.0f) > 1e-6f) {
                    OCIO::CDLTransformRcPtr sat = OCIO::CDLTransform::Create();
                    sat->setStyle(OCIO::CDL_NO_CLAMP);
                    sat->setSat(static_cast<double>(m_saturation));
                    linGroup->appendTransform(sat);
                }
                vp->setLinearCC(linGroup);
            }

            // Channel view selector (R, G, B, Luminance)
            if (m_channelView != 0) {
                int hot[4] = { 0, 0, 0, 0 };
                if (m_channelView == 1) hot[0] = 1;
                else if (m_channelView == 2) hot[1] = 1;
                else if (m_channelView == 3) hot[2] = 1;
                else if (m_channelView == 4) hot[3] = 1;
                else if (m_channelView == 5) { hot[0] = hot[1] = hot[2] = 1; }
                double lum[3] = { 0.2126, 0.7152, 0.0722 };
                m_config->getDefaultLumaCoefs(lum);
                double m44[16], off4[4];
                OCIO::MatrixTransform::View(m44, off4, hot, lum);
                OCIO::MatrixTransformRcPtr viewMat = OCIO::MatrixTransform::Create();
                viewMat->setMatrix(m44);
                viewMat->setOffset(off4);
                vp->setChannelView(viewMat);
            }

            // Post-display displayCC: gamma with NEGATIVE_CLAMP (matches Nuke 17 OCIODisplay bit-exact!)
            if (!m_invert) {
                const double invGamma = (m_gamma > 1e-5f) ? (1.0 / static_cast<double>(m_gamma)) : 1.0;
                OCIO::ExponentTransformRcPtr expT = OCIO::ExponentTransform::Create();
                const double vals[4] = { invGamma, invGamma, invGamma, 1.0 };
                expT->setValue(vals);
                expT->setNegativeStyle(OCIO::NEGATIVE_CLAMP);
                vp->setDisplayCC(expT);
            } else if (std::fabs(m_gamma - 1.0f) > 1e-6f && m_gamma > 1e-5f) {
                const double invGamma = 1.0 / static_cast<double>(m_gamma);
                OCIO::ExponentTransformRcPtr expT = OCIO::ExponentTransform::Create();
                const double vals[4] = { invGamma, invGamma, invGamma, 1.0 };
                expT->setValue(vals);
                expT->setNegativeStyle(OCIO::NEGATIVE_CLAMP);
                vp->setDisplayCC(expT);
            }

            std::vector<std::pair<std::string, std::string>> vars;
            for (int i = 0; i < 4; ++i) {
                if (!m_ctxKeys[i].empty()) vars.emplace_back(m_ctxKeys[i], m_ctxVals[i]);
            }
            OCIO::ConstContextRcPtr ctx = OCIOv2Nuke::makeContext(m_config, vars);
            OCIO::ConstProcessorRcPtr proc = vp->getProcessor(m_config, ctx);
            if (proc) {
                m_cpuProc = proc->getDefaultCPUProcessor();
            }
        } catch (const std::exception& e) {
            error("OCIOv2Display: %s", e.what());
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
            m_inMenu = OCIOv2Nuke::buildColorSpaceMenu(m_config, false);
            m_displays = OCIOv2Nuke::getDisplays(m_config);

            const char* sceneLin = m_config->getCanonicalName(OCIO::ROLE_SCENE_LINEAR);
            if (sceneLin && sceneLin[0]) {
                for (size_t i = 0; i < m_inMenu.rawNames.size(); ++i) {
                    if (m_inMenu.rawNames[i] == sceneLin) {
                        m_inIndex = static_cast<int>(i);
                        break;
                    }
                }
            }

            const char* defDisp = m_config->getDefaultDisplay();
            if (defDisp && defDisp[0]) {
                for (size_t i = 0; i < m_displays.size(); ++i) {
                    if (m_displays[i] == defDisp) {
                        m_displayIndex = static_cast<int>(i);
                        break;
                    }
                }
            }
            refreshViewsForCurrentDisplay();
        } catch (const std::exception&) {
            m_config.reset();
            m_inMenu = OCIOv2Nuke::ColorSpaceMenu{};
            m_displays.clear();
            m_views.clear();
        }
        rebuildPtrLists();
    }

    void rebuildPtrLists() {
        auto fill = [](const std::vector<std::string>& src, std::vector<const char*>& dst) {
            dst.clear();
            dst.reserve(src.size() + 2);
            for (const auto& s : src) dst.push_back(s.c_str());
            if (dst.empty()) dst.push_back("default");
            dst.push_back(nullptr);
        };
        fill(m_inMenu.menuEntries, m_inMenuPtrs);
        fill(m_displays, m_displayPtrs);
        fill(m_views, m_viewPtrs);
    }

    void refreshViewsForCurrentDisplay() {
        if (!m_config || m_displays.empty()) {
            m_views.clear();
            return;
        }
        std::string disp = resolveDisplay();
        if (disp.empty()) disp = m_displays.front();
        m_views = OCIOv2Nuke::getViews(m_config, disp);

        const char* defView = m_config->getDefaultView(disp.c_str());
        if (defView && defView[0]) {
            for (size_t i = 0; i < m_views.size(); ++i) {
                if (m_views[i] == defView) {
                    m_viewIndex = static_cast<int>(i);
                    break;
                }
            }
        }
        rebuildPtrLists();
    }

    void populateAllMenus() {
        if (m_inKnob && m_inKnob->enumerationKnob() && !m_inMenu.menuEntries.empty()) {
            m_inKnob->enumerationKnob()->menu(m_inMenu.menuEntries);
        }
        if (m_displayKnob && m_displayKnob->enumerationKnob() && !m_displays.empty()) {
            m_displayKnob->enumerationKnob()->menu(m_displays);
        }
        populateViewMenu();
    }

    void populateViewMenu() {
        if (m_viewKnob && m_viewKnob->enumerationKnob() && !m_views.empty()) {
            m_viewKnob->enumerationKnob()->menu(m_views);
        }
    }

    std::string resolveInputSpace() const {
        if (!m_inSpaceOverride.empty()) return m_inSpaceOverride;
        if (m_inKnob && m_inKnob->enumerationKnob()) {
            std::string sel = m_inKnob->enumerationKnob()->getSelectedItemString();
            if (!sel.empty()) return OCIOv2Nuke::extractRawName(sel, m_inMenu);
        }
        if (m_inIndex >= 0 && static_cast<size_t>(m_inIndex) < m_inMenu.rawNames.size()) {
            return m_inMenu.rawNames[static_cast<size_t>(m_inIndex)];
        }
        return {};
    }

    std::string resolveDisplay() const {
        if (!m_displayOverride.empty()) return m_displayOverride;
        if (m_displayKnob && m_displayKnob->enumerationKnob()) {
            std::string sel = m_displayKnob->enumerationKnob()->getSelectedItemString();
            if (!sel.empty()) return sel;
        }
        if (m_displayIndex >= 0 && static_cast<size_t>(m_displayIndex) < m_displays.size()) {
            return m_displays[static_cast<size_t>(m_displayIndex)];
        }
        return {};
    }

    std::string resolveView(const std::string& display) const {
        if (!m_viewOverride.empty()) return m_viewOverride;
        if (m_viewKnob && m_viewKnob->enumerationKnob()) {
            std::string sel = m_viewKnob->enumerationKnob()->getSelectedItemString();
            if (!sel.empty()) return sel;
        }
        auto views = OCIOv2Nuke::getViews(m_config, display);
        if (m_viewIndex >= 0 && static_cast<size_t>(m_viewIndex) < views.size()) {
            return views[static_cast<size_t>(m_viewIndex)];
        }
        return {};
    }

    const char* m_configPath = "";
    std::string m_loadedUri;
    std::string m_inSpaceOverride;
    std::string m_displayOverride;
    std::string m_viewOverride;
    std::string m_ctxKeys[4];
    std::string m_ctxVals[4];

    int m_inIndex = 0;
    int m_displayIndex = 0;
    int m_viewIndex = 0;
    bool m_invert = false;
    float m_saturation = 1.0f;
    float m_gain = 1.0f;
    float m_gamma = 1.0f;
    int m_channelView = 0;
    int m_reloadCounter = 0;

    Knob* m_inKnob = nullptr;
    Knob* m_displayKnob = nullptr;
    Knob* m_viewKnob = nullptr;

    OCIO::ConstConfigRcPtr m_config;
    OCIOv2Nuke::ColorSpaceMenu m_inMenu;
    std::vector<std::string> m_displays;
    std::vector<std::string> m_views;
    std::vector<const char*> m_inMenuPtrs;
    std::vector<const char*> m_displayPtrs;
    std::vector<const char*> m_viewPtrs;
    OCIO::ConstCPUProcessorRcPtr m_cpuProc;
};

static Iop* build(Node* node) {
    return new NukeWrapper(new OCIOv2DisplayOp(node));
}

const Iop::Description OCIOv2DisplayOp::description(kClassName, "Color/OCIOv2/OCIOv2Display", build);

} // namespace
