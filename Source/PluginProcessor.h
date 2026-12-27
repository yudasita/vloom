/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include <array>
#include <atomic>

//==============================================================================
/**
    リアルタイムスレッドとUIスレッド間で受け渡す固定長MIDIイベント構造体
*/
struct QueuedMidiEvent
{
    enum class Type : uint8_t
    {
        other = 0,
        noteOn = 1,
        noteOff = 2,
        controlChange = 3,
        allNotesOff = 4,
        pitchWheel = 5,
        clearDisplay = 6
    };

    Type type { Type::other };
    uint8_t channel { 1 };
    uint8_t noteOrController { 0 }; // ノート番号、またはCC番号（pitchWheel時はLSB 7bit）
    uint8_t value { 0 };            // ベロシティ、またはCC値（pitchWheel時はMSB 7bit）
    int sampleOffset { 0 };         // バッファ内サンプル位置
};

//==============================================================================
/**
*/
class VloomAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    VloomAudioProcessor();
    ~VloomAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // 設定パネル（ValueTree状態管理）API
    static constexpr int defaultMaxHistorySize = 8;
    static constexpr double defaultQuantizeWindowMs = 60.0;
    static constexpr double defaultArpeggioThresholdMs = 450.0;
    static constexpr int defaultLayoutMode = 0; // 0 = 五度圏 (CircleOfFifths), 1 = 半音環 (Chromatic)

    static constexpr bool defaultShowIntervalSurfaces = true;
    static constexpr bool defaultShowVoiceLeading = true;
    static constexpr bool defaultShowPastChords = true;
    static constexpr bool defaultShowGuides = true;
    static constexpr bool defaultShowNoteNames = true;
    static constexpr bool defaultShowGuideDots = true;

    static constexpr int defaultThemeId = static_cast<int> (Theme::ThemeId::DarkSlate);

    enum class ClearMidiTriggerMode : int
    {
        Off = 0,
        ControlChange = 1,
        Keyswitch = 2
    };

    static constexpr int defaultClearMidiTriggerMode = static_cast<int> (ClearMidiTriggerMode::Off);
    static constexpr int defaultClearMidiTriggerNumber = 36; // C1 (middle C = C3)

    static int clampClearMidiTriggerMode (int raw) noexcept { return juce::jlimit (0, 2, raw); }
    static int clampClearMidiTriggerNumber (int raw) noexcept { return juce::jlimit (0, 127, raw); }

    // 表示プリセット定義（カラーテーマおよびタイミング系スライダーはプリセットから独立管理）
    // 将来的に自動露出 (#98) 等をこの構造体と applyPreset() に追加する
    struct DisplayPreset
    {
        const char* id;
        const char* displayName;
        int maxHistorySize;
        int layoutMode;
        bool showIntervalSurfaces;
        bool showVoiceLeading;
        bool showPastChords;
        bool showGuides;
        bool showNoteNames;
        bool showGuideDots;
    };

    static constexpr const char* defaultPresetId = "standard";
    static constexpr const char* customPresetId  = "custom";

    static const std::array<DisplayPreset, 4>& getDisplayPresets() noexcept;
    static const DisplayPreset* findPresetById (const juce::String& presetId) noexcept;

    juce::String getPresetId() const;
    juce::String detectMatchingPresetId() const;
    void applyPreset (const juce::String& presetId);

    int getMaxHistorySize() const noexcept;
    void setMaxHistorySize (int size);

    double getQuantizeWindowMs() const noexcept;
    void setQuantizeWindowMs (double ms);

    double getArpeggioThresholdMs() const noexcept;
    void setArpeggioThresholdMs (double ms);

    int getLayoutMode() const noexcept;
    void setLayoutMode (int mode);

    bool getShowIntervalSurfaces() const noexcept;
    void setShowIntervalSurfaces (bool show);

    bool getShowVoiceLeading() const noexcept;
    void setShowVoiceLeading (bool show);

    bool getShowPastChords() const noexcept;
    void setShowPastChords (bool show);

    bool getShowGuides() const noexcept;
    void setShowGuides (bool show);

    bool getShowNoteNames() const noexcept;
    void setShowNoteNames (bool show);

    bool getShowGuideDots() const noexcept;
    void setShowGuideDots (bool show);

    int getThemeId() const noexcept;
    void setThemeId (int id);

    int getClearMidiTriggerMode() const noexcept;
    void setClearMidiTriggerMode (int mode);

    int getClearMidiTriggerNumber() const noexcept;
    void setClearMidiTriggerNumber (int number);

    uint32_t getClearTriggerCount() const noexcept { return clearTriggerCount.load (std::memory_order_acquire); }

    void resetSettingsToDefaults();

    juce::ValueTree& getSettingsState() noexcept { return settingsState; }
    const juce::ValueTree& getSettingsState() const noexcept { return settingsState; }
    uint32_t getSettingsRevision() const noexcept { return settingsRevision.load (std::memory_order_relaxed); }

    //==============================================================================
    /** UIスレッドなどの単一コンシューマスレッドから未読のMIDIイベントを取り出す */
    template <typename Handler>
    void popMidiEvents (Handler&& handler)
    {
        const int numReady = midiFifo.getNumReady();
        if (numReady <= 0)
            return;

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        midiFifo.prepareToRead (numReady, start1, size1, start2, size2);

        for (int i = 0; i < size1; ++i)
            handler (midiFifoBuffer[static_cast<size_t> (start1 + i)]);

        for (int i = 0; i < size2; ++i)
            handler (midiFifoBuffer[static_cast<size_t> (start2 + i)]);

        midiFifo.finishedRead (size1 + size2);
    }

private:
    //==============================================================================
    static constexpr int midiFifoCapacity = 2048;
    std::array<QueuedMidiEvent, midiFifoCapacity> midiFifoBuffer {};
    juce::AbstractFifo midiFifo { midiFifoCapacity };

    juce::ValueTree settingsState { "VloomSettings" };
    std::atomic<uint32_t> settingsRevision { 1 };

    // processBlock からロックフリーで参照するクリア用 MIDI トリガー設定・状態
    std::atomic<int> clearMidiTriggerModeAtomic { defaultClearMidiTriggerMode };
    std::atomic<int> clearMidiTriggerNumberAtomic { defaultClearMidiTriggerNumber };
    std::atomic<uint32_t> clearTriggerConfigRevision { 0 };
    std::atomic<uint32_t> clearTriggerCount { 0 };
    std::atomic<bool> resetClearTrackingRequested { false };

    // オーディオスレッド専用状態（processBlock 内でのみ更新）
    uint32_t lastObservedClearConfigRevision { 0 };
    bool clearCcWasHigh { false };
    std::array<uint64_t, 2> heldKeyswitchNotes {};

    bool pushMidiEvent (const QueuedMidiEvent& event) noexcept;
    void emitClearTrigger (int sampleOffset) noexcept;
    bool isKeyswitchNoteHeld (int noteNumber) const noexcept;
    void setKeyswitchNoteHeld (int noteNumber, bool isHeld) noexcept;
    void clearHeldKeyswitchNotes() noexcept;
    void setSettingProperty (const juce::Identifier& key, const juce::var& value);
    void setVisualSettingProperty (const juce::Identifier& key, const juce::var& value);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VloomAudioProcessor)
};
