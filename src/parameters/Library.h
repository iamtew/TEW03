#pragma once

#include "../dsp/Lfo.h"
#include "../dsp/Sequencer.h"
#include "ParameterIDs.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace tew
{

inline bool storeInPatch (const char* id)
{
    return std::strcmp (id, ParamID::seqBank) != 0
        && std::strcmp (id, ParamID::seqPattern) != 0;
}

struct PatchParam
{
    std::string id;
    float value = 0.f;
};

inline bool readXmlAttr (const std::string& tag, const char* key, std::string& out)
{
    const std::string k = std::string (key) + "=\"";
    const auto pos = tag.find (k);
    if (pos == std::string::npos)
        return false;
    const auto start = pos + k.size();
    const auto end = tag.find ('"', start);
    if (end == std::string::npos)
        return false;
    out.assign (tag, start, end - start);
    return true;
}

inline void defaultLfoShapes (LfoShape out[numLfos])
{
    for (int i = 0; i < numLfos; ++i)
        out[i].setTriangle();
}

inline void writeLfoXml (std::string& o, const LfoShape shapes[numLfos])
{
    for (int i = 0; i < numLfos; ++i)
    {
        char head[48];
        std::snprintf (head, sizeof (head), "  <LFO i=\"%d\">\n", i);
        o += head;
        const int n = std::clamp (shapes[i].n, 0, lfoMaxPoints);
        for (int p = 0; p < n; ++p)
        {
            char line[96];
            std::snprintf (line, sizeof (line), "    <PT x=\"%.9g\" y=\"%.9g\"/>\n",
                           (double) shapes[i].x[p], (double) shapes[i].y[p]);
            o += line;
        }
        o += "  </LFO>\n";
    }
}

inline void readLfoXml (const std::string& xml, LfoShape out[numLfos])
{
    defaultLfoShapes (out);

    std::size_t pos = 0;
    while ((pos = xml.find ("<LFO", pos)) != std::string::npos)
    {
        const auto tagEnd = xml.find ('>', pos);
        if (tagEnd == std::string::npos)
            return;
        const auto open = xml.substr (pos, tagEnd - pos);
        pos = tagEnd + 1;
        if (open.find ("<LFO") == std::string::npos)
            continue;

        std::string idx;
        if (! readXmlAttr (open, "i", idx))
            continue;
        const int li = std::atoi (idx.c_str());
        if (li < 0 || li >= numLfos)
            continue;

        const auto close = xml.find ("</LFO>", pos);
        const auto blockEnd = close == std::string::npos ? xml.size() : close;
        out[li].clear();
        std::size_t pt = pos;
        while ((pt = xml.find ("<PT", pt)) != std::string::npos && pt < blockEnd)
        {
            const auto end = xml.find ('>', pt);
            if (end == std::string::npos || end > blockEnd)
                break;
            const auto tag = xml.substr (pt, end - pt);
            pt = end + 1;
            std::string xs, ys;
            if (! readXmlAttr (tag, "x", xs) || ! readXmlAttr (tag, "y", ys))
                continue;
            out[li].add ((float) std::atof (xs.c_str()), (float) std::atof (ys.c_str()));
        }
        if (out[li].n < 2)
            out[li].setTriangle();
        pos = blockEnd;
    }
}

inline std::string writePatchXml (const std::vector<PatchParam>& params,
                                  const LfoShape shapes[numLfos],
                                  const std::string& fxOrder = {},
                                  const std::string& category = {})
{
    std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<TEW03PATCH";
    if (! category.empty())
    {
        o += " cat=\"";
        o += category;
        o += "\"";
    }
    o += ">\n";
    for (const auto& p : params)
    {
        if (! storeInPatch (p.id.c_str()))
            continue;
        char line[192];
        std::snprintf (line, sizeof (line), "  <PARAM id=\"%s\" value=\"%.9g\"/>\n",
                       p.id.c_str(), (double) p.value);
        o += line;
    }
    writeLfoXml (o, shapes);
    if (! fxOrder.empty())
    {
        o += "  <FX order=\"";
        o += fxOrder;
        o += "\" v=\"2\"/>\n";
    }
    o += "</TEW03PATCH>\n";
    return o;
}

inline std::string writePatchXml (const std::vector<PatchParam>& params)
{
    LfoShape shapes[numLfos];
    defaultLfoShapes (shapes);
    return writePatchXml (params, shapes);
}

inline bool readPatchXml (const std::string& xml, std::vector<PatchParam>& out,
                          LfoShape shapes[numLfos], std::string* fxOrder = nullptr,
                          std::string* category = nullptr)
{
    if (xml.find ("<TEW03PATCH") == std::string::npos)
        return false;

    out.clear();
    if (fxOrder != nullptr)
        fxOrder->clear();
    if (category != nullptr)
    {
        category->clear();
        const auto tagEnd = xml.find ('>', xml.find ("<TEW03PATCH"));
        if (tagEnd != std::string::npos)
        {
            const auto tag = xml.substr (0, tagEnd);
            readXmlAttr (tag, "cat", *category);
        }
    }
    std::size_t pos = 0;
    while ((pos = xml.find ("<PARAM", pos)) != std::string::npos)
    {
        const auto end = xml.find ('>', pos);
        if (end == std::string::npos)
            return false;
        const auto tag = xml.substr (pos, end - pos);
        pos = end + 1;

        std::string id, val;
        if (! readXmlAttr (tag, "id", id) || ! readXmlAttr (tag, "value", val))
            continue;
        if (! storeInPatch (id.c_str()))
            continue;
        out.push_back ({ std::move (id), (float) std::atof (val.c_str()) });
    }
    readLfoXml (xml, shapes);
    if (fxOrder != nullptr)
    {
        const auto fxPos = xml.find ("<FX");
        if (fxPos != std::string::npos)
        {
            const auto end = xml.find ('>', fxPos);
            if (end != std::string::npos)
            {
                const auto tag = xml.substr (fxPos, end - fxPos);
                readXmlAttr (tag, "order", *fxOrder);
                std::string ver;
                readXmlAttr (tag, "v", ver);
                if (ver != "2")
                {
                    int types[fxCount];
                    const int n = parseFxOrderV1 (fxOrder->c_str(), types);
                    char buf[32];
                    int w = 0;
                    for (int i = 0; i < n && w + 2 < (int) sizeof (buf); ++i)
                    {
                        if (i > 0)
                            buf[w++] = ',';
                        buf[w++] = (char) ('0' + types[i]);
                    }
                    buf[w] = 0;
                    *fxOrder = buf;
                }
            }
        }
    }
    return true;
}

inline bool readPatchXml (const std::string& xml, std::vector<PatchParam>& out)
{
    LfoShape shapes[numLfos];
    return readPatchXml (xml, out, shapes);
}

inline std::string writeBankXml (
    const Sequencer::Step steps[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps],
    const int lens[Sequencer::numBanks][Sequencer::patternsPerBank])
{
    std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<TEW03BANK>\n";
    for (int b = 0; b < Sequencer::numBanks; ++b)
        for (int p = 0; p < Sequencer::patternsPerBank; ++p)
        {
            const int len = lens != nullptr
                ? Sequencer::clampLength (lens[b][p], Sequencer::maxSteps)
                : Sequencer::numSteps;
            char pat[64];
            std::snprintf (pat, sizeof (pat), "  <PAT b=\"%d\" p=\"%d\" len=\"%d\"/>\n", b, p, len);
            o += pat;
            for (int i = 0; i < Sequencer::maxSteps; ++i)
            {
                const auto s = steps[b][p][i];
                char line[128];
                std::snprintf (line, sizeof (line),
                               "  <STEP b=\"%d\" p=\"%d\" i=\"%d\" note=\"%d\" accent=\"%d\" slide=\"%d\" super=\"%d\"/>\n",
                               b, p, i, s.note, s.accent ? 1 : 0, s.slide ? 1 : 0, s.superSlide ? 1 : 0);
                o += line;
            }
        }
    o += "</TEW03BANK>\n";
    return o;
}

inline std::string writeBankXml (
    const Sequencer::Step steps[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps])
{
    int lens[Sequencer::numBanks][Sequencer::patternsPerBank];
    for (int b = 0; b < Sequencer::numBanks; ++b)
        for (int p = 0; p < Sequencer::patternsPerBank; ++p)
            lens[b][p] = Sequencer::numSteps;
    return writeBankXml (steps, lens);
}

inline bool readBankXml (
    const std::string& xml,
    Sequencer::Step steps[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps],
    int lens[Sequencer::numBanks][Sequencer::patternsPerBank])
{
    if (xml.find ("<TEW03BANK") == std::string::npos)
        return false;

    for (int b = 0; b < Sequencer::numBanks; ++b)
        for (int p = 0; p < Sequencer::patternsPerBank; ++p)
        {
            if (lens != nullptr)
                lens[b][p] = Sequencer::numSteps;
            for (int i = 0; i < Sequencer::maxSteps; ++i)
                steps[b][p][i] = { -1, false, false, false };
        }

    if (lens != nullptr)
    {
        std::size_t pos = 0;
        while ((pos = xml.find ("<PAT", pos)) != std::string::npos)
        {
            const auto end = xml.find ('>', pos);
            if (end == std::string::npos)
                return false;
            const auto tag = xml.substr (pos, end - pos);
            pos = end + 1;
            std::string b, p, len;
            if (! readXmlAttr (tag, "b", b) || ! readXmlAttr (tag, "p", p)
                || ! readXmlAttr (tag, "len", len))
                continue;
            const int bi = std::atoi (b.c_str());
            const int pi = std::atoi (p.c_str());
            if (bi < 0 || bi >= Sequencer::numBanks
                || pi < 0 || pi >= Sequencer::patternsPerBank)
                continue;
            lens[bi][pi] = Sequencer::clampLength (std::atoi (len.c_str()), Sequencer::maxSteps);
        }
    }

    std::size_t pos = 0;
    while ((pos = xml.find ("<STEP", pos)) != std::string::npos)
    {
        const auto end = xml.find ('>', pos);
        if (end == std::string::npos)
            return false;
        const auto tag = xml.substr (pos, end - pos);
        pos = end + 1;

        std::string b, p, i, note, acc, sld, sup;
        if (! readXmlAttr (tag, "b", b) || ! readXmlAttr (tag, "p", p)
            || ! readXmlAttr (tag, "i", i) || ! readXmlAttr (tag, "note", note))
            continue;

        const int bi = std::atoi (b.c_str());
        const int pi = std::atoi (p.c_str());
        const int ii = std::atoi (i.c_str());
        if (bi < 0 || bi >= Sequencer::numBanks
            || pi < 0 || pi >= Sequencer::patternsPerBank
            || ii < 0 || ii >= Sequencer::maxSteps)
            continue;

        readXmlAttr (tag, "accent", acc);
        readXmlAttr (tag, "slide", sld);
        readXmlAttr (tag, "super", sup);
        steps[bi][pi][ii] = { std::atoi (note.c_str()), acc == "1", sld == "1", sup == "1" };
    }
    return true;
}

inline bool readBankXml (
    const std::string& xml,
    Sequencer::Step steps[Sequencer::numBanks][Sequencer::patternsPerBank][Sequencer::maxSteps])
{
    int lens[Sequencer::numBanks][Sequencer::patternsPerBank];
    return readBankXml (xml, steps, lens);
}

} // namespace tew
