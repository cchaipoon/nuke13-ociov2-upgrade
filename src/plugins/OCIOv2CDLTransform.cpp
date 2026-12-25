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

static const char* const kClassName = "OCIOv2CDLTransform";
static const char* const kHelp =
    "Apply an ASC Color Decision List (CDL) transform using OpenColorIO v2 (Nuke 17-aligned UI & math).";

class OCIOv2CDLTransformOp : public PixelIop {
public:
    explicit OCIOv2CDLTransformOp(Node* node) : PixelIop(node) {
        m_slope[0] = m_slope[1] = m_slope[2] = 1.0f;
        m_offset[0] = m_offset[1] = m_offset[2] = 0.0f;
        m_power[0] = m_power[1] = m_power[2] = 1.0f;
        m_saturation = 1.0f;
        m_invert = false;
        m_workingIndex = 0;
        m_readFromFile = false;
        m_filePath = "";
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
        hash.append(m_slope[0]); hash.append(m_slope[1]); hash.append(m_slope[2]);
        hash.append(m_offset[0]); hash.append(m_offset[1]); hash.append(m_offset[2]);
        hash.append(m_power[0]); hash.append(m_power[1]); hash.append(m_power[2]);
        hash.append(m_saturation);
        hash.append(m_invert);
        hash.append(m_workingIndex);
        hash.append(m_readFromFile);
        hash.append(m_filePath ? m_filePath : "");
        hash.append(m_cccid);
        hash.append(m_reloadCounter);
    }

    void knobs(Knob_Callback f) override {
        Color_knob(f, m_slope, IRange(0.0, 4.0), "slope", "slope");
        Color_knob(f, m_offset, IRange(-1.0, 1.0), "offset", "offset");
        Color_knob(f, m_power, IRange(0.0, 4.0), "power", "power");
        Float_knob(f, &m_saturation, IRange(0.0, 4.0), "saturation", "saturation");

        Bool_knob(f, &m_invert, "invert", "invert direction");
        SetFlags(f, Knob::STARTLINE);

        m_workingKnob = CascadingEnumeration_knob(f, &m_workingIndex, m_workingPtrs.data(), "working_space", "working space");
        SetFlags(f, Knob::SAVE_MENU | Knob::ALWAYS_SAVE);
        Tooltip(f, "Optional color space in which to apply the CDL (default: None / direct).");

        Divider(f);
        Bool_knob(f, &m_readFromFile, "read_from_file", "read from file");
        File_knob(f, &m_filePath, "file", "file");
        Button(f, "reload", "reload");
        ClearFlags(f, Knob::STARTLINE);
        String_knob(f, &m_cccid, "cccid", "cccid");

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

        try {
            OCIO::CDLTransformRcPtr cdl;
            if (m_readFromFile && m_filePath && m_filePath[0]) {
                cdl = OCIO::CDLTransform::CreateFromFile(m_filePath, m_cccid.c_str());
            } else {
                cdl = OCIO::CDLTransform::Create();
                const double slope[3]  = { m_slope[0],  m_slope[1],  m_slope[2] };
                const double offset[3] = { m_offset[0], m_offset[1], m_offset[2] };
                const double power[3]  = { m_power[0],  m_power[1],  m_power[2] };
                cdl->setSlope(slope);
                cdl->setOffset(offset);
                cdl->setPower(power);
                cdl->setSat(static_cast<double>(m_saturation));
            }

            cdl->setStyle(OCIO::CDL_NO_CLAMP);
            cdl->setDirection(m_invert ? OCIO::TRANSFORM_DIR_INVERSE : OCIO::TRANSFORM_DIR_FORWARD);

            std::string wsName = resolveWorkingSpace();
            if (!wsName.empty() && wsName != "None" && m_config) {
                const char* sceneLin = m_config->getCanonicalName(OCIO::ROLE_SCENE_LINEAR);
                if (sceneLin && sceneLin[0] && wsName != sceneLin) {
                    OCIO::GroupTransformRcPtr grp = OCIO::GroupTransform::Create();
                    OCIO::ColorSpaceTransformRcPtr toWS = OCIO::ColorSpaceTransform::Create();
                    toWS->setSrc(sceneLin);
                    toWS->setDst(wsName.c_str());
                    grp->appendTransform(toWS);
                    grp->appendTransform(cdl);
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
            OCIO::ConstProcessorRcPtr proc = cfg->getProcessor(cdl);
            if (proc) m_cpuProc = proc->getDefaultCPUProcessor();
        } catch (const std::exception& e) {
            error("OCIOv2CDLTransform: %s", e.what());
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

    float m_slope[3];
    float m_offset[3];
    float m_power[3];
    float m_saturation = 1.0f;
    bool m_invert = false;
    int m_workingIndex = 0;
    bool m_readFromFile = false;
    const char* m_filePath = "";
    std::string m_cccid;
    int m_reloadCounter = 0;

    Knob* m_workingKnob = nullptr;
    OCIO::ConstConfigRcPtr m_config;
    std::vector<std::string> m_workingEntries;
    std::vector<std::string> m_workingRaw;
    std::vector<const char*> m_workingPtrs;
    OCIO::ConstCPUProcessorRcPtr m_cpuProc;
};

static Iop* build(Node* node) {
    return new NukeWrapper(new OCIOv2CDLTransformOp(node));
}

const Iop::Description OCIOv2CDLTransformOp::description(kClassName, "Color/OCIOv2/OCIOv2CDLTransform", build);

} // namespace
