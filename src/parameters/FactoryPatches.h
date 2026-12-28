#pragma once

#include "Library.h"

namespace tew
{

struct FactoryPatch
{
    const char* name;
    const char* category;
    unsigned fxMask;
    const char* fxOrder;
    float cutoff;
    float resonance;
    float envMod;
    float decay;
    float accent;
    float drive;
    float nasty;
    float glide;
    float waveform;
    float gate;
    float swing;
    float filterType; // 0 Diode, 1 Moog, 2 SVF
};

struct FactoryFxParam
{
    int patch;
    const char* id;
    float value;
};

inline constexpr unsigned fxBit (int t) { return 1u << t; }

inline constexpr FactoryPatch factoryPatches[] = {
    { "Squelch",       "Acid",    fxBit (2),           "2",     280.f,  0.82f, 0.88f, 0.16f, 0.75f, 0.12f, 0.f,   0.f,   0.f, 1.f, 0.f,  0.f },
    { "Scream",        "Dirty",   fxBit (0) | fxBit (1), "0,1",  160.f,  0.96f, 0.98f, 0.10f, 0.90f, 0.40f, 0.25f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Rubber",        "Acid",    fxBit (2),           "2",     420.f,  0.72f, 0.55f, 0.55f, 0.45f, 0.08f, 0.f,   0.04f, 1.f, 1.f, 0.f,  2.f },
    { "Hollow",        "Space",   fxBit (2),           "2",     140.f,  0.40f, 0.45f, 0.90f, 0.25f, 0.f,   0.f,   0.10f, 1.f, 1.f, 0.f,  0.f },
    { "Bite",          "Acid",    fxBit (4),           "4",    1100.f,  0.50f, 0.92f, 0.07f, 0.85f, 0.30f, 0.10f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Muffled",       "Bass",    fxBit (3) | fxBit (4), "4,3",   90.f,  0.12f, 0.18f, 0.28f, 0.15f, 0.f,   0.f,   0.f,   1.f, 1.f, 0.f,  1.f },
    { "Laser",         "Lead",    fxBit (4),           "4",     360.f,  0.78f, 1.00f, 0.055f,0.65f, 0.20f, 0.15f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Growl",         "Dirty",   fxBit (0),           "0",     480.f,  0.62f, 0.70f, 0.20f, 0.60f, 0.75f, 0.60f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Slide",         "Acid",    fxBit (2),           "2",     300.f,  0.74f, 0.68f, 0.32f, 0.50f, 0.15f, 0.f,   0.25f, 0.f, 1.f, 0.f,  0.f },
    { "Open",          "Classic", fxBit (2),           "2",    3200.f,  0.08f, 0.25f, 0.45f, 0.35f, 0.05f, 0.f,   0.f,   1.f, 1.f, 0.f,  2.f },
    { "Acid Rain",     "Acid",    fxBit (2),           "2",     240.f,  0.86f, 0.90f, 0.14f, 0.80f, 0.18f, 0.05f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Chrome Bass",   "Bass",    fxBit (1),           "1",     180.f,  0.55f, 0.40f, 0.40f, 0.35f, 0.10f, 0.f,   0.02f, 0.f, 1.f, 0.1f, 1.f },
    { "Needle",        "Lead",    fxBit (0) | fxBit (2), "0,2",  900.f,  0.70f, 0.95f, 0.08f, 0.80f, 0.45f, 0.20f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Warehouse",     "Space",   fxBit (2) | fxBit (3), "3,2",  200.f,  0.35f, 0.50f, 0.70f, 0.30f, 0.05f, 0.f,   0.f,   1.f, 1.f, 0.f,  0.f },
    { "Grit Saw",      "Dirty",   fxBit (0) | fxBit (3), "0,3",  350.f,  0.80f, 0.75f, 0.18f, 0.70f, 0.55f, 0.45f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Night Bus",     "Acid",    fxBit (4) | fxBit (2), "4,2",  220.f,  0.88f, 0.85f, 0.20f, 0.70f, 0.22f, 0.10f, 0.f,   0.f, 1.f, 0.12f, 0.f },
    { "Velvet Sqr",    "Classic", fxBit (1),           "1",     500.f,  0.40f, 0.50f, 0.50f, 0.40f, 0.f,   0.f,   0.03f, 1.f, 1.f, 0.f,  1.f },
    { "Acid Fang",     "Acid",    fxBit (0) | fxBit (2), "0,2",  260.f,  0.90f, 0.92f, 0.12f, 0.85f, 0.35f, 0.15f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Sub Crawl",     "Bass",    fxBit (4) | fxBit (3), "4,3",  70.f,   0.25f, 0.22f, 0.55f, 0.20f, 0.05f, 0.f,   0.08f, 0.f, 1.f, 0.f,  1.f },
    { "Ice Lead",      "Lead",    fxBit (2) | fxBit (4), "2,4", 1400.f,  0.45f, 0.80f, 0.22f, 0.55f, 0.15f, 0.f,   0.f,   1.f, 1.f, 0.f,  0.f },
    { "Damp Room",     "Space",   fxBit (3) | fxBit (2), "3,2",  160.f,  0.30f, 0.35f, 0.80f, 0.25f, 0.f,   0.f,   0.f,   1.f, 1.f, 0.f,  0.f },
    { "Broken Jack",   "Dirty",   fxBit (0) | fxBit (2), "0,2",  400.f,  0.68f, 0.60f, 0.16f, 0.55f, 0.50f, 0.55f, 0.f,   0.f, 0.85f, 0.f, 0.f },
    { "Rubberband",    "Acid",    fxBit (2),           "2",     380.f,  0.75f, 0.62f, 0.28f, 0.50f, 0.10f, 0.f,   0.06f, 1.f, 1.f, 0.f,  0.f },
    { "Peak Hour",     "Lead",    fxBit (0) | fxBit (1) | fxBit (2), "1,0,2", 700.f, 0.58f, 0.88f, 0.10f, 0.75f, 0.40f, 0.20f, 0.f, 0.f, 1.f, 0.f, 0.f },
    { "Fog Bass",      "Bass",    fxBit (4) | fxBit (2), "4,2",  100.f,  0.20f, 0.28f, 0.65f, 0.22f, 0.08f, 0.05f, 0.04f, 0.f, 1.f, 0.f,  1.f },
    { "Silverline",    "Classic", fxBit (4),           "4",     800.f,  0.35f, 0.45f, 0.40f, 0.40f, 0.05f, 0.f,   0.f,   1.f, 1.f, 0.f,  2.f },
    { "Acid Trash",    "Dirty",   fxBit (0) | fxBit (2), "0,2",  310.f,  0.84f, 0.80f, 0.15f, 0.72f, 0.60f, 0.50f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Wide Open",     "Lead",    fxBit (2),           "2",    2400.f,  0.18f, 0.40f, 0.35f, 0.40f, 0.10f, 0.f,   0.f,   1.f, 1.f, 0.f,  2.f },
    { "Tick Loop",     "Acid",    fxBit (2),           "2",     290.f,  0.80f, 0.78f, 0.11f, 0.78f, 0.20f, 0.f,   0.f,   0.f, 0.7f, 0.2f, 0.f },
    { "Low Rider",     "Bass",    fxBit (1) | fxBit (3), "1,3",  120.f,  0.42f, 0.30f, 0.45f, 0.30f, 0.12f, 0.f,   0.05f, 0.f, 1.f, 0.f,  1.f },
    { "Thin Lead",     "Lead",    fxBit (4),           "4",     600.f,  0.55f, 0.70f, 0.25f, 0.50f, 0.18f, 0.08f, 0.f,   1.f, 1.f, 0.f,  0.f },
    { "Cave Acid",     "Space",   fxBit (2),           "2",     210.f,  0.72f, 0.60f, 0.50f, 0.40f, 0.10f, 0.f,   0.f,   0.f, 1.f, 0.f,  0.f },
    { "Mean Street",   "Dirty",   fxBit (0) | fxBit (1), "0,1",  330.f,  0.85f, 0.82f, 0.13f, 0.80f, 0.70f, 0.40f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Soft Acid",     "Acid",    fxBit (4),           "4",     340.f,  0.70f, 0.72f, 0.24f, 0.55f, 0.08f, 0.f,   0.f,   0.f, 1.f, 0.f,  2.f },
    { "Tape Echo",     "Classic", fxBit (2),           "2",     450.f,  0.48f, 0.55f, 0.38f, 0.45f, 0.10f, 0.f,   0.02f, 1.f, 1.f, 0.05f, 1.f },
    { "Acid Choir",    "Acid",    fxBit (2),           "2",     270.f,  0.78f, 0.80f, 0.22f, 0.65f, 0.15f, 0.05f, 0.f,   0.f, 1.f, 0.f,  0.f },
    { "Reso Stab",     "Lead",    fxBit (4),           "4",    1500.f,  0.88f, 0.95f, 0.06f, 0.85f, 0.25f, 0.10f, 0.f,   0.f, 0.8f, 0.f,  0.f },
    { "Mudslide",      "Bass",    fxBit (0) | fxBit (4), "0,4",  95.f,   0.50f, 0.35f, 0.48f, 0.40f, 0.45f, 0.30f, 0.12f, 0.f, 1.f, 0.f,  1.f },
    { "Sky Hook",      "Space",   fxBit (2) | fxBit (4), "2,4",  480.f,  0.40f, 0.55f, 0.60f, 0.35f, 0.08f, 0.f,   0.f,   1.f, 1.f, 0.f,  0.f },
    { "Factory Floor", "Dirty",   fxBit (0) | fxBit (1) | fxBit (2), "0,1,2", 250.f, 0.77f, 0.70f, 0.18f, 0.68f, 0.55f, 0.35f, 0.f, 0.f, 1.f, 0.08f, 0.f },
};

// Same row order as factoryPatches. Launch deletes these stems after writing the new names.
inline constexpr const char* factoryLegacyNames[] = {
    "01 Squelch", "02 Scream", "03 Rubber", "04 Hollow", "05 Bite",
    "06 Muffled", "07 Laser", "08 Growl", "09 Slide", "10 Open",
    "11 Acid Rain", "12 Chrome Bass", "13 Needle", "14 Warehouse", "15 Grit Saw",
    "16 Night Bus", "17 Velvet Sqr", "18 Acid Fang", "19 Sub Crawl", "20 Ice Lead",
    "21 Damp Room", "22 Broken Jack", "23 Rubberband", "24 Peak Hour", "25 Fog Bass",
    "26 Silverline", "27 Acid Trash", "28 Wide Open", "29 Tick Loop", "30 Low Rider",
    "31 Phaser Diet", "32 Cave Acid", "33 Mean Street", "34 Soft Acid", "35 Tape Echo",
    "36 Acid Choir", "37 Reso Stab", "38 Mudslide", "39 Sky Hook", "40 Factory Floor",
};

inline constexpr FactoryFxParam factoryFxParams[] = {
    { 0, ParamID::fxDlyMix, 0.28f }, { 0, ParamID::fxDlyFb, 0.32f }, { 0, ParamID::fxDlySync, 1.f },
    { 1, ParamID::fxDstDrive, 0.52f }, { 1, ParamID::fxDstMix, 0.55f }, { 1, ParamID::fxDstType, 1.f },
    { 1, ParamID::fxCmpThr, -16.f }, { 1, ParamID::fxCmpRat, 6.f }, { 1, ParamID::fxCmpMix, 0.7f },
    { 2, ParamID::fxDlyMix, 0.28f }, { 2, ParamID::fxDlyPing, 1.f }, { 2, ParamID::fxDlySpread, 0.35f },
    { 2, ParamID::fxDlySync, 1.f },
    { 3, ParamID::fxDlyMix, 0.38f }, { 3, ParamID::fxDlyFb, 0.48f }, { 3, ParamID::fxDlyCut, 0.35f },
    { 3, ParamID::fxDlySync, 1.f },
    { 4, ParamID::fxFltCut, 1800.f }, { 4, ParamID::fxFltRes, 0.45f }, { 4, ParamID::fxFltMix, 1.f },
    { 5, ParamID::fxFltCut, 280.f }, { 5, ParamID::fxFltType, 0.f }, { 5, ParamID::fxEqGain[0], 3.f },
    { 6, ParamID::fxFltType, 1.f }, { 6, ParamID::fxFltCut, 1800.f }, { 6, ParamID::fxFltRes, 0.55f },
    { 6, ParamID::fxFltMix, 1.f },
    { 7, ParamID::fxDstDrive, 0.58f }, { 7, ParamID::fxDstType, 2.f }, { 7, ParamID::fxDstMix, 0.55f },
    { 8, ParamID::fxDlyMix, 0.35f }, { 8, ParamID::fxDlyFb, 0.4f }, { 8, ParamID::fxDlyPing, 1.f },
    { 9, ParamID::fxDlyMix, 0.18f }, { 9, ParamID::fxDlyFb, 0.22f }, { 9, ParamID::fxDlySync, 1.f },
    { 10, ParamID::fxDlyMix, 0.35f }, { 10, ParamID::fxDlyFb, 0.48f },
    { 11, ParamID::fxCmpThr, -18.f }, { 11, ParamID::fxCmpMake, 4.f },
    { 12, ParamID::fxDstDrive, 0.42f }, { 12, ParamID::fxDlyMix, 0.32f }, { 12, ParamID::fxDlyDiv, 0.f },
    { 13, ParamID::fxDlyMix, 0.4f }, { 13, ParamID::fxEqGain[4], -3.f },
    { 14, ParamID::fxDstDrive, 0.48f }, { 14, ParamID::fxDstTone, 0.45f }, { 14, ParamID::fxEqGain[3], 2.f },
    { 15, ParamID::fxFltCut, 900.f }, { 15, ParamID::fxDlyMix, 0.3f }, { 15, ParamID::fxDlyFb, 0.45f },
    { 16, ParamID::fxCmpMix, 0.8f },
    { 17, ParamID::fxDstMix, 0.35f }, { 17, ParamID::fxDlyMix, 0.38f }, { 17, ParamID::fxDlyFb, 0.5f },
    { 18, ParamID::fxFltCut, 180.f }, { 18, ParamID::fxFltSlope, 1.f }, { 18, ParamID::fxEqGain[0], 4.f },
    { 19, ParamID::fxDlyMix, 0.25f }, { 19, ParamID::fxFltCut, 2400.f }, { 19, ParamID::fxFltRes, 0.25f },
    { 19, ParamID::fxFltMix, 0.7f },
    { 20, ParamID::fxEqGain[1], -2.f }, { 20, ParamID::fxDlyMix, 0.32f }, { 20, ParamID::fxDlyFb, 0.42f },
    { 20, ParamID::fxDlyCut, 0.4f },
    { 21, ParamID::fxDstType, 2.f }, { 21, ParamID::fxDstDrive, 0.42f }, { 21, ParamID::fxDlyMix, 0.3f },
    { 22, ParamID::fxDlyMix, 0.28f },
    { 23, ParamID::fxCmpThr, -14.f }, { 23, ParamID::fxDstMix, 0.38f }, { 23, ParamID::fxDlyMix, 0.3f },
    { 24, ParamID::fxFltCut, 220.f }, { 24, ParamID::fxDlyMix, 0.28f }, { 24, ParamID::fxDlyFb, 0.4f },
    { 24, ParamID::fxDlyCut, 0.4f },
    { 25, ParamID::fxFltCut, 2200.f }, { 25, ParamID::fxFltRes, 0.2f }, { 25, ParamID::fxFltMix, 0.55f },
    { 26, ParamID::fxDstDrive, 0.55f }, { 26, ParamID::fxDlyMix, 0.28f },
    { 27, ParamID::fxDlyPing, 1.f }, { 27, ParamID::fxDlyMix, 0.28f }, { 27, ParamID::fxDlySpread, 0.45f },
    { 27, ParamID::fxDlySync, 1.f },
    { 28, ParamID::fxDlyPing, 1.f }, { 28, ParamID::fxDlyMix, 0.34f }, { 28, ParamID::fxDlyDiv, 0.f },
    { 29, ParamID::fxCmpThr, -12.f }, { 29, ParamID::fxCmpRat, 8.f }, { 29, ParamID::fxEqGain[0], 2.5f },
    { 30, ParamID::fxFltCut, 1200.f },
    { 31, ParamID::fxDlyMix, 0.32f }, { 31, ParamID::fxDlyFb, 0.42f },
    { 32, ParamID::fxDstDrive, 0.60f }, { 32, ParamID::fxDstType, 1.f }, { 32, ParamID::fxCmpThr, -18.f },
    { 33, ParamID::fxFltCut, 1400.f }, { 33, ParamID::fxFltRes, 0.3f },
    { 34, ParamID::fxDlyMix, 0.4f }, { 34, ParamID::fxDlyFb, 0.5f }, { 34, ParamID::fxDlyCut, 0.45f },
    { 35, ParamID::fxDlyMix, 0.3f },
    { 36, ParamID::fxFltCut, 2200.f }, { 36, ParamID::fxFltRes, 0.7f }, { 36, ParamID::fxFltSlope, 1.f },
    { 37, ParamID::fxDstMix, 0.35f }, { 37, ParamID::fxFltCut, 250.f }, { 37, ParamID::fxFltDrive, 0.35f },
    { 38, ParamID::fxDlyMix, 0.32f }, { 38, ParamID::fxFltCut, 2800.f }, { 38, ParamID::fxFltMix, 0.5f },
    { 38, ParamID::fxFltRes, 0.2f },
    { 39, ParamID::fxDstDrive, 0.50f }, { 39, ParamID::fxCmpMake, 3.f }, { 39, ParamID::fxDlyMix, 0.3f },
};

inline constexpr int factoryPatchCount = (int) (sizeof factoryPatches / sizeof factoryPatches[0]);
inline constexpr int factoryFxParamCount = (int) (sizeof factoryFxParams / sizeof factoryFxParams[0]);
inline constexpr int factoryLegacyNameCount = (int) (sizeof factoryLegacyNames / sizeof factoryLegacyNames[0]);
static_assert (factoryLegacyNameCount == factoryPatchCount);

// Old numbered stems and Phaser Diet map onto the current factory name. User names pass through.
inline const char* factoryCanonicalName (const char* name)
{
    if (name == nullptr)
        return name;
    for (int i = 0; i < factoryPatchCount; ++i)
    {
        if (std::strcmp (factoryPatches[i].name, name) == 0)
            return factoryPatches[i].name;
        if (i < factoryLegacyNameCount && std::strcmp (factoryLegacyNames[i], name) == 0)
            return factoryPatches[i].name;
    }
    return name;
}

inline const char* factoryCategoryForName (const char* name)
{
    name = factoryCanonicalName (name);
    if (name == nullptr)
        return "User";
    for (int i = 0; i < factoryPatchCount; ++i)
        if (std::strcmp (factoryPatches[i].name, name) == 0)
            return factoryPatches[i].category;
    return "User";
}

// Next/prev among stems that share current's category. Missing current (Init) wraps the full list.
inline int stepPatchInCategory (const char* current, const char* const* names, int n, int delta)
{
    if (n <= 0)
        return -1;
    int cur = -1;
    if (current != nullptr)
        for (int i = 0; i < n; ++i)
            if (std::strcmp (names[i], current) == 0)
            {
                cur = i;
                break;
            }
    if (cur < 0)
        return delta > 0 ? 0 : n - 1;

    const char* cat = factoryCategoryForName (names[cur]);
    int first = -1, last = -1, after = -1, before = -1;
    for (int i = 0; i < n; ++i)
    {
        if (std::strcmp (factoryCategoryForName (names[i]), cat) != 0)
            continue;
        if (first < 0)
            first = i;
        if (i > cur && after < 0)
            after = i;
        if (i < cur)
            before = i;
        last = i;
    }
    if (delta > 0)
        return after >= 0 ? after : first;
    return before >= 0 ? before : last;
}

inline bool factoryHasParamId (const char* id)
{
    if (id == nullptr)
        return false;
    if (ParamID::fxModFor (id) != nullptr)
        return true;
    for (int t = 0; t < ParamID::fxCount; ++t)
        if (std::strcmp (ParamID::fxOnIds[t], id) == 0)
            return true;
    return std::strcmp (id, ParamID::fxDlySync) == 0
        || std::strcmp (id, ParamID::fxDlyDiv) == 0
        || std::strcmp (id, ParamID::fxDlyPing) == 0
        || std::strcmp (id, ParamID::fxDstType) == 0
        || std::strcmp (id, ParamID::fxFltType) == 0
        || std::strcmp (id, ParamID::fxFltSlope) == 0
        || std::strcmp (id, ParamID::fxEqTrim) == 0;
}

inline std::string factoryPatchXml (int index)
{
    const auto& v = factoryPatches[index];
    std::vector<PatchParam> params;
    auto add = [&] (const char* id, float value)
    {
        params.push_back ({ id, value });
    };

    add (ParamID::waveform, v.waveform);
    add (ParamID::cutoff, v.cutoff);
    add (ParamID::resonance, v.resonance);
    add (ParamID::envMod, v.envMod);
    add (ParamID::decay, v.decay);
    add (ParamID::accent, v.accent);
    add (ParamID::drive, v.drive);
    add (ParamID::nasty, v.nasty);
    add (ParamID::glide, v.glide);
    add (ParamID::seqGate, v.gate);
    add (ParamID::seqSwing, v.swing);
    add (ParamID::volume, 0.25f);
    add (ParamID::filterType, v.filterType);

    for (int d = 0; d < ParamID::destCount; ++d)
    {
        add (ParamID::destLfoIds[d], 0.f);
        add (ParamID::destAmtIds[d], 0.f);
    }
    for (int i = 0; i < ParamID::fxCount; ++i)
        add (ParamID::fxOnIds[i], (v.fxMask & fxBit (i)) ? 1.f : 0.f);
    add (ParamID::preEqOn, 0.f);
    add (ParamID::postEqOn, 0.f);

    for (int i = 0; i < factoryFxParamCount; ++i)
        if (factoryFxParams[i].patch == index)
            add (factoryFxParams[i].id, factoryFxParams[i].value);

    LfoShape shapes[numLfos];
    defaultLfoShapes (shapes);
    const char* order = v.fxOrder != nullptr ? v.fxOrder : "";
    return writePatchXml (params, shapes, order, v.category);
}

} // namespace tew
