/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
VloomAudioProcessor::VloomAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       )
#endif
{
}

VloomAudioProcessor::~VloomAudioProcessor()
{
}

//==============================================================================
const juce::String VloomAudioProcessor::getName() const
{
   #ifdef JucePlugin_Name
    return JucePlugin_Name;
   #else
    return "VLOOM";
   #endif
}

bool VloomAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool VloomAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool VloomAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double VloomAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int VloomAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int VloomAudioProcessor::getCurrentProgram()
{
    return 0;
}

void VloomAudioProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String VloomAudioProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    return {};
}

void VloomAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

//==============================================================================
void VloomAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (sampleRate, samplesPerBlock);
    reset();
}

void VloomAudioProcessor::releaseResources()
{
    reset();
}

void VloomAudioProcessor::reset()
{
    midiFifo.reset();
    QueuedMidiEvent event;
    event.type = QueuedMidiEvent::Type::allNotesOff;
    pushMidiEvent (event);
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool VloomAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void VloomAudioProcessor::pushMidiEvent (const QueuedMidiEvent& event) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    midiFifo.prepareToWrite (1, start1, size1, start2, size2);

    if (size1 > 0)
        midiFifoBuffer[static_cast<size_t> (start1)] = event;
    else if (size2 > 0)
        midiFifoBuffer[static_cast<size_t> (start2)] = event;

    midiFifo.finishedWrite (size1 + size2);
}

void VloomAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    buffer.clear();

    for (const auto metadata : midiMessages)
    {
        const auto message = metadata.getMessage();
        const int sampleOffset = metadata.samplePosition;

        QueuedMidiEvent event;
        event.sampleOffset = sampleOffset;
        event.channel = static_cast<uint8_t> (juce::jlimit (1, 16, message.getChannel()));

        if (message.isNoteOn())
        {
            event.type = QueuedMidiEvent::Type::noteOn;
            event.noteOrController = static_cast<uint8_t> (message.getNoteNumber());
            event.value = static_cast<uint8_t> (message.getVelocity());
            pushMidiEvent (event);
        }
        else if (message.isNoteOff())
        {
            event.type = QueuedMidiEvent::Type::noteOff;
            event.noteOrController = static_cast<uint8_t> (message.getNoteNumber());
            event.value = static_cast<uint8_t> (message.getVelocity());
            pushMidiEvent (event);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            event.type = QueuedMidiEvent::Type::allNotesOff;
            pushMidiEvent (event);
        }
        else if (message.isController())
        {
            const int ctrlNum = message.getControllerNumber();
            if (ctrlNum == 120 || ctrlNum == 121 || ctrlNum == 123)
            {
                event.type = QueuedMidiEvent::Type::allNotesOff;
                pushMidiEvent (event);
            }
            else
            {
                event.type = QueuedMidiEvent::Type::controlChange;
                event.noteOrController = static_cast<uint8_t> (ctrlNum);
                event.value = static_cast<uint8_t> (message.getControllerValue());
                pushMidiEvent (event);
            }
        }
        else if (message.isPitchWheel())
        {
            event.type = QueuedMidiEvent::Type::pitchWheel;
            const int pitchValue = message.getPitchWheelValue(); // 0..16383, センター8192
            event.noteOrController = static_cast<uint8_t> (pitchValue & 0x7F);        // LSB 7bit
            event.value = static_cast<uint8_t> ((pitchValue >> 7) & 0x7F);            // MSB 7bit
            pushMidiEvent (event);
        }
    }
}

//==============================================================================
bool VloomAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* VloomAudioProcessor::createEditor()
{
    return new VloomAudioProcessorEditor (*this);
}

//==============================================================================
int VloomAudioProcessor::getMaxHistorySize() const noexcept
{
    const int val = static_cast<int> (settingsState.getProperty ("maxHistorySize", defaultMaxHistorySize));
    return juce::jlimit (2, 16, val);
}

void VloomAudioProcessor::setMaxHistorySize (int size)
{
    const int clamped = juce::jlimit (2, 16, size);
    settingsState.setProperty ("maxHistorySize", clamped, nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

double VloomAudioProcessor::getQuantizeWindowMs() const noexcept
{
    const double val = static_cast<double> (settingsState.getProperty ("quantizeWindowMs", defaultQuantizeWindowMs));
    return juce::jlimit (15.0, 200.0, val);
}

void VloomAudioProcessor::setQuantizeWindowMs (double ms)
{
    const double clamped = juce::jlimit (15.0, 200.0, ms);
    settingsState.setProperty ("quantizeWindowMs", clamped, nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

double VloomAudioProcessor::getArpeggioThresholdMs() const noexcept
{
    const double val = static_cast<double> (settingsState.getProperty ("arpeggioThresholdMs", defaultArpeggioThresholdMs));
    return juce::jlimit (100.0, 1200.0, val);
}

void VloomAudioProcessor::setArpeggioThresholdMs (double ms)
{
    const double clamped = juce::jlimit (100.0, 1200.0, ms);
    settingsState.setProperty ("arpeggioThresholdMs", clamped, nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

const std::array<VloomAudioProcessor::DisplayPreset, 4>& VloomAudioProcessor::getDisplayPresets() noexcept
{
    // 将来的に自動露出 (#98) 等のフィールドを追加可能（タイミング系は独立管理）
    static const std::array<DisplayPreset, 4> presets {{
        { "standard", "Standard", defaultThemeId, defaultMaxHistorySize, defaultLayoutMode, defaultShowIntervalSurfaces, defaultShowVoiceLeading, defaultShowPastChords, defaultShowGuides, defaultShowNoteNames, defaultShowGuideDots },
        { "silk",     "Silk",     static_cast<int> (Theme::ThemeId::MidnightBlue),      6,  0, true,  true,  false, false, true,  false },
        { "analysis", "Analysis", static_cast<int> (Theme::ThemeId::DarkSlate),         12, 0, false, true,  true,  true,  true,  true  },
        { "minimal",  "Minimal",  static_cast<int> (Theme::ThemeId::ClassicMonochrome), 4,  0, false, false, false, true,  true,  false }
    }};
    return presets;
}

const VloomAudioProcessor::DisplayPreset* VloomAudioProcessor::findPresetById (const juce::String& presetId) noexcept
{
    for (const auto& preset : getDisplayPresets())
    {
        if (presetId == preset.id)
            return &preset;
    }
    return nullptr;
}

juce::String VloomAudioProcessor::detectMatchingPresetId() const
{
    const int  themeId      = getThemeId();
    const int  historySize  = getMaxHistorySize();
    const int  layoutMode   = getLayoutMode();
    const bool surfaces     = getShowIntervalSurfaces();
    const bool voiceLeading = getShowVoiceLeading();
    const bool pastChords   = getShowPastChords();
    const bool guides       = getShowGuides();
    const bool noteNames    = getShowNoteNames();
    const bool guideDots    = getShowGuideDots();

    for (const auto& preset : getDisplayPresets())
    {
        if (preset.themeId == themeId
            && preset.maxHistorySize == historySize
            && preset.layoutMode == layoutMode
            && preset.showIntervalSurfaces == surfaces
            && preset.showVoiceLeading == voiceLeading
            && preset.showPastChords == pastChords
            && preset.showGuides == guides
            && preset.showNoteNames == noteNames
            && preset.showGuideDots == guideDots)
        {
            return juce::String (preset.id);
        }
    }

    return juce::String (customPresetId);
}

juce::String VloomAudioProcessor::getPresetId() const
{
    if (settingsState.hasProperty ("presetId"))
    {
        const juce::String stored = settingsState.getProperty ("presetId").toString();
        if (stored == customPresetId || findPresetById (stored) != nullptr)
            return stored;
    }

    return detectMatchingPresetId();
}

void VloomAudioProcessor::applyPreset (const juce::String& presetId)
{
    const auto* preset = findPresetById (presetId);
    if (preset == nullptr)
        return;

    // タイミング系スライダー (Quantize / Arpeggio) は維持し、視覚・表示系設定のみ一括適用する
    settingsState.setProperty ("themeId", preset->themeId, nullptr);
    settingsState.setProperty ("maxHistorySize", preset->maxHistorySize, nullptr);
    settingsState.setProperty ("layoutMode", preset->layoutMode, nullptr);
    settingsState.setProperty ("showIntervalSurfaces", preset->showIntervalSurfaces, nullptr);
    settingsState.setProperty ("showVoiceLeading", preset->showVoiceLeading, nullptr);
    settingsState.setProperty ("showPastChords", preset->showPastChords, nullptr);
    settingsState.setProperty ("showGuides", preset->showGuides, nullptr);
    settingsState.setProperty ("showNoteNames", preset->showNoteNames, nullptr);
    settingsState.setProperty ("showGuideDots", preset->showGuideDots, nullptr);
    settingsState.setProperty ("presetId", juce::String (preset->id), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

int VloomAudioProcessor::getLayoutMode() const noexcept
{
    const int val = static_cast<int> (settingsState.getProperty ("layoutMode", defaultLayoutMode));
    return juce::jlimit (0, 1, val);
}

void VloomAudioProcessor::setLayoutMode (int mode)
{
    const int clamped = juce::jlimit (0, 1, mode);
    settingsState.setProperty ("layoutMode", clamped, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowIntervalSurfaces() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showIntervalSurfaces", defaultShowIntervalSurfaces));
}

void VloomAudioProcessor::setShowIntervalSurfaces (bool show)
{
    settingsState.setProperty ("showIntervalSurfaces", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowVoiceLeading() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showVoiceLeading", defaultShowVoiceLeading));
}

void VloomAudioProcessor::setShowVoiceLeading (bool show)
{
    settingsState.setProperty ("showVoiceLeading", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowPastChords() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showPastChords", defaultShowPastChords));
}

void VloomAudioProcessor::setShowPastChords (bool show)
{
    settingsState.setProperty ("showPastChords", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowGuides() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showGuides", defaultShowGuides));
}

void VloomAudioProcessor::setShowGuides (bool show)
{
    settingsState.setProperty ("showGuides", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowNoteNames() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showNoteNames", defaultShowNoteNames));
}

void VloomAudioProcessor::setShowNoteNames (bool show)
{
    settingsState.setProperty ("showNoteNames", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

bool VloomAudioProcessor::getShowGuideDots() const noexcept
{
    return static_cast<bool> (settingsState.getProperty ("showGuideDots", defaultShowGuideDots));
}

void VloomAudioProcessor::setShowGuideDots (bool show)
{
    settingsState.setProperty ("showGuideDots", show, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

int VloomAudioProcessor::getThemeId() const noexcept
{
    const int val = static_cast<int> (settingsState.getProperty ("themeId", defaultThemeId));
    return Theme::clampThemeId (val);
}

void VloomAudioProcessor::setThemeId (int id)
{
    const int clamped = Theme::clampThemeId (id);
    settingsState.setProperty ("themeId", clamped, nullptr);
    settingsState.setProperty ("presetId", detectMatchingPresetId(), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

void VloomAudioProcessor::resetSettingsToDefaults()
{
    settingsState.setProperty ("maxHistorySize", defaultMaxHistorySize, nullptr);
    settingsState.setProperty ("quantizeWindowMs", defaultQuantizeWindowMs, nullptr);
    settingsState.setProperty ("arpeggioThresholdMs", defaultArpeggioThresholdMs, nullptr);
    settingsState.setProperty ("layoutMode", defaultLayoutMode, nullptr);
    settingsState.setProperty ("showIntervalSurfaces", defaultShowIntervalSurfaces, nullptr);
    settingsState.setProperty ("showVoiceLeading", defaultShowVoiceLeading, nullptr);
    settingsState.setProperty ("showPastChords", defaultShowPastChords, nullptr);
    settingsState.setProperty ("showGuides", defaultShowGuides, nullptr);
    settingsState.setProperty ("showNoteNames", defaultShowNoteNames, nullptr);
    settingsState.setProperty ("showGuideDots", defaultShowGuideDots, nullptr);
    settingsState.setProperty ("themeId", defaultThemeId, nullptr);
    settingsState.setProperty ("presetId", juce::String (defaultPresetId), nullptr);
    settingsRevision.fetch_add (1, std::memory_order_relaxed);
}

//==============================================================================
void VloomAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = settingsState.createXml())
        copyXmlToBinary (*xml, destData);
}

void VloomAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        // 旧 DAW セッション互換のため旧タグも受け付ける
        if (xml->hasTagName (settingsState.getType())
            || xml->hasTagName ("HarmonyVisualizerSettings"))
        {
            auto restored = juce::ValueTree::fromXml (*xml);
            if (restored.isValid())
            {
                setMaxHistorySize (static_cast<int> (restored.getProperty ("maxHistorySize", defaultMaxHistorySize)));
                setQuantizeWindowMs (static_cast<double> (restored.getProperty ("quantizeWindowMs", defaultQuantizeWindowMs)));
                setArpeggioThresholdMs (static_cast<double> (restored.getProperty ("arpeggioThresholdMs", defaultArpeggioThresholdMs)));
                setLayoutMode (static_cast<int> (restored.getProperty ("layoutMode", defaultLayoutMode)));
                setShowIntervalSurfaces (static_cast<bool> (restored.getProperty ("showIntervalSurfaces", defaultShowIntervalSurfaces)));
                setShowVoiceLeading (static_cast<bool> (restored.getProperty ("showVoiceLeading", defaultShowVoiceLeading)));
                setShowPastChords (static_cast<bool> (restored.getProperty ("showPastChords", defaultShowPastChords)));
                setShowGuides (static_cast<bool> (restored.getProperty ("showGuides", defaultShowGuides)));
                setShowNoteNames (static_cast<bool> (restored.getProperty ("showNoteNames", defaultShowNoteNames)));
                setShowGuideDots (static_cast<bool> (restored.getProperty ("showGuideDots", defaultShowGuideDots)));
                setThemeId (static_cast<int> (restored.getProperty ("themeId", defaultThemeId)));

                // presetId が有効で現在のレイヤー構成と整合する場合のみ復元し、旧セッション等で未保存・不整合なら自動判定する
                const juce::String matchedPresetId = detectMatchingPresetId();
                const juce::String restoredPresetId = restored.hasProperty ("presetId")
                    ? restored.getProperty ("presetId").toString()
                    : juce::String();
                if (restoredPresetId == customPresetId || restoredPresetId == matchedPresetId)
                    settingsState.setProperty ("presetId", restoredPresetId, nullptr);
                else
                    settingsState.setProperty ("presetId", matchedPresetId, nullptr);
            }
        }
    }
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VloomAudioProcessor();
}
