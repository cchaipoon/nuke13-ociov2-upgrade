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

static const char* const kClassName = "OCIOv2NamedTransform";
static const char* const kHelp =
    "Apply an OpenColorIO v2.2+ NamedTransform (Nuke 17-aligned UI & math).";

class OCIOv2NamedTransformOp : public PixelIop {
public:
    explicit OCIOv2NamedTransformOp(Node* node) : PixelIop(node) {
        m_configPath = "";
        m_transformIndex = 0;
        m_invert = false;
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
        hash.append(m_transformIndex);
        hash.append(m_transformOverride);
        hash.append(m_invert);
        hash.append(m_reloadCounter);
        for (int i = 0; i < 4; ++i) {
            hash.append(m_ctxKeys[i]);
            hash.append(m_ctxVals[i]);
        }
    }

    void knobs(Knob_Callback f) override {
        m_transformKnob = Enumeration_knob(f, &m_transformIndex, m_transformPtrs.data(), "named_transform", "named transform");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);

        Bool_knob(f, &m_invert, "invert", "invert direction");
        SetFlags(f, Knob::STARTLINE);

        Divider(f);
        Text_knob(f, "OCIO Library", OCIO::GetVersion());

        // Hidden internal knobs for Project Settings sync and Python scripting
        File_knob(f, &m_configPath, "config_path", "OCIOv2 config");
        SetFlags(f, Knob::INVISIBLE);
        Button(f, "reload_config", "Reload");
        SetFlags(f, Knob::INVISIBLE);
        String_knob(f, &m_transformOverride, "named_transform_name", "name override");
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
            populateMenu();
            return 1;
        }
        return PixelIop::knob_changed(k);
    }

    void _validate(bool for_real) override {
        copy_info();
        set_out_channels(Mask_All);
        m_cpuProc.reset();

        if (!for_real && !m_config) refreshConfig(false);

        try {
            const std::string resolvedUri = OCIOv2Nuke::resolveConfigURI(m_configPath ? m_configPath : "");
            if (!m_config || resolvedUri != m_loadedUri) refreshConfig(false);
            if (!m_config) {
                error("OCIOv2NamedTransform: Failed to load OCIO v2 config.");
                return;
            }

            std::string ntName = resolveName();
            if (ntName.empty() || ntName == "none") return;

            OCIO::ConstNamedTransformRcPtr nt = m_config->getNamedTransform(ntName.c_str());
            if (!nt) {
                error("OCIOv2NamedTransform: NamedTransform '%s' not found in config.", ntName.c_str());
                return;
            }

            std::vector<std::pair<std::string, std::string>> vars;
            for (int i = 0; i < 4; ++i) {
                if (!m_ctxKeys[i].empty()) vars.emplace_back(m_ctxKeys[i], m_ctxVals[i]);
            }
            OCIO::ConstContextRcPtr ctx = OCIOv2Nuke::makeContext(m_config, vars);
            const OCIO::TransformDirection dir =
                m_invert ? OCIO::TRANSFORM_DIR_INVERSE : OCIO::TRANSFORM_DIR_FORWARD;
            OCIO::ConstProcessorRcPtr proc = m_config->getProcessor(ctx, nt, dir);
            if (proc) m_cpuProc = proc->getDefaultCPUProcessor();
        } catch (const std::exception& e) {
            error("OCIOv2NamedTransform: %s", e.what());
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
            m_transforms = OCIOv2Nuke::getNamedTransforms(m_config);
        } catch (const std::exception&) {
            m_config.reset();
            m_transforms.clear();
        }
        m_transformPtrs.clear();
        m_transformPtrs.reserve(m_transforms.size() + 2);
        for (const auto& s : m_transforms) m_transformPtrs.push_back(s.c_str());
        if (m_transformPtrs.empty()) m_transformPtrs.push_back("none");
        m_transformPtrs.push_back(nullptr);
    }

    void populateMenu() {
        if (m_transformKnob && m_transformKnob->enumerationKnob() && !m_transforms.empty()) {
            m_transformKnob->enumerationKnob()->menu(m_transforms);
        }
    }

    std::string resolveName() const {
        if (!m_transformOverride.empty()) return m_transformOverride;
        if (m_transformKnob && m_transformKnob->enumerationKnob()) {
            std::string sel = m_transformKnob->enumerationKnob()->getSelectedItemString();
            if (!sel.empty()) return sel;
        }
        if (m_transformIndex >= 0 && static_cast<size_t>(m_transformIndex) < m_transforms.size()) {
            return m_transforms[static_cast<size_t>(m_transformIndex)];
        }
        return {};
    }

    const char* m_configPath = "";
    std::string m_loadedUri;
    std::string m_transformOverride;
    std::string m_ctxKeys[4];
    std::string m_ctxVals[4];
    int m_transformIndex = 0;
    bool m_invert = false;
    int m_reloadCounter = 0;

    Knob* m_transformKnob = nullptr;

    OCIO::ConstConfigRcPtr m_config;
    std::vector<std::string> m_transforms;
    std::vector<const char*> m_transformPtrs;
    OCIO::ConstCPUProcessorRcPtr m_cpuProc;
};

static Iop* build(Node* node) {
    return new NukeWrapper(new OCIOv2NamedTransformOp(node));
}

const Iop::Description OCIOv2NamedTransformOp::description(kClassName, "Color/OCIOv2/OCIOv2NamedTransform", build);

} // namespace
