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

static const char* const kClassName = "OCIOv2FileTransform";
static const char* const kHelp =
    "Load and apply modern LUT / transform files using OpenColorIO v2 (Nuke 17-aligned UI & math).";

static const char* const kInterpNames[] = { "best", "nearest", "linear", "tetrahedral", "cubic", nullptr };

OCIO::Interpolation toOCIOInterp(int idx) {
    switch (idx) {
        case 1: return OCIO::INTERP_NEAREST;
        case 2: return OCIO::INTERP_LINEAR;
        case 3: return OCIO::INTERP_TETRAHEDRAL;
        case 4: return OCIO::INTERP_CUBIC;
        default: return OCIO::INTERP_BEST;
    }
}

class OCIOv2FileTransformOp : public PixelIop {
public:
    explicit OCIOv2FileTransformOp(Node* node) : PixelIop(node) {
        m_filePath = "";
        m_invert = false;
        m_interpolation = 0;
        m_workingIndex = 0;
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
        hash.append(m_filePath ? m_filePath : "");
        hash.append(m_cccid);
        hash.append(m_invert);
        hash.append(m_interpolation);
        hash.append(m_workingIndex);
        hash.append(m_reloadCounter);
    }

    void knobs(Knob_Callback f) override {
        File_knob(f, &m_filePath, "file", "file");
        Tooltip(f, "Path to a LUT or transform file (.clf, .ctf, .cube, .3dl, .cc, .ccc, .cdl, .spi1d, .spi3d).");

        Button(f, "reload", "reload");
        ClearFlags(f, Knob::STARTLINE);

        String_knob(f, &m_cccid, "cccid", "cccid");
        Tooltip(f, "Optional ColorCorrection id or index when loading a .ccc or .cdl collection.");

        Bool_knob(f, &m_invert, "invert", "invert direction");
        SetFlags(f, Knob::STARTLINE);

        Enumeration_knob(f, &m_interpolation, kInterpNames, "interpolation", "interpolation");

        m_workingKnob = CascadingEnumeration_knob(f, &m_workingIndex, m_workingPtrs.data(), "working_space", "working space");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Optional color space in which to apply the file transform (default: None / direct).");

        Divider(f);
        Text_knob(f, "OCIO Library", OCIO::GetVersion());
    }

    int knob_changed(Knob* k) override {
        if (k && k->is("reload")) {
            ++m_reloadCounter;
            return 1;
        }
        return PixelIop::knob_changed(k);
    }

    void _validate(bool /*for_real*/) override {
        copy_info();
        set_out_channels(Mask_All);
        m_cpuProc.reset();

        if (!m_filePath || !m_filePath[0]) return;

        try {
            OCIO::FileTransformRcPtr ft = OCIO::FileTransform::Create();
            ft->setSrc(m_filePath);
            if (!m_cccid.empty()) ft->setCCCId(m_cccid.c_str());
            ft->setInterpolation(toOCIOInterp(m_interpolation));
            ft->setDirection(m_invert ? OCIO::TRANSFORM_DIR_INVERSE : OCIO::TRANSFORM_DIR_FORWARD);

            std::string wsName = resolveWorkingSpace();
            if (!wsName.empty() && wsName != "None" && m_config) {
                const char* sceneLin = m_config->getCanonicalName(OCIO::ROLE_SCENE_LINEAR);
                if (sceneLin && sceneLin[0] && wsName != sceneLin) {
                    OCIO::GroupTransformRcPtr grp = OCIO::GroupTransform::Create();
                    OCIO::ColorSpaceTransformRcPtr toWS = OCIO::ColorSpaceTransform::Create();
                    toWS->setSrc(sceneLin);
                    toWS->setDst(wsName.c_str());
                    grp->appendTransform(toWS);
                    grp->appendTransform(ft);
                    OCIO::ColorSpaceTransformRcPtr fromWS = OCIO::ColorSpaceTransform::Create();
                    fromWS->setSrc(wsName.c_str());
                    fromWS->setDst(sceneLin);
                    grp->appendTransform(fromWS);
                    OCIO::ConstProcessorRcPtr proc = m_config->getProcessor(grp);
                    if (proc) m_cpuProc = proc->getDefaultCPUProcessor();
                    return;
                }
            }

            OCIO::ConstConfigRcPtr cfg = m_config ? m_config : OCIO::Config::CreateRaw();
            OCIO::ConstProcessorRcPtr proc = cfg->getProcessor(ft);
            if (proc) m_cpuProc = proc->getDefaultCPUProcessor();
        } catch (const std::exception& e) {
            error("OCIOv2FileTransform: %s", e.what());
        }
    }

    void pixel_engine(const Row& in, int /*y*/, int x, int r, ChannelMask channels, Row& out) override {
        OCIOv2Nuke::processScanlineRGB(m_cpuProc, in, x, r, channels, out);
    }

private:
    void refreshConfig(bool forceReload) {
        m_workingEntries.clear();
        m_workingRaw.clear();
        m_workingEntries.push_back("None");
        m_workingRaw.push_back("None");
        try {
            m_config = OCIOv2Nuke::loadConfig("", forceReload);
            auto menu = OCIOv2Nuke::buildColorSpaceMenu(m_config, false);
            for (size_t i = 0; i < menu.menuEntries.size(); ++i) {
                m_workingEntries.push_back(menu.menuEntries[i]);
                m_workingRaw.push_back(menu.rawNames[i]);
            }
        } catch (const std::exception&) {
            m_config.reset();
        }
        m_workingPtrs.clear();
        for (const auto& s : m_workingEntries) m_workingPtrs.push_back(s.c_str());
        m_workingPtrs.push_back(nullptr);
    }

    std::string resolveWorkingSpace() const {
        if (m_workingIndex > 0 && static_cast<size_t>(m_workingIndex) < m_workingRaw.size()) {
            return m_workingRaw[static_cast<size_t>(m_workingIndex)];
        }
        return "None";
    }

    const char* m_filePath = "";
    std::string m_cccid;
    bool m_invert = false;
    int m_interpolation = 0;
    int m_workingIndex = 0;
    int m_reloadCounter = 0;

    Knob* m_workingKnob = nullptr;
    OCIO::ConstConfigRcPtr m_config;
    std::vector<std::string> m_workingEntries;
    std::vector<std::string> m_workingRaw;
    std::vector<const char*> m_workingPtrs;
    OCIO::ConstCPUProcessorRcPtr m_cpuProc;
};

static Iop* build(Node* node) {
    return new NukeWrapper(new OCIOv2FileTransformOp(node));
}

const Iop::Description OCIOv2FileTransformOp::description(kClassName, "Color/OCIOv2/OCIOv2FileTransform", build);

} // namespace
