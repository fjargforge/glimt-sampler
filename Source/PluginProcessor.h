#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <array>
#include "Engine.h"
#include "Modulation.h"
#include <map>

namespace ParamIDs
{
    inline constexpr const char* start     = "start";
    inline constexpr const char* end       = "end";
    inline constexpr const char* loopOn    = "loopOn";
    inline constexpr const char* loopMode  = "loopMode";
    inline constexpr const char* loopStart = "loopStart";
    inline constexpr const char* loopEnd   = "loopEnd";
    inline constexpr const char* xfade     = "xfade";
    inline constexpr const char* reverse   = "reverse";
    inline constexpr const char* root      = "root";
    inline constexpr const char* rootCents = "rootCents";
    inline constexpr const char* tune      = "tune";
    inline constexpr const char* fine      = "fine";
    inline constexpr const char* attack    = "attack";
    inline constexpr const char* decay     = "decay";
    inline constexpr const char* sustain   = "sustain";
    inline constexpr const char* release   = "release";
    inline constexpr const char* filter    = "filter";
    inline constexpr const char* cutoff    = "cutoff";
    inline constexpr const char* reso      = "reso";
    inline constexpr const char* gain      = "gain";
    inline constexpr const char* refTone   = "refTone";
    inline constexpr const char* refWave   = "refWave";
    inline constexpr const char* refLevel  = "refLevel";
    inline constexpr const char* bendRange = "bendRange";
    inline constexpr const char* velAmp    = "velAmp";
    inline constexpr const char* velFilter = "velFilter";
    inline constexpr const char* fenvAmt   = "fenvAmount";
    inline constexpr const char* fenvAtt   = "fenvAttack";
    inline constexpr const char* fenvDec   = "fenvDecay";
    inline constexpr const char* drift     = "drift";
    inline constexpr const char* driftRate = "driftSpeed";
    inline constexpr const char* unison    = "unison";
    inline constexpr const char* detune    = "detune";
    inline constexpr const char* spread    = "spread";
    inline constexpr const char* snap      = "snap";
}

// Four sample slots (A, B, C, D) play together. Slot A uses the plain parameter IDs above,
// B / C / D the same IDs with "b_", "c_", "d_" in front. Reference tone, bend range and snap are shared.
namespace ParamIDs
{
    inline constexpr const char* slotOn    = "on";
    inline constexpr const char* pan       = "pan";
    inline constexpr const char* keyMode   = "keyMode";   // Pitched / Fixed
    inline constexpr const char* playMode  = "playMode";  // Normal / Scan
    inline constexpr const char* scanPos   = "scanPos";
    inline constexpr const char* scanRnd   = "scanRandom";
    inline constexpr const char* scanRange = "scanRange";
    inline constexpr const char* scanRate  = "scanRate";
    inline constexpr const char* scanShape = "scanShape";
    inline constexpr const char* grainSize  = "grainSize";
    inline constexpr const char* grainSpray = "grainSpray";
    inline constexpr const char* grainPitch = "grainPitch";
    inline constexpr const char* scanIntro  = "scanIntro";
    inline constexpr const char* scanBlend  = "scanBlend";
    // which keys and how hard: the slot plays only notes inside both ranges
    inline constexpr const char* keyLo     = "keyLow";
    inline constexpr const char* keyHi     = "keyHigh";
    inline constexpr const char* velLo     = "velLow";
    inline constexpr const char* velHi     = "velHigh";

    // LFO n (1..4): "lfo1_shape" etc.
    inline constexpr const char* lfoShape  = "shape";
    inline constexpr const char* lfoSync   = "sync";
    inline constexpr const char* lfoRate   = "rate";
    inline constexpr const char* lfoDiv    = "div";
    inline constexpr const char* lfoRetrig = "retrig";
    inline constexpr const char* lfoDepth  = "depth";    // how much of the LFO reaches its targets (all its rows at once)
}

inline juce::String lfoParamID (int lfo, const char* base) { return "lfo" + juce::String (lfo + 1) + "_" + base; }

inline constexpr int numSlots = 4;

inline juce::String slotParamID (int slot, const char* base)
{
    if (slot <= 0) return base;
    return juce::String::charToString ((juce::juce_wchar) ('a' + slot)) + "_" + base;
}

inline juce::String slotName (int slot) { return juce::String::charToString ((juce::juce_wchar) ('A' + slot)); }

class GlimtProcessor : public juce::AudioProcessor,
                       public juce::ChangeBroadcaster,
                       private juce::Timer,
                       private juce::AsyncUpdater
{
public:
    GlimtProcessor();
    ~GlimtProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Glimt"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;   // the longest release, so renders don't cut it off

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Message thread only. background: read the file on the loader thread (for files the user picks)
    bool loadFile (int slot, const juce::File& file, bool detectRoot = true, bool background = false);
    bool isLoading (int slot) const                   { return slots[(size_t) slot].loading; }

    // what the user does to a slot's sound; each can be undone
    bool userLoadSample (int slot, const juce::File& file);   // false: not an audio file Glimt can read
    void userRemoveSample (int slot);
    void applySample (int slot, const juce::File& file, bool freshPick);   // used by undo / redo
    void setSampleUndoable (int slot, const juce::File& file);             // inside a preset load

    // Copy / paste a slot's settings (not its sample, root note or on/off)
    void copySlotSettings (int slot);
    void pasteSlotSettings (int slot);
    bool hasCopiedSlot() const                         { return ! slotClipboard.empty(); }

    // Solo: one slot heard alone (-1 = none). For listening only: not saved, not in presets or undo
    int getSoloSlot() const noexcept                   { return soloSlot.load(); }
    void setSoloSlot (int slot) noexcept               { soloSlot = slot; }
    // tell the host the project changed (samples, the modulation table: not parameters, so it wouldn't know)
    void markDirty()                                   { updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true)); }

    // Lost samples. Projects and presets keep only the path of each sample. When a file is not
    // where it was (another computer, a moved folder), Glimt looks for a file with the same name
    // in the samples folder (set once per computer) and next to the other loaded samples.
    // What it can't find stays "missing": the slot shows the name and you can locate it by hand.
    juce::File getMissingFile (int slot) const          { return slots[(size_t) slot].missingFile; }
    bool locateMissing (int slot, const juce::File& chosen);   // also finds the other missing ones next to it
    void retryMissing();                                       // e.g. after the samples folder changed
    juce::File getSamplesFolder() const;
    void setSamplesFolder (const juce::File&);
    void stepFile (int slot, int delta);
    void detectRoot (int slot);

    juce::File getCurrentFile (int slot) const        { return slots[(size_t) slot].currentFile; }
    glimt::SamplePtr getSample (int slot) const       { return slots[(size_t) slot].uiSample; }
    juce::String getDetectionText (int slot) const    { return slots[(size_t) slot].detectionText; }
    float getPlayPosition (int slot) const noexcept   { return slots[(size_t) slot].engine.getPlayPosition(); }
    glimt::Engine::Shown getShown (int slot) const noexcept { return slots[(size_t) slot].engine.getShown(); }
    bool isSlotPlaying (int slot) const noexcept      { return slots[(size_t) slot].engine.getPlayPosition() >= 0.0f; }

    // the slot shown in the editor; the reference tone follows its tuning
    int getSelectedSlot() const noexcept              { return selectedSlot.load(); }
    void setSelectedSlot (int s)                      { selectedSlot = juce::jlimit (0, numSlots - 1, s); }
    float getUiScale() const noexcept                 { return uiScale; }
    float takeOutputLevel() noexcept                  { return outLevel.exchange (0.0f); }   // RMS, for the VU meter
    void setUiScale (float s)                         { uiScale = juce::jlimit (0.5f, 2.0f, s); }

    static juce::String audioWildcard()               { return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"; }

    // Presets: files in ~/Music/Glimt/Presets, all four slots at once. By default a preset keeps
    // only the sound settings (loaded samples and their root notes stay); with "include sample"
    // it also remembers each slot's sample file and root note.
    static juce::File presetFolder();
    juce::Array<juce::File> getPresets() const;
    bool savePreset (const juce::String& name, bool copySamples = false);
    bool renamePreset (const juce::String& newName);   // the current preset
    bool deletePreset();                                // the current preset, to the Trash
    static juce::String presetFileName (const juce::String& name);
    static juce::File presetFile (const juce::String& name);
    static juce::File presetSamplesFolder (const juce::String& name);
    bool hasPresetFile() const                          { return presetName.isNotEmpty() && presetFile (presetName).existsAsFile(); }
    bool loadPreset (const juce::File& file);
    void stepPreset (int delta);
    void loadInitPreset();
    void clearSlot (int slot, bool notify = true);
    static constexpr const char* initPresetName = "Init";
    juce::String getPresetName() const       { return presetName; }
    bool getPresetIncludesSample() const     { return true; }   // presets always keep the sample paths

    // Modulation: 4 shared LFOs + modwheel -> any continuous parameter of any slot
    struct ModTargetInfo { juce::String id, name; int slot; };     // slot -1 = shared
    struct RowInfo { int row, source, target; float amount; };
    const std::vector<ModTargetInfo>& getModTargets() const       { return modTargets; }
    int modTargetIndex (const juce::String& id) const;
    std::vector<RowInfo> getModRows() const;
    void setTableAndName (const std::vector<RowInfo>& rows, const juce::String& name);   // used by undo / redo
    int addModRow (int source, int target, float amount);          // returns the row or -1 when full
    void setModRow (int row, int source, int target, float amount);
    void removeModRow (int row);
    float getModOffset (int target) const noexcept;                 // current offset (0..1 range units), for drawing
    // Velocity / Key / Random work per note, so only on a slot's own sound parameters
    bool canModulatePerNote (int target) const noexcept;
    float getLfoValue (int lfo) const noexcept                    { return lfoShown[(size_t) lfo].load(); }

    // MIDI learn: the next controller that moves gets this parameter
    void startMidiLearn (const juce::String& paramID);
    void cancelMidiLearn()                                          { learnIndex = -1; }
    bool isLearning (const juce::String& paramID) const;
    int getMidiCC (const juce::String& paramID) const;              // -1 = none
    void forgetMidi (const juce::String& paramID);

    juce::UndoManager undoManager { 30000, 40 };
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void handleAsyncUpdate() override;
    void setParam (const juce::String& id, float realValue);
    glimt::EngineParams readParams (int slot) const noexcept;
    void updateModulation (int start, int len, double bpm, bool locked, double ppqStart, double sr) noexcept;
    void handleMidi (const juce::MidiMessage&, const std::array<glimt::EngineParams, numSlots>&, const std::array<bool, numSlots>&, bool locked);
    int paramIndex (const juce::String& id) const;
    void loadModRows (juce::XmlElement* modXml);
    std::vector<RowInfo> readModRows (const juce::XmlElement* modXml) const;
    void setModTable (const std::vector<RowInfo>& rows);
    void setTableAndNameUndoable (const std::vector<RowInfo>& rows, const juce::String& name);
    void writeModRows (juce::XmlElement& parent) const;
    static juce::String fileKey (int slot) { return slot == 0 ? juce::String ("file") : "file_" + slotName (slot).toLowerCase(); }

    // a parameter as the audio thread reads it: its value plus whatever modulation is on it
    struct PV
    {
        std::atomic<float>* raw = nullptr;
        juce::RangedAudioParameter* param = nullptr;
        int mod = -1;   // index into modTargets, -1 = can't be modulated
    };
    float v (const PV&) const noexcept;
    PV makePV (const juce::String& id) const;

    struct Ptrs
    {
        PV on, pan, keyMode, playMode, scanPos, scanRnd, scanRange, scanRate, scanShape;
        PV grainSize, grainSpray, grainPitch, scanIntro, scanBlend;
        PV start, end, loopOn, loopMode, loopStart, loopEnd, xfade, reverse;
        PV root, rootCents, tune, fine, attack, decay, sustain, release;
        PV filter, cutoff, reso, gain, velAmp, velFilter, fenvAmt, fenvAtt, fenvDec;
        PV drift, driftRate, unison, detune, spread;
    };
    struct LfoPtrs { PV shape, sync, rate, div, retrig, depth; };

    struct Slot
    {
        glimt::Engine engine;
        glimt::SamplePtr uiSample;
        juce::File currentFile, pendingFile, missingFile;
        bool pendingClear = false;
        int loadGeneration = 0;
        bool loading = false;
        juce::String detectionText;
        Ptrs p {};
        std::atomic<float>* keyLo = nullptr, * keyHi = nullptr, * velLo = nullptr, * velHi = nullptr;
    };

    std::array<Slot, numSlots> slots;
    static bool inRange (const Slot&, int note, int velocity) noexcept;
    std::array<float, numSlots> muteGain { 1.0f, 1.0f, 1.0f, 1.0f };   // audio thread: M fades, not clicks
    std::atomic<int> soloSlot { -1 };
    std::array<std::atomic<bool>, numSlots> stopRequest {};            // message thread asks: fade this slot out and stop it
    PV pRef, pRefWave, pRefLevel, pBendRange;

    // modulation (audio thread owns lfos and modOffsets)
    std::vector<ModTargetInfo> modTargets;
    std::vector<PV> modTargetPV;
    std::map<juce::String, int> modIndexByID, paramIndexByID;
    std::vector<float> modOffsets;
    std::unique_ptr<std::atomic<float>[]> uiOffsets;
    std::array<glimt::ModRow, glimt::maxModRows> modRows;
    std::array<LfoPtrs, glimt::numLfos> lfoPtrs;
    std::array<glimt::Lfo, glimt::numLfos> lfos;
    std::array<glimt::LfoSettings, glimt::numLfos> lfoSettings;
    std::array<std::atomic<float>, glimt::numLfos> lfoShown {};
    std::atomic<float> modWheel { 0.0f }, aftertouch { 0.0f };

    // per-note modulation: which EngineParams field each target moves, and its knob -> value table
    struct NoteTarget { float glimt::EngineParams::* field = nullptr; float scale = 1.0f; bool whole = false; std::array<float, glimt::NoteMod::lutSize> lut {}; };
    std::vector<NoteTarget> noteTargets;            // one per mod target (field null = not per note)
    std::array<std::array<glimt::NoteMod, glimt::Engine::maxNoteMods>, numSlots> noteRows {};
    std::array<int, numSlots> numNoteRows {};
    std::vector<float> shownOffsets;                // reserved in prepareToPlay, no allocation while playing

    // MIDI learn
    juce::Array<juce::AudioProcessorParameter*> allParams;
    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learnIndex { -1 };
    std::atomic<bool> midiMapChanged { false };
    std::atomic<int> selectedSlot { 0 };
    float uiScale = 1.0f;
    std::atomic<float> outLevel { 0.0f };

    juce::AudioFormatManager formats;
    static glimt::SamplePtr readSample (juce::AudioFormatManager&, const juce::File&);
    bool canRead (const juce::File&);
    void installSample (int slot, glimt::SamplePtr data, const juce::File& file, bool detect);
    juce::ThreadPool loader { 1 };
    std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);
    std::map<juce::String, float> slotClipboard;   // parameter name without the slot prefix -> 0..1
    std::vector<glimt::SamplePtr> retired;
    juce::String presetName;
    juce::File findByName (const juce::File& lost, const juce::Array<juce::File>& extraFolders) const;
    static juce::File fileFromSavedPath (const juce::String& path);
    // what to save for a slot: its file, or the lost one, so saving doesn't forget it
    juce::File sampleFileFor (int s) const
    {
        const auto& sl = slots[(size_t) s];
        return sl.currentFile.existsAsFile() ? sl.currentFile : sl.missingFile;
    }
    void loadOrMarkMissing (int slot, const juce::File& f);
    std::unique_ptr<juce::PropertiesFile> settings;   // per computer: the samples folder

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlimtProcessor)
};
