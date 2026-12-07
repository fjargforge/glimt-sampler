#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String noteName (int n)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        n = juce::jlimit (0, 127, n);
        return juce::String (names[n % 12]) + juce::String (n / 12 - 1); // middle C (60) = C4, like REAPER
    }

    int parseNote (const juce::String& textIn)
    {
        auto t = textIn.trim();
        if (t.isEmpty()) return 60;
        if (t.containsOnly ("0123456789-")) return juce::jlimit (0, 127, t.getIntValue());

        static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 }; // A B C D E F G
        const auto letter = juce::CharacterFunctions::toUpperCase (t[0]);
        if (letter < 'A' || letter > 'G') return 60;
        int pc = pcs[letter - 'A'];
        int i = 1;
        if (t[i] == '#') { ++pc; ++i; }
        else if (t[i] == 'b') { --pc; ++i; }
        const int octave = t.substring (i).getIntValue();
        return juce::jlimit (0, 127, (octave + 1) * 12 + pc);
    }

    juce::String timeText (float s)
    {
        return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms"
                        : juce::String (s, 2) + " s";
    }

    float parseTime (const juce::String& t)
    {
        const float v = t.getFloatValue();
        if (t.containsIgnoreCase ("ms")) return v / 1000.0f;
        if (t.containsIgnoreCase ("s"))  return v;
        return v > 20.0f ? v / 1000.0f : v; // plain number: big = ms, small = seconds
    }

    juce::String freqText (float f)
    {
        return f < 1000.0f ? juce::String (juce::roundToInt (f)) + " Hz"
                           : juce::String (f / 1000.0f, 2) + " kHz";
    }

    float parseFreq (const juce::String& t)
    {
        const float v = t.getFloatValue();
        return t.containsIgnoreCase ("k") ? v * 1000.0f : v;
    }

    juce::String signedText (float v, int decimals, const juce::String& unit)
    {
        // round first: a value a hair above or below zero reads "0.0", not "+0.0" or "-0.0"
        const float scale = std::pow (10.0f, (float) decimals);
        v = std::round (v * scale) / scale;
        if (v == 0.0f) v = 0.0f;   // drops the sign of -0
        auto s = decimals == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, decimals);
        if (v > 0.0f) s = "+" + s;
        return s + unit;
    }

    juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }

    std::unique_ptr<juce::AudioParameterFloat> percentParam (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi), def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v * 100.0f, 1) + " %"; })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue() / 100.0f; }));
    }

    std::unique_ptr<juce::AudioParameterFloat> timeParam (const juce::String& id, const juce::String& name, float hi, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, skewed (0.001f, hi, 0.5f), def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return timeText (v); })
                .withValueFromStringFunction ([] (const juce::String& t) { return parseTime (t); }));
    }

    juce::String onOffText (bool b, int) { return b ? juce::String ("On") : juce::String ("Off"); }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout GlimtProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (int slot = 0; slot < numSlots; ++slot)
    {
        auto id = [slot] (const char* base) { return slotParamID (slot, base); };
        const String n = slotName (slot) + " ";

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id (ParamIDs::slotOn), 1 }, n + "On", true,   // all on: M is always the user's own choice
                    AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::pan), 1 }, n + "Pan",
                    NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    {
                        const int pct = roundToInt (std::abs (v) * 100.0f);
                        return pct == 0 ? String ("C") : (v < 0 ? "L" : "R") + String (pct);
                    })
                    .withValueFromStringFunction ([] (const String& text)
                    {
                        // "C", "L20", "R35", or a number from -100 (left) to 100 (right)
                        const auto t = text.trim().toUpperCase();
                        const float pct = t.retainCharacters ("0123456789.").getFloatValue();
                        if (t.startsWith ("L")) return -pct / 100.0f;
                        if (t.startsWith ("R")) return pct / 100.0f;
                        if (t.startsWith ("C")) return 0.0f;
                        return juce::jlimit (-1.0f, 1.0f, t.getFloatValue() / 100.0f);
                    })));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id (ParamIDs::keyMode), 1 }, n + "Keys",
                    StringArray { "Pitched", "Fixed" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id (ParamIDs::playMode), 1 }, n + "Play",
                    StringArray { "Normal", "Scan" }, 0));

        layout.add (percentParam (id (ParamIDs::scanPos),   n + "Scan Position", 0.0f, 1.0f, 0.5f));
        layout.add (percentParam (id (ParamIDs::scanRnd),   n + "Scan Random",   0.0f, 1.0f, 0.0f));
        layout.add (percentParam (id (ParamIDs::scanRange), n + "Scan Range",    0.0f, 1.0f, 0.2f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::scanRate), 1 }, n + "Scan Rate",
                    skewed (0.01f, 8.0f, 0.4f), 0.2f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id (ParamIDs::scanShape), 1 }, n + "Scan Shape",
                    StringArray { "Sine", "Triangle", "Random" }, 0));
        layout.add (timeParam (id (ParamIDs::grainSize),  n + "Grain Size",  2.0f, 0.12f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::grainSpray), 1 }, n + "Grain Spray",
                    skewed (0.0f, 2.0f, 0.15f), 0.01f,
                    AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int) { return timeText (v); })
                        .withValueFromStringFunction ([] (const String& t) { return parseTime (t); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::grainPitch), 1 }, n + "Grain Pitch Jitter",
                    skewed (0.0f, 1200.0f, 100.0f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " c"; })));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id (ParamIDs::scanIntro), 1 }, n + "Scan Intro", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::scanBlend), 1 }, n + "Scan Blend",
                    skewed (0.005f, 8.0f, 0.6f), 0.5f,
                    AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int) { return timeText (v); })
                        .withValueFromStringFunction ([] (const String& t) { return parseTime (t); })));

        layout.add (percentParam (id (ParamIDs::start),     n + "Start",      0.0f, 1.0f, 0.0f));
        layout.add (percentParam (id (ParamIDs::end),       n + "End",        0.0f, 1.0f, 1.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id (ParamIDs::loopOn), 1 }, n + "Loop", true,
                    AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id (ParamIDs::loopMode), 1 }, n + "Loop Mode",
                    StringArray { "Forward", "Ping-pong" }, 0));
        layout.add (percentParam (id (ParamIDs::loopStart), n + "Loop Start", 0.0f, 1.0f, 0.3f));
        layout.add (percentParam (id (ParamIDs::loopEnd),   n + "Loop End",   0.0f, 1.0f, 0.9f));
        layout.add (percentParam (id (ParamIDs::xfade),     n + "X-fade",     0.0f, 1.0f, 0.3f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id (ParamIDs::reverse), 1 }, n + "Reverse", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));

        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::root), 1 }, n + "Root", 0, 127, 60,
                    AudioParameterIntAttributes()
                        .withStringFromValueFunction ([] (int v, int) { return noteName (v); })
                        .withValueFromStringFunction ([] (const String& t) { return parseNote (t); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::rootCents), 1 }, n + "Root Cents",
                    NormalisableRange<float> (-50.0f, 50.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return signedText (v, 1, " c"); })));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::tune), 1 }, n + "Tune", -36, 36, 0,
                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return signedText ((float) v, 0, " st"); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::fine), 1 }, n + "Fine",
                    NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return signedText (v, 1, " c"); })));

        layout.add (timeParam (id (ParamIDs::attack),  n + "Attack",  10.0f, 0.01f));
        layout.add (timeParam (id (ParamIDs::decay),   n + "Decay",   10.0f, 0.3f));
        layout.add (percentParam (id (ParamIDs::sustain), n + "Sustain", 0.0f, 1.0f, 1.0f));
        layout.add (timeParam (id (ParamIDs::release), n + "Release", 20.0f, 1.0f));

        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id (ParamIDs::filter), 1 }, n + "Filter",
                    StringArray { "Off", "Low-pass", "High-pass" }, 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::cutoff), 1 }, n + "Cutoff",
                    skewed (20.0f, 20000.0f, 1000.0f), 2000.0f,
                    AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int) { return freqText (v); })
                        .withValueFromStringFunction ([] (const String& t) { return parseFreq (t); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::reso), 1 }, n + "Resonance",
                    skewed (0.5f, 12.0f, 1.5f), 0.707f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::gain), 1 }, n + "Volume",
                    NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return signedText (v, 1, " dB"); })));

        layout.add (percentParam (id (ParamIDs::velAmp),    n + "Velocity to Volume", 0.0f, 1.0f, 1.0f));
        layout.add (percentParam (id (ParamIDs::velFilter), n + "Velocity to Filter", 0.0f, 1.0f, 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::fenvAmt), 1 }, n + "Filter Env Amount",
                    NormalisableRange<float> (-6.0f, 6.0f, 0.01f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return signedText (v, 1, " oct"); })));
        layout.add (timeParam (id (ParamIDs::fenvAtt), n + "Filter Env Attack", 10.0f, 0.5f));
        layout.add (timeParam (id (ParamIDs::fenvDec), n + "Filter Env Decay",  20.0f, 2.0f));

        layout.add (percentParam (id (ParamIDs::drift),     n + "Drift",        0.0f, 1.0f, 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::driftRate), 1 }, n + "Drift Speed",
                    skewed (0.02f, 4.0f, 0.3f), 0.2f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));

        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::unison), 1 }, n + "Unison", 1, 3, 1));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id (ParamIDs::detune), 1 }, n + "Detune",
                    NormalisableRange<float> (0.0f, 50.0f, 0.1f), 10.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " c"; })));
        layout.add (percentParam (id (ParamIDs::spread), n + "Spread", 0.0f, 1.0f, 0.5f));
    }

    // shared LFOs
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        const String n = "LFO " + String (i + 1) + " ";
        StringArray shapes, divs;
        for (auto* nm : glimt::lfoShapeNames) shapes.add (nm);
        for (auto* nm : glimt::divisionNames) divs.add (nm);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoParamID (i, ParamIDs::lfoShape), 1 }, n + "Shape", shapes, i == 3 ? 5 : 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoParamID (i, ParamIDs::lfoSync), 1 }, n + "Sync", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? String ("Tempo") : String ("Hz"); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lfoParamID (i, ParamIDs::lfoRate), 1 }, n + "Rate",
                    skewed (0.01f, 20.0f, 1.0f), 0.25f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 3 : 2) + " Hz"; })));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoParamID (i, ParamIDs::lfoDiv), 1 }, n + "Division", divs, 2));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { lfoParamID (i, ParamIDs::lfoRetrig), 1 }, n + "Retrig", false,
                    AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));
    }

    // shared by all slots
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::bendRange, 1 }, "Bend Range", 0, 24, 2,
                AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String (v) + " st"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::snap, 1 }, "Snap to Zero", true,
                AudioParameterBoolAttributes().withStringFromValueFunction (onOffText).withAutomatable (false)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::refTone, 1 }, "Reference Tone", false,
                AudioParameterBoolAttributes().withStringFromValueFunction (onOffText)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::refWave, 1 }, "Reference Wave",
                StringArray { "Sine", "Triangle", "Saw", "Square" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::refLevel, 1 }, "Reference Level",
                NormalisableRange<float> (-48.0f, 0.0f, 0.1f), -12.0f,
                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return signedText (v, 1, " dB"); })));

    // key and velocity ranges of each slot; added last, so older projects keep their automation
    for (int slot = 0; slot < numSlots; ++slot)
    {
        auto id = [slot] (const char* base) { return slotParamID (slot, base); };
        const String n = slotName (slot) + " ";
        auto noteAttr = AudioParameterIntAttributes()
                            .withStringFromValueFunction ([] (int v, int) { return noteName (v); })
                            .withValueFromStringFunction ([] (const String& t) { return parseNote (t); });
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::keyLo), 1 }, n + "Key Low", 0, 127, 0, noteAttr));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::keyHi), 1 }, n + "Key High", 0, 127, 127, noteAttr));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::velLo), 1 }, n + "Velocity Low", 1, 127, 1));
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { id (ParamIDs::velHi), 1 }, n + "Velocity High", 1, 127, 127));
    }

    // LFO depth (1.3): also last, for the same reason. 100 % = as before, so old projects and presets sound the same
    for (int i = 0; i < glimt::numLfos; ++i)
        layout.add (percentParam (lfoParamID (i, ParamIDs::lfoDepth), "LFO " + String (i + 1) + " Depth", 0.0f, 1.0f, 1.0f));

    return layout;
}

//==============================================================================
GlimtProcessor::GlimtProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "GlimtState", createLayout())
{
    formats.registerBasicFormats();

    juce::PropertiesFile::Options opts;
    opts.applicationName = "Glimt";
    opts.filenameSuffix = "settings";
    opts.folderName = "Glimt";
    opts.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (opts);

    // every parameter (for MIDI learn) and the ones that can be modulated (continuous and whole-number values)
    allParams = getParameters();
    for (int i = 0; i < allParams.size(); ++i)
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (allParams[i]);
        if (rp == nullptr) continue;
        const auto id = rp->getParameterID();
        paramIndexByID[id] = i;

        const bool continuous = dynamic_cast<juce::AudioParameterFloat*> (rp) != nullptr
                             || dynamic_cast<juce::AudioParameterInt*> (rp) != nullptr;
        if (! continuous) continue;
        // ranges decide which notes a slot takes: not something to wobble with an LFO
        const auto bare = id.length() > 2 && id[1] == '_' ? id.substring (2) : id;
        if (bare == ParamIDs::keyLo || bare == ParamIDs::keyHi || bare == ParamIDs::velLo || bare == ParamIDs::velHi) continue;

        int slot = -1;
        if (id.startsWith ("lfo")) slot = -1;
        else if (id.length() > 2 && id[1] == '_' && id[0] >= 'b' && id[0] <= 'd') slot = id[0] - 'a';
        else if (id != ParamIDs::bendRange && id != ParamIDs::refLevel) slot = 0;

        modIndexByID[id] = (int) modTargets.size();
        modTargets.push_back ({ id, rp->getName (64), slot });
        modTargetPV.push_back ({ apvts.getRawParameterValue (id), rp, (int) modTargets.size() - 1 });
    }
    modOffsets.assign (modTargets.size(), 0.0f);

    // which slot parameters Velocity / Key / Random can move, and how (a field of the engine's parameters)
    {
        using EP = glimt::EngineParams;
        const std::map<juce::String, std::pair<float EP::*, float>> fields {
            { ParamIDs::start, { &EP::start, 1.0f } },           { ParamIDs::end, { &EP::end, 1.0f } },
            { ParamIDs::loopStart, { &EP::loopStart, 1.0f } },   { ParamIDs::loopEnd, { &EP::loopEnd, 1.0f } },
            { ParamIDs::xfade, { &EP::xfade, 1.0f } },
            { ParamIDs::tune, { &EP::transpose, 1.0f } },        { ParamIDs::fine, { &EP::transpose, 0.01f } },
            { ParamIDs::attack, { &EP::attack, 1.0f } },         { ParamIDs::decay, { &EP::decay, 1.0f } },
            { ParamIDs::sustain, { &EP::sustain, 1.0f } },       { ParamIDs::release, { &EP::release, 1.0f } },
            { ParamIDs::cutoff, { &EP::cutoff, 1.0f } },         { ParamIDs::reso, { &EP::resonance, 1.0f } },
            { ParamIDs::gain, { &EP::gain, 1.0f } },
            { ParamIDs::fenvAmt, { &EP::fenvAmount, 1.0f } },    { ParamIDs::fenvAtt, { &EP::fenvAttack, 1.0f } },
            { ParamIDs::fenvDec, { &EP::fenvDecay, 1.0f } },
            { ParamIDs::drift, { &EP::drift, 1.0f } },           { ParamIDs::driftRate, { &EP::driftSpeed, 1.0f } },
            { ParamIDs::detune, { &EP::detune, 1.0f } },         { ParamIDs::spread, { &EP::spread, 1.0f } },
            { ParamIDs::pan, { &EP::pan, 1.0f } },
            { ParamIDs::scanPos, { &EP::scanPos, 1.0f } },       { ParamIDs::scanRnd, { &EP::scanRandom, 1.0f } },
            { ParamIDs::scanRange, { &EP::scanRange, 1.0f } },   { ParamIDs::scanRate, { &EP::scanRate, 1.0f } },
            { ParamIDs::grainSize, { &EP::grainSize, 1.0f } },   { ParamIDs::grainSpray, { &EP::grainSpray, 1.0f } },
            { ParamIDs::grainPitch, { &EP::grainPitch, 1.0f } }, { ParamIDs::scanBlend, { &EP::scanBlend, 1.0f } },
        };
        noteTargets.resize (modTargets.size());
        for (size_t t = 0; t < modTargets.size(); ++t)
        {
            const auto& info = modTargets[t];
            if (info.slot < 0) continue;
            const auto base = info.slot == 0 ? info.id : info.id.substring (2);
            const auto it = fields.find (base);
            if (it == fields.end()) continue;
            auto& nt = noteTargets[t];
            nt.field = it->second.first;
            nt.scale = it->second.second;
            nt.whole = base == ParamIDs::tune;
            const bool decibels = base == ParamIDs::gain;
            for (int i = 0; i < glimt::NoteMod::lutSize; ++i)
            {
                const float real = modTargetPV[t].param->convertFrom0to1 ((float) i / (float) (glimt::NoteMod::lutSize - 1));
                nt.lut[(size_t) i] = decibels ? juce::Decibels::decibelsToGain (real, -60.0f) : real;
            }
        }
    }
    uiOffsets.reset (new std::atomic<float>[modTargets.size()]);
    for (size_t i = 0; i < modTargets.size(); ++i) uiOffsets[i] = 0.0f;
    for (auto& c : ccMap) c = -1;

    for (int slot = 0; slot < numSlots; ++slot)
    {
        auto r = [this, slot] (const char* base) { return makePV (slotParamID (slot, base)); };
        auto& p = slots[(size_t) slot].p;
        p.on = r (ParamIDs::slotOn);         p.pan = r (ParamIDs::pan);
        p.keyMode = r (ParamIDs::keyMode);   p.playMode = r (ParamIDs::playMode);
        p.scanPos = r (ParamIDs::scanPos);     p.scanRnd = r (ParamIDs::scanRnd);
        p.scanRange = r (ParamIDs::scanRange); p.scanRate = r (ParamIDs::scanRate); p.scanShape = r (ParamIDs::scanShape);
        p.grainSize = r (ParamIDs::grainSize); p.grainSpray = r (ParamIDs::grainSpray);
        p.grainPitch = r (ParamIDs::grainPitch);
        p.scanIntro = r (ParamIDs::scanIntro); p.scanBlend = r (ParamIDs::scanBlend);
        p.start = r (ParamIDs::start);       p.end = r (ParamIDs::end);
        p.loopOn = r (ParamIDs::loopOn);     p.loopMode = r (ParamIDs::loopMode);
        p.loopStart = r (ParamIDs::loopStart); p.loopEnd = r (ParamIDs::loopEnd);
        p.xfade = r (ParamIDs::xfade);       p.reverse = r (ParamIDs::reverse);
        p.root = r (ParamIDs::root);         p.rootCents = r (ParamIDs::rootCents);
        p.tune = r (ParamIDs::tune);         p.fine = r (ParamIDs::fine);
        p.attack = r (ParamIDs::attack);     p.decay = r (ParamIDs::decay);
        p.sustain = r (ParamIDs::sustain);   p.release = r (ParamIDs::release);
        p.filter = r (ParamIDs::filter);     p.cutoff = r (ParamIDs::cutoff);
        p.reso = r (ParamIDs::reso);         p.gain = r (ParamIDs::gain);
        p.velAmp = r (ParamIDs::velAmp);     p.velFilter = r (ParamIDs::velFilter);
        p.fenvAmt = r (ParamIDs::fenvAmt);   p.fenvAtt = r (ParamIDs::fenvAtt);     p.fenvDec = r (ParamIDs::fenvDec);
        p.drift = r (ParamIDs::drift);       p.driftRate = r (ParamIDs::driftRate);
        p.unison = r (ParamIDs::unison);    p.detune = r (ParamIDs::detune);
        p.spread = r (ParamIDs::spread);

        auto& sl = slots[(size_t) slot];
        sl.keyLo = apvts.getRawParameterValue (slotParamID (slot, ParamIDs::keyLo));
        sl.keyHi = apvts.getRawParameterValue (slotParamID (slot, ParamIDs::keyHi));
        sl.velLo = apvts.getRawParameterValue (slotParamID (slot, ParamIDs::velLo));
        sl.velHi = apvts.getRawParameterValue (slotParamID (slot, ParamIDs::velHi));
    }

    for (int i = 0; i < glimt::numLfos; ++i)
    {
        auto& l = lfoPtrs[(size_t) i];
        l.shape = makePV (lfoParamID (i, ParamIDs::lfoShape));
        l.sync = makePV (lfoParamID (i, ParamIDs::lfoSync));
        l.rate = makePV (lfoParamID (i, ParamIDs::lfoRate));
        l.div = makePV (lfoParamID (i, ParamIDs::lfoDiv));
        l.retrig = makePV (lfoParamID (i, ParamIDs::lfoRetrig));
        l.depth = makePV (lfoParamID (i, ParamIDs::lfoDepth));
        lfos[(size_t) i].restart();
    }

    pRef = makePV (ParamIDs::refTone);
    pRefWave = makePV (ParamIDs::refWave);
    pRefLevel = makePV (ParamIDs::refLevel);
    pBendRange = makePV (ParamIDs::bendRange);

    // a fresh instance: the modwheel opens slot A's filter, as before it became a modulation source
    addModRow (glimt::srcModwheel, modTargetIndex (ParamIDs::cutoff), 0.4f);

    startTimer (200);
}

GlimtProcessor::PV GlimtProcessor::makePV (const juce::String& id) const
{
    PV pv;
    pv.raw = apvts.getRawParameterValue (id);
    pv.param = apvts.getParameter (id);
    jassert (pv.raw != nullptr && pv.param != nullptr);
    const auto it = modIndexByID.find (id);
    pv.mod = it == modIndexByID.end() ? -1 : it->second;
    return pv;
}

// value with modulation: offsets are in 0..1 units of the parameter's range, added to its position
float GlimtProcessor::v (const PV& pv) const noexcept
{
    const float base = pv.raw->load();
    if (pv.mod < 0) return base;
    const float off = modOffsets[(size_t) pv.mod];
    if (off == 0.0f) return base;
    const float norm = juce::jlimit (0.0f, 1.0f, pv.param->convertTo0to1 (base) + off);
    return pv.param->convertFrom0to1 (norm);
}

GlimtProcessor::~GlimtProcessor()
{
    *aliveFlag = false;                      // reads still on their way are dropped
    loader.removeAllJobs (true, 10000);
    stopTimer();
    cancelPendingUpdate();
}

void GlimtProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (auto& s : slots) s.engine.prepare (sampleRate, juce::jmax (512, samplesPerBlock));
    for (int s = 0; s < numSlots; ++s)
        muteGain[(size_t) s] = slots[(size_t) s].p.on.raw->load() > 0.5f ? 1.0f : 0.0f;
    shownOffsets.reserve (modOffsets.size());
}

double GlimtProcessor::getTailLengthSeconds() const
{
    float longest = 0.0f;
    for (const auto& sl : slots)
        if (sl.p.on.raw != nullptr && sl.p.on.raw->load() > 0.5f)
            longest = juce::jmax (longest, sl.p.release.raw->load());
    return (double) longest + 0.1;
}

bool GlimtProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

glimt::EngineParams GlimtProcessor::readParams (int slot) const noexcept
{
    const auto& q = slots[(size_t) slot].p;
    glimt::EngineParams p;
    p.start = v (q.start);              p.end = v (q.end);
    p.loopOn = v (q.loopOn) > 0.5f;     p.pingPong = v (q.loopMode) > 0.5f;
    p.loopStart = v (q.loopStart);      p.loopEnd = v (q.loopEnd);
    p.xfade = v (q.xfade);              p.reverse = v (q.reverse) > 0.5f;
    p.rootNote = v (q.root) + v (q.rootCents) / 100.0f;
    const float tune = std::round (v (q.tune));
    p.transpose = tune + v (q.fine) / 100.0f;
    p.tuneSemis = (int) tune;
    p.attack = v (q.attack);            p.decay = v (q.decay);
    p.sustain = v (q.sustain);          p.release = v (q.release);
    p.filterType = (int) std::lround (v (q.filter));
    p.cutoff = v (q.cutoff);            p.resonance = v (q.reso);
    p.gain = juce::Decibels::decibelsToGain (v (q.gain), -60.0f);
    p.velAmp = v (q.velAmp);            p.velFilter = v (q.velFilter);
    p.fenvAmount = v (q.fenvAmt);       p.fenvAttack = v (q.fenvAtt);  p.fenvDecay = v (q.fenvDec);
    p.drift = v (q.drift);              p.driftSpeed = v (q.driftRate);
    p.unison = (int) std::lround (v (q.unison));
    p.detune = v (q.detune);            p.spread = v (q.spread);

    p.pan = v (q.pan);
    p.fixedPitch = v (q.keyMode) > 0.5f;
    p.scan = v (q.playMode) > 0.5f;
    p.scanPos = v (q.scanPos);          p.scanRandom = v (q.scanRnd);
    p.scanRange = v (q.scanRange);      p.scanRate = v (q.scanRate);
    p.scanShape = (int) std::lround (v (q.scanShape));
    p.grainSize = v (q.grainSize);      p.grainSpray = v (q.grainSpray);
    p.grainPitch = v (q.grainPitch);
    p.scanIntro = v (q.scanIntro) > 0.5f; p.scanBlend = v (q.scanBlend);

    // shared: the reference tone sounds only in the slot that is open in the editor
    p.bendRange = v (pBendRange);
    p.refTone = v (pRef) > 0.5f && slot == selectedSlot.load();
    p.refWave = (int) std::lround (v (pRefWave));
    p.refGain = juce::Decibels::decibelsToGain (v (pRefLevel), -60.0f);
    return p;
}

// LFOs move on, then every row of the table adds its share to its target
void GlimtProcessor::updateModulation (int start, int len, double bpm, bool locked, double ppqStart, double sr) noexcept
{
    float src[glimt::numSources] {};
    for (int i = 0; i < glimt::numLfos; ++i)
    {
        auto& st = lfoSettings[(size_t) i];
        const auto& lp = lfoPtrs[(size_t) i];
        st.shape = (int) std::lround (v (lp.shape));
        st.sync = v (lp.sync) > 0.5f;
        st.rateHz = v (lp.rate);
        st.division = (int) std::lround (v (lp.div));
        st.retrig = v (lp.retrig) > 0.5f;

        auto& lfo = lfos[(size_t) i];
        if (st.sync && locked) lfo.lockTo (ppqStart + (start / sr) * (bpm / 60.0), st);
        else                   lfo.advance (len / sr, st, bpm);
        // Depth scales everything this LFO sends. It may itself be modulated (mod wheel -> depth, or another LFO):
        // v() reads the offsets of the previous 32 samples, so even an LFO on its own depth is no loop
        src[i] = lfo.value (st.shape) * juce::jlimit (0.0f, 1.0f, v (lp.depth));
    }
    src[glimt::srcModwheel] = modWheel.load();
    src[glimt::srcAftertouch] = aftertouch.load();

    std::fill (modOffsets.begin(), modOffsets.end(), 0.0f);
    for (auto& row : modRows)
    {
        const int s = row.source.load(), t = row.target.load();
        if (s < 0 || s >= glimt::numSources || t < 0 || t >= (int) modOffsets.size()) continue;
        if (glimt::isNoteSource (s)) continue;
        modOffsets[(size_t) t] += src[s] * row.amount.load();
    }

    // Velocity / Key / Random: each slot's engine gets its rows and works them out note by note
    numNoteRows.fill (0);
    for (auto& row : modRows)
    {
        const int s = row.source.load(), t = row.target.load();
        if (! glimt::isNoteSource (s) || t < 0 || t >= (int) noteTargets.size()) continue;
        const auto& nt = noteTargets[(size_t) t];
        const int slot = modTargets[(size_t) t].slot;
        if (nt.field == nullptr || slot < 0 || slot >= numSlots) continue;

        auto& rows = noteRows[(size_t) slot];
        int& count = numNoteRows[(size_t) slot];
        glimt::NoteMod* m = nullptr;
        for (int i = 0; i < count; ++i) if (rows[(size_t) i].lut == nt.lut.data()) m = &rows[(size_t) i];
        if (m == nullptr)
        {
            if (count >= glimt::Engine::maxNoteMods) continue;
            m = &rows[(size_t) count++];
            *m = {};
            m->field = nt.field;
            m->scale = nt.scale;
            m->whole = nt.whole;
            m->lut = nt.lut.data();
            const auto& pv = modTargetPV[(size_t) t];
            m->base = juce::jlimit (0.0f, 1.0f, pv.param->convertTo0to1 (pv.raw->load()) + modOffsets[(size_t) t]);
        }
        m->amount[s - glimt::srcVelocity] += row.amount.load();
    }
    for (int slot = 0; slot < numSlots; ++slot)
        slots[(size_t) slot].engine.setNoteMods (noteRows[(size_t) slot].data(), numNoteRows[(size_t) slot]);
}

bool GlimtProcessor::canModulatePerNote (int target) const noexcept
{
    return target >= 0 && target < (int) noteTargets.size() && noteTargets[(size_t) target].field != nullptr;
}

// a note for this slot? (a range set upside down still works)
bool GlimtProcessor::inRange (const Slot& sl, int note, int velocity) noexcept
{
    const int k0 = (int) sl.keyLo->load(), k1 = (int) sl.keyHi->load();
    const int v0 = (int) sl.velLo->load(), v1 = (int) sl.velHi->load();
    return note >= std::min (k0, k1) && note <= std::max (k0, k1)
        && velocity >= std::min (v0, v1) && velocity <= std::max (v0, v1);
}

void GlimtProcessor::handleMidi (const juce::MidiMessage& msg, const std::array<glimt::EngineParams, numSlots>& params,
                                 const std::array<bool, numSlots>& on, bool locked)
{
    if (msg.isController())
    {
        const int cc = msg.getControllerNumber();
        if (cc == 1) modWheel = (float) msg.getControllerValue() / 127.0f;

        const int learn = learnIndex.load();
        if (learn >= 0)
        {
            for (auto& c : ccMap) if (c.load() == learn) c = -1;   // one controller per parameter
            ccMap[(size_t) cc] = learn;
            learnIndex = -1;
            midiMapChanged = true;
        }
        else if (const int mapped = ccMap[(size_t) cc].load(); mapped >= 0 && mapped < allParams.size())
        {
            allParams[mapped]->setValueNotifyingHost ((float) msg.getControllerValue() / 127.0f);
        }
    }

    // aftertouch: channel pressure, or the pressure of the last key held (polyphonic aftertouch)
    if (msg.isChannelPressure())  aftertouch = (float) msg.getChannelPressureValue() / 127.0f;
    else if (msg.isAftertouch())  aftertouch = (float) msg.getAfterTouchValue() / 127.0f;

    if (msg.isNoteOn())
        for (int i = 0; i < glimt::numLfos; ++i)
            if (lfoSettings[(size_t) i].retrig && ! (lfoSettings[(size_t) i].sync && locked))
                lfos[(size_t) i].restart();

    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl = slots[(size_t) s];
        auto& e = sl.engine;
        if (msg.isNoteOn())                                  { if (on[(size_t) s] && inRange (sl, msg.getNoteNumber(), msg.getVelocity())) e.noteOn (msg.getNoteNumber(), msg.getFloatVelocity(), params[(size_t) s]); }
        else if (msg.isPitchWheel())                         e.setPitchBend ((float) (msg.getPitchWheelValue() - 8192) / 8192.0f);
        else if (msg.isNoteOff())                            e.noteOff (msg.getNoteNumber());
        else if (msg.isSustainPedalOn())                     e.setSustainPedal (true);
        else if (msg.isSustainPedalOff())                    e.setSustainPedal (false);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) e.allNotesOff();
    }
}

void GlimtProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    for (auto& sl : slots) sl.engine.beginBlock();

    // host tempo and position (for synced LFOs)
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPpq = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; hasPpq = true; }
            playing = pos->getIsPlaying();
        }
    }
    const bool locked = playing && hasPpq;
    const double sr = juce::jmax (1.0, getSampleRate());

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0);
    const int n = buffer.getNumSamples();

    std::array<glimt::EngineParams, numSlots> params;
    std::array<bool, numSlots> on {};

    auto renderAll = [&] (int from, int count)
    {
        for (int s = 0; s < numSlots; ++s)
            slots[(size_t) s].engine.render (L + from, R + from, count, params[(size_t) s]);
    };

    // modulation is updated every 32 samples (under 1 ms)
    constexpr int chunk = 32;
    auto it = midi.begin();
    const auto end = midi.end();

    for (int start = 0; start < n; start += chunk)
    {
        const int len = juce::jmin (chunk, n - start);
        updateModulation (start, len, bpm, locked, ppq, sr);
        for (int s = 0; s < numSlots; ++s)
        {
            params[(size_t) s] = readParams (s);
            // S: with a slot solo, the others are quiet (a muted slot stays muted even when solo)
            const int solo = soloSlot.load (std::memory_order_relaxed);
            on[(size_t) s] = v (slots[(size_t) s].p.on) > 0.5f && (solo < 0 || solo == s);

            // M: a muted slot fades out in a few ms (notes that were playing too), then stops
            // a new preset or a removed sample: what was still sounding (release tails too) fades out the same way
            auto& mg = muteGain[(size_t) s];
            const bool stopping = stopRequest[(size_t) s].load (std::memory_order_relaxed);
            const float targetGain = on[(size_t) s] && ! stopping ? 1.0f : 0.0f;
            const float before = mg;
            mg = targetGain > mg ? juce::jmin (1.0f, mg + 0.2f) : juce::jmax (0.0f, mg - 0.2f);
            params[(size_t) s].gain *= 0.5f * (before + mg);
            if (mg == 0.0f && (before > 0.0f || stopping))
            {
                slots[(size_t) s].engine.stopAll();
                stopRequest[(size_t) s].store (false, std::memory_order_relaxed);
            }
        }

        int pos = start;
        while (it != end && (*it).samplePosition < start + len)
        {
            const auto meta = *it;
            const int t = juce::jlimit (start, start + len, meta.samplePosition);
            if (t > pos) { renderAll (pos, t - pos); pos = t; }
            handleMidi (meta.getMessage(), params, on, locked);
            ++it;
        }
        if (pos < start + len) renderAll (pos, start + len - pos);
    }
    for (; it != end; ++it) handleMidi ((*it).getMessage(), params, on, locked); // anything stamped past the block

    // output level for the VU meter: the loudest block RMS since the editor last looked
    {
        const int n = buffer.getNumSamples();
        double sum = 0.0;
        for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
        {
            const float* d = buffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i) sum += (double) d[i] * d[i];
        }
        const float rms = n > 0 ? (float) std::sqrt (sum / (double) (n * juce::jmin (2, buffer.getNumChannels()))) : 0.0f;
        if (rms > outLevel.load (std::memory_order_relaxed)) outLevel.store (rms, std::memory_order_relaxed);
    }

    // for drawing
    // the bars under the values also show the newest note's Velocity / Key / Random share
    std::vector<float>& shown = shownOffsets;
    shown.assign (modOffsets.begin(), modOffsets.end());
    for (auto& row : modRows)
    {
        const int s = row.source.load(), t = row.target.load();
        if (! glimt::isNoteSource (s) || ! canModulatePerNote (t)) continue;
        const int slot = modTargets[(size_t) t].slot;
        shown[(size_t) t] += row.amount.load() * slots[(size_t) slot].engine.getShownNoteSource (s - glimt::srcVelocity);
    }
    for (size_t i = 0; i < modOffsets.size(); ++i) uiOffsets[i].store (shown[i], std::memory_order_relaxed);
    for (int i = 0; i < glimt::numLfos; ++i)
        lfoShown[(size_t) i].store (lfos[(size_t) i].value (lfoSettings[(size_t) i].shape), std::memory_order_relaxed);
}

//==============================================================================
void GlimtProcessor::setParam (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

//==============================================================================
// a path saved on another system (C:\... on a Mac, /Users/... on Windows) can't be a File here,
// but its file name is all the search needs
juce::File GlimtProcessor::fileFromSavedPath (const juce::String& path)
{
    if (juce::File::isAbsolutePath (path)) return juce::File (path);
    const auto name = path.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("glimt-lost").getChildFile (name);
}

juce::File GlimtProcessor::getSamplesFolder() const
{
    return settings != nullptr ? juce::File (settings->getValue ("samplesFolder")) : juce::File();
}

void GlimtProcessor::setSamplesFolder (const juce::File& folder)
{
    if (settings == nullptr) return;
    settings->setValue ("samplesFolder", folder.getFullPathName());
    settings->saveIfNeeded();
    retryMissing();
}

// a file with the same name (letter case ignored) in the samples folder or next to the other
// loaded samples, searched one level of folders deeper at a time
juce::File GlimtProcessor::findByName (const juce::File& lost, const juce::Array<juce::File>& extraFolders) const
{
    const auto name = lost.getFileName();
    if (name.isEmpty()) return {};

    juce::Array<juce::File> roots;
    for (auto& f : extraFolders) if (f.isDirectory()) roots.addIfNotAlreadyThere (f);
    for (const auto& sl : slots)
        if (sl.currentFile.existsAsFile()) roots.addIfNotAlreadyThere (sl.currentFile.getParentDirectory());
    if (getSamplesFolder().isDirectory()) roots.addIfNotAlreadyThere (getSamplesFolder());

    for (auto& root : roots)
    {
        auto direct = root.getChildFile (name);
        if (direct.existsAsFile()) return direct;
    }
    for (auto& root : roots)
    {
        int looked = 0;
        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles))
        {
            if (entry.getFile().getFileName().equalsIgnoreCase (name)) return entry.getFile();
            if (++looked > 200000) break;   // a whole disk is not a samples folder
        }
    }
    return {};
}

void GlimtProcessor::loadOrMarkMissing (int slot, const juce::File& f)
{
    auto& sl = slots[(size_t) slot];
    const auto found = f.existsAsFile() ? f : findByName (f, {});
    if (found.existsAsFile() && loadFile (slot, found, false)) return;

    // nothing there: say so instead of keeping an old sound or staying silent
    ++sl.loadGeneration;
    sl.loading = false;
    if (sl.uiSample != nullptr) retired.push_back (sl.uiSample);
    sl.uiSample = nullptr;
    sl.engine.setSample (nullptr);
    sl.currentFile = juce::File();
    sl.missingFile = f;
    sendChangeMessage();
}

bool GlimtProcessor::locateMissing (int slot, const juce::File& chosen)
{
    if (! loadFile (slot, chosen, false)) return false;
    // whatever else is missing is often in the same folder
    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl = slots[(size_t) s];
        if (sl.missingFile == juce::File()) continue;
        const auto found = findByName (sl.missingFile, { chosen.getParentDirectory(), chosen.getParentDirectory().getParentDirectory() });
        if (found.existsAsFile()) loadFile (s, found, false);
    }
    markDirty();   // the project now has the new paths to save
    return true;
}

void GlimtProcessor::retryMissing()
{
    for (int s = 0; s < numSlots; ++s)
        if (slots[(size_t) s].missingFile != juce::File())
            loadOrMarkMissing (s, slots[(size_t) s].missingFile);
    sendChangeMessage();
    markDirty();
}

// reads a whole file (up to 10 minutes); safe on any thread
glimt::SamplePtr GlimtProcessor::readSample (juce::AudioFormatManager& fm, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 16 || reader->sampleRate <= 0)
        return nullptr;

    const auto maxLen = (juce::int64) (reader->sampleRate * 60.0 * 10.0); // up to 10 minutes
    const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
    const int chans = reader->numChannels > 1 ? 2 : 1;

    juce::AudioBuffer<float> buf (chans, len);
    reader->read (&buf, 0, len, 0, true, true);

    auto data = std::make_shared<glimt::SampleData>();
    data->sampleRate = reader->sampleRate;
    data->left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + len);
    const float* right = buf.getReadPointer (chans > 1 ? 1 : 0);
    data->right.assign (right, right + len);
    return data;
}

bool GlimtProcessor::canRead (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    return reader != nullptr && reader->lengthInSamples >= 16 && reader->sampleRate > 0;
}

void GlimtProcessor::installSample (int slot, glimt::SamplePtr data, const juce::File& file, bool detect)
{
    auto& sl = slots[(size_t) slot];
    if (sl.uiSample != nullptr) retired.push_back (sl.uiSample);
    sl.uiSample = data;
    sl.engine.setSample (data);
    sl.currentFile = file;
    sl.missingFile = juce::File();
    sl.loading = false;

    if (detect) detectRoot (slot);
    else sl.detectionText = {};

    sendChangeMessage();
}

bool GlimtProcessor::loadFile (int slot, const juce::File& file, bool detect, bool background)
{
    auto& sl = slots[(size_t) slot];
    const int gen = ++sl.loadGeneration;   // a newer load or a removal makes older reads land nowhere

    if (! background)
    {
        auto data = readSample (formats, file);
        if (data == nullptr) return false;
        installSample (slot, data, file, detect);
        return true;
    }

    // a quick look now (so the caller knows the file is usable), the reading on the loader thread:
    // a long file doesn't freeze the window
    if (! canRead (file)) return false;
    sl.currentFile = file;
    sl.missingFile = juce::File();
    sl.detectionText = {};
    sl.loading = true;
    sendChangeMessage();

    auto alive = aliveFlag;
    loader.addJob ([this, slot, file, detect, gen, alive]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto data = readSample (fm, file);
        juce::MessageManager::callAsync ([this, slot, file, detect, gen, alive, data]
        {
            if (! *alive) return;
            auto& s2 = slots[(size_t) slot];
            if (s2.loadGeneration != gen) return;      // replaced or removed meanwhile
            if (data == nullptr) { s2.loading = false; loadOrMarkMissing (slot, file); return; }
            installSample (slot, data, file, detect);
        });
    });
    return true;
}

void GlimtProcessor::detectRoot (int slot)
{
    auto& sl = slots[(size_t) slot];
    if (sl.uiSample == nullptr || sl.loading) return;   // still reading: it detects once the sound is in

    const float midi = glimt::detectPitchMidi (*sl.uiSample);
    if (midi < 0.0f)
    {
        sl.detectionText = "no clear pitch";
    }
    else
    {
        const int root = juce::jlimit (0, 127, juce::roundToInt (midi));
        const float cents = juce::jlimit (-50.0f, 50.0f, (midi - (float) root) * 100.0f);
        setParam (slotParamID (slot, ParamIDs::root), (float) root);
        setParam (slotParamID (slot, ParamIDs::rootCents), cents);
        sl.detectionText = "detected " + noteName (root) + " " + signedText (cents, 0, " c");
    }
    sendChangeMessage();
}

void GlimtProcessor::stepFile (int slot, int delta)
{
    const auto current = slots[(size_t) slot].currentFile;
    if (! current.existsAsFile()) return;

    auto files = current.getParentDirectory().findChildFiles (juce::File::findFiles, false, audioWildcard());
    files.removeIf ([] (const juce::File& f) { return f.getFileName().startsWith ("._"); });
    if (files.isEmpty()) return;

    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });

    int index = files.indexOf (current);
    if (index < 0) index = 0;

    // skip files that fail to load
    for (int tries = 0; tries < files.size(); ++tries)
    {
        index = (index + delta + files.size()) % files.size();
        if (userLoadSample (slot, files[index])) return;
    }
}

//==============================================================================
void GlimtProcessor::timerCallback()
{
    if (midiMapChanged.exchange (false)) sendChangeMessage(); // a controller was just learned

    // free replaced samples here (message thread), once no voice uses them
    retired.erase (std::remove_if (retired.begin(), retired.end(),
                                   [] (const glimt::SamplePtr& s) { return s.use_count() <= 1; }),
                   retired.end());
}

void GlimtProcessor::handleAsyncUpdate()
{
    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl = slots[(size_t) s];
        if (sl.pendingClear) clearSlot (s);
        else if (sl.pendingFile != juce::File()) loadOrMarkMissing (s, sl.pendingFile);
        sl.pendingFile = juce::File();
        sl.pendingClear = false;
    }
}

void GlimtProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    for (int s = 0; s < numSlots; ++s)
        state.setProperty (fileKey (s), sampleFileFor (s).getFullPathName(), nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("selectedSlot", selectedSlot.load(), nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    if (auto xml = state.createXml())
    {
        writeModRows (*xml);
        auto* midiXml = xml->createNewChildElement ("MIDI");
        for (int cc = 0; cc < 128; ++cc)
        {
            const int idx = ccMap[(size_t) cc].load();
            if (idx < 0 || idx >= allParams.size()) continue;
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (allParams[idx]))
            {
                auto* e = midiXml->createNewChildElement ("CC");
                e->setAttribute ("cc", cc);
                e->setAttribute ("param", rp->getParameterID());
            }
        }
        copyXmlToBinary (*xml, dest);
    }
}

void GlimtProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    // the modulation table and MIDI map live next to the parameters
    if (auto* modXml = xml->getChildByName ("MOD")) loadModRows (modXml);
    for (auto& c : ccMap) c = -1;
    if (auto* midiXml = xml->getChildByName ("MIDI"))
        for (auto* e : midiXml->getChildWithTagNameIterator ("CC"))
        {
            const int cc = e->getIntAttribute ("cc", -1);
            const int idx = paramIndex (e->getStringAttribute ("param"));
            if (cc >= 0 && cc < 128 && idx >= 0) ccMap[(size_t) cc] = idx;
        }
    xml->deleteAllChildElementsWithTagName ("MOD");
    xml->deleteAllChildElementsWithTagName ("MIDI");

    auto tree = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (tree);
    presetName = tree.getProperty ("presetName").toString();
    setSelectedSlot ((int) tree.getProperty ("selectedSlot", 0));
    setUiScale ((float) tree.getProperty ("uiScale", 1.0f));
    undoManager.clearUndoHistory();

    const bool onMessageThread = juce::MessageManager::getInstanceWithoutCreating() != nullptr
                              && juce::MessageManager::getInstance()->isThisTheMessageThread();
    bool deferred = false;

    for (int s = 0; s < numSlots; ++s)
    {
        const auto path = tree.getProperty (fileKey (s)).toString();
        if (path.isEmpty())
        {
            // an empty slot in the saved state is empty here too
            if (slots[(size_t) s].currentFile == juce::File() && slots[(size_t) s].missingFile == juce::File()) continue;
            if (onMessageThread) clearSlot (s, false);
            else { slots[(size_t) s].pendingClear = true; deferred = true; }
            continue;
        }
        const auto f = fileFromSavedPath (path);
        if (onMessageThread) loadOrMarkMissing (s, f); // keeps the saved root note
        else { slots[(size_t) s].pendingFile = f; slots[(size_t) s].pendingClear = false; deferred = true; }
    }
    if (deferred) triggerAsyncUpdate();
    sendChangeMessage();
}

// the reference tone and Snap are tools for working, not part of a sound: presets leave them alone
static bool isToolParam (const juce::String& id)
{
    return id == ParamIDs::refTone || id == ParamIDs::refWave || id == ParamIDs::refLevel || id == ParamIDs::snap;
}

//==============================================================================
juce::File GlimtProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Glimt").getChildFile ("Presets");
}

juce::Array<juce::File> GlimtProcessor::getPresets() const
{
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.glimt");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    return files;
}

juce::String GlimtProcessor::presetFileName (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim());
}

juce::File GlimtProcessor::presetFile (const juce::String& name)
{
    return presetFolder().getChildFile (presetFileName (name) + ".glimt");
}

// "Deep Well samples" next to "Deep Well.glimt": copies of the sounds, for another computer
juce::File GlimtProcessor::presetSamplesFolder (const juce::String& name)
{
    return presetFolder().getChildFile (presetFileName (name) + " samples");
}

bool GlimtProcessor::savePreset (const juce::String& nameIn, bool copySamples)
{
    const auto name = presetFileName (nameIn);
    if (name.isEmpty() || name == initPresetName) return false;

    auto folder = presetFolder();
    if (! folder.createDirectory()) return false;

    auto state = apvts.copyState();
    juce::XmlElement xml ("GlimtPreset");
    xml.setAttribute ("version", 2);
    xml.setAttribute ("withSample", true);
    const auto samplesDir = presetSamplesFolder (name);
    for (int s = 0; s < numSlots; ++s)
    {
        auto f = sampleFileFor (s);
        if (f == juce::File()) continue;
        if (copySamples && f.existsAsFile() && ! f.isAChildOf (samplesDir))
        {
            // copy the sound next to the preset; the preset then points at the copy
            samplesDir.createDirectory();
            // the same name from two folders must not end up as one file
            auto copy = samplesDir.getChildFile (f.getFileName());
            if (copy.existsAsFile() && copy.getSize() != f.getSize())
                copy = samplesDir.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension(), false);
            if (copy.existsAsFile() || f.copyFileTo (copy)) f = copy;
        }
        xml.setAttribute (fileKey (s), f.getFullPathName());
    }

    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        const auto child = state.getChild (i);
        const auto id = child.getProperty ("id").toString();
        if (id.isEmpty() || isToolParam (id)) continue;
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) child.getProperty ("value"));
    }

    writeModRows (xml);
    if (! xml.writeTo (presetFile (name))) return false;
    presetName = name;
    sendChangeMessage();
    return true;
}

bool GlimtProcessor::renamePreset (const juce::String& newNameIn)
{
    const auto newName = presetFileName (newNameIn);
    const auto from = presetFile (presetName);
    if (newName.isEmpty() || newName == initPresetName || ! from.existsAsFile()) return false;
    const auto to = presetFile (newName);
    const bool sameFile = to.getFullPathName().equalsIgnoreCase (from.getFullPathName());   // only the letter case changes
    if ((to.exists() && ! sameFile) || ! from.moveFileTo (to)) return false;

    // its copied samples go along; the paths inside the preset are fixed up
    const auto oldSamples = presetSamplesFolder (presetName), newSamples = presetSamplesFolder (newName);
    if (oldSamples.isDirectory() && ! newSamples.exists() && oldSamples.moveFileTo (newSamples))
        if (auto xml = juce::XmlDocument::parse (to))
        {
            for (int s = 0; s < numSlots; ++s)
            {
                const auto path = xml->getStringAttribute (fileKey (s));
                if (path.isNotEmpty() && juce::File (path).isAChildOf (oldSamples))
                    xml->setAttribute (fileKey (s), newSamples.getChildFile (juce::File (path).getRelativePathFrom (oldSamples)).getFullPathName());
            }
            xml->writeTo (to);

            // slots playing those copies now find them in the new folder
            for (auto& sl : slots)
            {
                if (sl.currentFile.isAChildOf (oldSamples))
                    sl.currentFile = newSamples.getChildFile (sl.currentFile.getRelativePathFrom (oldSamples));
                if (sl.missingFile.isAChildOf (oldSamples))
                    sl.missingFile = newSamples.getChildFile (sl.missingFile.getRelativePathFrom (oldSamples));
            }
            markDirty();
        }
    presetName = newName;
    sendChangeMessage();
    return true;
}

bool GlimtProcessor::deletePreset()
{
    const auto file = presetFile (presetName);
    if (presetName.isEmpty() || presetName == initPresetName || ! file.existsAsFile()) return false;
    file.moveToTrash();                                   // to the Trash, not gone for good
    // its copied samples go too, unless a slot is playing one of them right now
    const auto samples = presetSamplesFolder (presetName);
    bool inUse = false;
    for (int s = 0; s < numSlots; ++s)
        if (sampleFileFor (s).isAChildOf (samples)) inUse = true;
    if (samples.isDirectory() && ! inUse) samples.moveToTrash();
    presetName = {};                                      // the sound stays loaded, just unnamed
    sendChangeMessage();
    return true;
}

bool GlimtProcessor::loadPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("GlimtPreset")) return false;

    undoManager.beginNewTransaction ("Load preset");
    for (auto& r : stopRequest) r = true;     // the old sound doesn't ring on into the new preset

    // with sample: load the samples first (their root notes come from the preset)
    // presets saved with their samples say which slots were empty: those are emptied here too,
    // so nothing from the previous preset stays behind (old settings-only presets keep the sounds)
    const bool withSamples = xml->getBoolAttribute ("withSample", false);
    std::array<bool, numSlots> sampleFromPreset {};
    for (int s = 0; s < numSlots; ++s)
    {
        const auto path = xml->getStringAttribute (fileKey (s));
        if (path.isEmpty())
        {
            if (withSamples) { setSampleUndoable (s, {}); sampleFromPreset[(size_t) s] = true; }
            continue;
        }
        auto f = fileFromSavedPath (path);
        // copied with the preset: the "<name> samples" folder next to it, wherever the presets now live
        const auto local = file.getSiblingFile (file.getFileNameWithoutExtension() + " samples").getChildFile (f.getFileName());
        if (! f.existsAsFile() && local.existsAsFile()) f = local;
        setSampleUndoable (s, f);
        sampleFromPreset[(size_t) s] = slots[(size_t) s].missingFile == juce::File();
    }

    // every parameter gets the preset's value, or its default when the preset doesn't have it
    // (a preset saved before that parameter existed): nothing is left over from the sound before
    std::map<juce::String, float> saved;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        saved[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");

    for (auto* ap : getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap);
        if (p == nullptr) continue;
        const auto id = p->getParameterID();
        if (isToolParam (id)) continue;

        // a settings-only preset keeps the tuning of the samples that are loaded
        bool skip = false;
        for (int s = 0; s < numSlots; ++s)
            if (! sampleFromPreset[(size_t) s]
                && (id == slotParamID (s, ParamIDs::root) || id == slotParamID (s, ParamIDs::rootCents)))
                skip = true;
        if (skip) continue;

        const auto it = saved.find (id);
        const float norm = it != saved.end() ? p->convertTo0to1 (it->second) : p->getDefaultValue();
        if (std::abs (p->getValue() - norm) < 1.0e-7f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    }

    // the modulation table and the name, as part of the same step of undo
    std::vector<RowInfo> rows;
    if (auto* modXml = xml->getChildByName ("MOD")) rows = readModRows (modXml);
    else                                           rows = getModRows();   // very old presets keep the table
    setTableAndNameUndoable (rows, file.getFileNameWithoutExtension());
    return true;
}

//==============================================================================
// A change of a slot's sound as one step of undo: what was there before and what came after
// (an empty File = no sample). A lost file comes back as lost.
namespace
{
    struct SampleAction : public juce::UndoableAction
    {
        SampleAction (GlimtProcessor& p, int s, juce::File before, juce::File after, bool freshPick)
            : proc (p), slot (s), from (std::move (before)), to (std::move (after)), fresh (freshPick) {}

        bool perform() override { proc.applySample (slot, to, first && fresh); first = false; return true; }
        bool undo() override    { proc.applySample (slot, from, false); return true; }
        int getSizeInUnits() override { return 1; }

        GlimtProcessor& proc;
        const int slot;
        const juce::File from, to;
        const bool fresh;
        bool first = true;
    };
}

// inside a preset load: part of that step of undo, root notes come from the preset
void GlimtProcessor::setSampleUndoable (int slot, const juce::File& file)
{
    if (file == sampleFileFor (slot) && file != juce::File())
    {
        loadOrMarkMissing (slot, file);   // same file: just make sure it is there
        return;
    }
    if (file == juce::File() && sampleFileFor (slot) == juce::File()) return;
    undoManager.perform (new SampleAction (*this, slot, sampleFileFor (slot), file, false));
}

void GlimtProcessor::applySample (int slot, const juce::File& file, bool freshPick)
{
    if (file == juce::File())  clearSlot (slot);
    else if (freshPick)        loadFile (slot, file, true, true);   // a new pick: find its root note
    else                       loadOrMarkMissing (slot, file);      // undo / redo: the root note is in the undo too
    markDirty();
}

bool GlimtProcessor::userLoadSample (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= numSlots || ! canRead (file)) return false;
    undoManager.beginNewTransaction ("Load sample");
    undoManager.perform (new SampleAction (*this, slot, sampleFileFor (slot), file, true));
    return true;   // a muted slot stays muted: M shows it, empty or not
}

void GlimtProcessor::userRemoveSample (int slot)
{
    if (slot < 0 || slot >= numSlots || sampleFileFor (slot) == juce::File()) return;
    undoManager.beginNewTransaction ("Remove sample");
    undoManager.perform (new SampleAction (*this, slot, sampleFileFor (slot), juce::File(), false));
}

//==============================================================================
// the parameters of one slot, as (name without the slot prefix, parameter)
static bool isSlotSetting (const juce::String& bare)
{
    // these belong to the sample or the slot key, not to the sound
    return bare != ParamIDs::slotOn && bare != ParamIDs::root && bare != ParamIDs::rootCents;
}

void GlimtProcessor::copySlotSettings (int slot)
{
    slotClipboard.clear();
    for (auto* ap : getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap);
        if (p == nullptr) continue;
        // slot B's IDs ("b_...") give the list of per-slot names
        const auto idB = p->getParameterID();
        if (! idB.startsWith ("b_")) continue;
        const auto bare = idB.substring (2);
        if (! isSlotSetting (bare)) continue;
        if (auto* src = apvts.getParameter (slotParamID (slot, bare.toRawUTF8())))
            slotClipboard[bare] = src->getValue();
    }
}

void GlimtProcessor::pasteSlotSettings (int slot)
{
    if (slotClipboard.empty()) return;
    undoManager.beginNewTransaction ("Paste slot settings");
    for (const auto& [bare, value] : slotClipboard)
        if (auto* p = apvts.getParameter (slotParamID (slot, bare.toRawUTF8())))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (value);
            p->endChangeGesture();
        }
}

// empties a slot: no sample, nothing missing; its settings stay
void GlimtProcessor::clearSlot (int slot, bool notify)
{
    if (slot < 0 || slot >= numSlots) return;
    auto& sl = slots[(size_t) slot];
    ++sl.loadGeneration;
    sl.loading = false;
    stopRequest[(size_t) slot] = true;        // its notes and tails stop too
    if (sl.uiSample != nullptr) retired.push_back (sl.uiSample);
    sl.uiSample = nullptr;
    sl.engine.setSample (nullptr);
    sl.currentFile = juce::File();
    sl.missingFile = juce::File();
    sl.detectionText = {};
    if (notify) sendChangeMessage();
}

// the arrows go round Init and then the saved presets
void GlimtProcessor::stepPreset (int delta)
{
    const auto presets = getPresets();
    const int count = presets.size() + 1;           // 0 = Init

    int index = -1;
    if (presetName == initPresetName) index = 0;
    for (int i = 0; i < presets.size(); ++i)
        if (presets[i].getFileNameWithoutExtension() == presetName) index = i + 1;

    index = index < 0 ? (delta > 0 ? 0 : count - 1)
                      : (index + delta + count) % count;
    if (index == 0) loadInitPreset();
    else            loadPreset (presets[index - 1]);
}

// a blank page: every setting at its default, no samples, no modulation
void GlimtProcessor::loadInitPreset()
{
    undoManager.beginNewTransaction ("Init preset");
    for (auto& r : stopRequest) r = true;

    for (int s = 0; s < numSlots; ++s)
        setSampleUndoable (s, {});

    for (auto* ap : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (ap))
        {
            if (isToolParam (p->getParameterID())) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }

    setTableAndNameUndoable ({}, initPresetName);
}

//==============================================================================
int GlimtProcessor::paramIndex (const juce::String& id) const
{
    const auto it = paramIndexByID.find (id);
    return it == paramIndexByID.end() ? -1 : it->second;
}

int GlimtProcessor::modTargetIndex (const juce::String& id) const
{
    const auto it = modIndexByID.find (id);
    return it == modIndexByID.end() ? -1 : it->second;
}

std::vector<GlimtProcessor::RowInfo> GlimtProcessor::getModRows() const
{
    std::vector<RowInfo> rows;
    for (int i = 0; i < glimt::maxModRows; ++i)
    {
        const auto& r = modRows[(size_t) i];
        if (r.source.load() >= 0 || r.target.load() >= 0)
            rows.push_back ({ i, r.source.load(), r.target.load(), r.amount.load() });
    }
    return rows;
}

int GlimtProcessor::addModRow (int source, int target, float amount)
{
    for (int i = 0; i < glimt::maxModRows; ++i)
    {
        auto& r = modRows[(size_t) i];
        if (r.source.load() >= 0 || r.target.load() >= 0) continue;
        r.amount = amount;
        r.target = target;
        r.source = source;
        sendChangeMessage();
        markDirty();
        return i;
    }
    return -1;
}

void GlimtProcessor::setModRow (int row, int source, int target, float amount)
{
    if (row < 0 || row >= glimt::maxModRows) return;
    auto& r = modRows[(size_t) row];
    r.source = source;
    r.target = target;
    r.amount = juce::jlimit (-1.0f, 1.0f, amount);
}

void GlimtProcessor::removeModRow (int row)
{
    if (row < 0 || row >= glimt::maxModRows) return;
    modRows[(size_t) row].clear();
    sendChangeMessage();
    markDirty();
}

float GlimtProcessor::getModOffset (int target) const noexcept
{
    if (target < 0 || target >= (int) modTargets.size()) return 0.0f;
    return uiOffsets[(size_t) target].load (std::memory_order_relaxed);
}

void GlimtProcessor::writeModRows (juce::XmlElement& parent) const
{
    auto* modXml = parent.createNewChildElement ("MOD");
    for (const auto& r : getModRows())
    {
        auto* e = modXml->createNewChildElement ("ROW");
        e->setAttribute ("source", r.source);
        e->setAttribute ("target", r.target >= 0 ? modTargets[(size_t) r.target].id : juce::String());
        e->setAttribute ("amount", (double) r.amount);
    }
}

std::vector<GlimtProcessor::RowInfo> GlimtProcessor::readModRows (const juce::XmlElement* modXml) const
{
    std::vector<RowInfo> rows;
    for (auto* e : modXml->getChildWithTagNameIterator ("ROW"))
    {
        if ((int) rows.size() >= glimt::maxModRows) break;
        int source = e->getIntAttribute ("source", -1);
        if (source < 0 || source >= glimt::numSources) source = -1;   // from a newer Glimt: unknown here
        rows.push_back ({ (int) rows.size(), source, modTargetIndex (e->getStringAttribute ("target")),
                          juce::jlimit (-1.0f, 1.0f, (float) e->getDoubleAttribute ("amount")) });
    }
    return rows;
}

void GlimtProcessor::setModTable (const std::vector<RowInfo>& rows)
{
    for (auto& r : modRows) r.clear();
    int i = 0;
    for (const auto& r : rows)
        if (i < glimt::maxModRows) setModRow (i++, r.source, r.target, r.amount);
    sendChangeMessage();
}

void GlimtProcessor::loadModRows (juce::XmlElement* modXml)
{
    setModTable (readModRows (modXml));
}

namespace
{
    // the modulation table and the preset name before / after a preset load, for undo
    struct TableAction : public juce::UndoableAction
    {
        TableAction (GlimtProcessor& p, std::vector<GlimtProcessor::RowInfo> a, std::vector<GlimtProcessor::RowInfo> b,
                     juce::String na, juce::String nb)
            : proc (p), before (std::move (a)), after (std::move (b)), nameBefore (std::move (na)), nameAfter (std::move (nb)) {}

        bool perform() override { proc.setTableAndName (after, nameAfter); return true; }
        bool undo() override    { proc.setTableAndName (before, nameBefore); return true; }
        int getSizeInUnits() override { return 1; }

        GlimtProcessor& proc;
        const std::vector<GlimtProcessor::RowInfo> before, after;
        const juce::String nameBefore, nameAfter;
    };
}

void GlimtProcessor::setTableAndName (const std::vector<RowInfo>& rows, const juce::String& name)
{
    presetName = name;
    setModTable (rows);
    markDirty();
}

void GlimtProcessor::setTableAndNameUndoable (const std::vector<RowInfo>& rows, const juce::String& name)
{
    undoManager.perform (new TableAction (*this, getModRows(), rows, presetName, name));
}

void GlimtProcessor::startMidiLearn (const juce::String& id)  { learnIndex = paramIndex (id); }
bool GlimtProcessor::isLearning (const juce::String& id) const { const int i = learnIndex.load(); return i >= 0 && i == paramIndex (id); }

int GlimtProcessor::getMidiCC (const juce::String& id) const
{
    const int idx = paramIndex (id);
    if (idx < 0) return -1;
    for (int cc = 0; cc < 128; ++cc) if (ccMap[(size_t) cc].load() == idx) return cc;
    return -1;
}

void GlimtProcessor::forgetMidi (const juce::String& id)
{
    const int idx = paramIndex (id);
    for (auto& c : ccMap) if (idx >= 0 && c.load() == idx) c = -1;
}

juce::AudioProcessorEditor* GlimtProcessor::createEditor()
{
    return new GlimtEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlimtProcessor();
}
