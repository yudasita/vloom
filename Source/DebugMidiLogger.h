/*
  ==============================================================================

    DebugMidiLogger.h
    VLOOM - デバッグビルド限定の MIDI 入力＆コード判定履歴ロガー

    UI / メッセージスレッド上（timerCallback および ChordBoundaryDetector 内）でのみ
    呼び出すこと。オーディオスレッド（processBlock）からの直接呼び出しは禁止。

  ==============================================================================
*/

#pragma once

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)

#include <JuceHeader.h>
#include "AppVersion.h"
#include "PluginProcessor.h"
#include "ChordEvent.h"
#include <array>
#include <vector>
#include <set>
#include <cmath>
#include <cstdint>

class DebugMidiLogger
{
public:
    static constexpr size_t kMaxEntries = 2000;

    enum class Category : uint8_t
    {
        Midi = 0,
        Pedal,
        Decision,
        NewChord,
        UpdateChord,
        State
    };

    struct Entry
    {
        double relativeMs { 0.0 };
        int sampleOffset { -1 };
        Category category { Category::Midi };
        juce::String message;
    };

    DebugMidiLogger() = default;

    void logMidiEvent (const QueuedMidiEvent& event, double currentTimeMs)
    {
        appendEntry (Category::Midi, currentTimeMs, event.sampleOffset, formatMidiEvent (event));
    }

    void logDecision (Category category, double currentTimeMs, const juce::String& message)
    {
        appendEntry (category, currentTimeMs, -1, message);
    }

    void logChordOutput (Category category,
                         double currentTimeMs,
                         const std::vector<int>& notes,
                         float stability,
                         const juce::String& reason)
    {
        juce::String msg;
        msg << (category == Category::NewChord ? "onNewChord " : "onUpdateChord ")
            << formatChordSummary (notes, stability);
        if (reason.isNotEmpty())
            msg << " | reason=" << reason;
        appendEntry (category, currentTimeMs, -1, msg);
    }

    void clear (double currentTimeMs = -1.0)
    {
        writeIndex = 0;
        entryCount = 0;
        totalLogged = 0;
        droppedCount = 0;
        startTimeMs = currentTimeMs;
        ++revision;
    }

    size_t getEntryCount() const noexcept { return entryCount; }
    uint64_t getTotalLogged() const noexcept { return totalLogged; }
    uint64_t getDroppedCount() const noexcept { return droppedCount; }
    uint64_t getRevision() const noexcept { return revision; }

    void setConsoleOutputEnabled (bool shouldEnable) noexcept { consoleOutputEnabled = shouldEnable; }
    bool isConsoleOutputEnabled() const noexcept { return consoleOutputEnabled; }

    juce::String exportAsText() const
    {
        juce::String out;
        out.preallocateBytes (std::max<size_t> (256, entryCount * 110 + 256));

        out << "# VLOOM Debug MIDI & Chord Detection Log\n";
        out << "# Version: " << juce::String (VloomVersion::kDisplayVersion)
            << " | Build: Debug (" << juce::String (__DATE__) << ")\n";
        out << "# Exported: " << juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") << "\n";
        out << "# Entries: " << juce::String (static_cast<int> (entryCount))
            << " / " << juce::String (static_cast<int> (kMaxEntries))
            << " (total=" << juce::String (static_cast<juce::int64> (totalLogged))
            << ", dropped=" << juce::String (static_cast<juce::int64> (droppedCount)) << ")\n";
        out << "# ----------------------------------------------------------------\n";

        if (entryCount == 0)
        {
            out << "(no entries recorded)\n";
            return out;
        }

        const size_t oldestIndex = (entryCount == kMaxEntries) ? writeIndex : 0;
        for (size_t i = 0; i < entryCount; ++i)
        {
            const auto& entry = entries[(oldestIndex + i) % kMaxEntries];
            out << formatEntryLine (entry) << "\n";
        }

        return out;
    }

    static juce::String formatNote (int midiNote)
    {
        static constexpr std::array<const char*, 12> noteNames {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };

        if (midiNote < 0 || midiNote > 127)
            return juce::String (midiNote);

        const int pc = ChordEvent::normalizePitchClass (midiNote);
        const int octave = (midiNote / 12) - 1;
        return juce::String (midiNote) + " (" + noteNames[static_cast<size_t> (pc)] + juce::String (octave) + ")";
    }

    static juce::String formatNoteList (const std::vector<int>& notes)
    {
        juce::String s = "[";
        for (size_t i = 0; i < notes.size(); ++i)
        {
            if (i > 0)
                s << ", ";
            s << formatNote (notes[i]);
        }
        s << "]";
        return s;
    }

    static juce::String formatNoteSet (const std::set<int>& notes)
    {
        juce::String s = "[";
        bool first = true;
        for (int n : notes)
        {
            if (! first)
                s << ", ";
            first = false;
            s << formatNote (n);
        }
        s << "]";
        return s;
    }

    static juce::String formatChordSummary (const std::vector<int>& notes, float stability)
    {
        const ChordEvent chord = ChordEvent::fromMidiNotes (notes);
        juce::String s;
        s << "notes=" << formatNoteList (notes);
        if (chord.bassNote >= 0)
            s << " bass=" << formatNote (chord.bassNote);
        s << " stab=" << juce::String (stability, 1);

        if (! chord.tritonePairs.empty())
        {
            static constexpr std::array<const char*, 12> circleNames {
                "C", "G", "D", "A", "E", "B", "Gb", "Db", "Ab", "Eb", "Bb", "F"
            };
            s << " tritone=[";
            for (size_t i = 0; i < chord.tritonePairs.size(); ++i)
            {
                if (i > 0)
                    s << ", ";
                const auto& pair = chord.tritonePairs[i];
                const int a = juce::jlimit (0, 11, pair.first);
                const int b = juce::jlimit (0, 11, pair.second);
                s << circleNames[static_cast<size_t> (a)] << "-" << circleNames[static_cast<size_t> (b)];
            }
            s << "]";
        }
        else
        {
            s << " tritone=none";
        }

        return s;
    }

    static juce::String formatMidiEvent (const QueuedMidiEvent& event)
    {
        const int ch = static_cast<int> (event.channel);
        const int d1 = static_cast<int> (event.noteOrController);
        const int d2 = static_cast<int> (event.value);

        switch (event.type)
        {
            case QueuedMidiEvent::Type::noteOn:
                if (d2 > 0)
                    return "NoteOn  ch=" + juce::String (ch)
                         + " note=" + formatNote (d1)
                         + " vel=" + juce::String (d2);
                return "NoteOn0 ch=" + juce::String (ch)
                     + " note=" + formatNote (d1)
                     + " vel=0 (as NoteOff)";

            case QueuedMidiEvent::Type::noteOff:
                return "NoteOff ch=" + juce::String (ch)
                     + " note=" + formatNote (d1)
                     + " vel=" + juce::String (d2);

            case QueuedMidiEvent::Type::controlChange:
            {
                juce::String ccDesc = juce::String (d1);
                if (d1 == 64)
                    ccDesc << " (Damper " << (d2 >= 64 ? "ON" : "OFF") << ")";
                else if (d1 == 120)
                    ccDesc << " (AllSoundOff)";
                else if (d1 == 121)
                    ccDesc << " (ResetAllCtrl)";
                else if (d1 == 123)
                    ccDesc << " (AllNotesOff)";

                return "CC      ch=" + juce::String (ch)
                     + " cc=" + ccDesc
                     + " val=" + juce::String (d2);
            }

            case QueuedMidiEvent::Type::pitchWheel:
            {
                const int pitchValue = (d2 << 7) | d1;
                return "PitchWh ch=" + juce::String (ch)
                     + " val=" + juce::String (pitchValue)
                     + " (lsb=" + juce::String (d1)
                     + " msb=" + juce::String (d2) + ")";
            }

            case QueuedMidiEvent::Type::allNotesOff:
                return "AllOff  ch=" + juce::String (ch)
                     + (d1 > 0 ? (" src=CC" + juce::String (d1)) : juce::String());

            case QueuedMidiEvent::Type::clearDisplay:
                return "Clear   ch=" + juce::String (ch)
                     + " d1=" + juce::String (d1)
                     + " d2=" + juce::String (d2);

            case QueuedMidiEvent::Type::other:
            default:
                return "Other   ch=" + juce::String (ch)
                     + " d1=" + juce::String (d1)
                     + " d2=" + juce::String (d2);
        }
    }

private:
    static const char* categoryToString (Category category) noexcept
    {
        switch (category)
        {
            case Category::Midi:        return "MIDI    ";
            case Category::Pedal:       return "PEDAL   ";
            case Category::Decision:    return "DECISION";
            case Category::NewChord:    return "NEW     ";
            case Category::UpdateChord: return "UPDATE  ";
            case Category::State:       return "STATE   ";
        }

        return "OTHER   ";
    }

    static juce::String formatEntryLine (const Entry& entry)
    {
        const juce::String timeStr = juce::String (entry.relativeMs, 1).paddedLeft (' ', 9);
        const juce::String offStr = (entry.sampleOffset >= 0)
            ? juce::String (entry.sampleOffset).paddedLeft (' ', 4)
            : juce::String ("  --");

        return "[" + timeStr + " ms] [off=" + offStr + "] [" + categoryToString (entry.category) + "] " + entry.message;
    }

    void appendEntry (Category category, double currentTimeMs, int sampleOffset, const juce::String& message)
    {
        if (startTimeMs < 0.0)
            startTimeMs = currentTimeMs;

        const double relativeMs = std::max (0.0, currentTimeMs - startTimeMs);

        Entry& slot = entries[writeIndex];
        slot.relativeMs = relativeMs;
        slot.sampleOffset = sampleOffset;
        slot.category = category;
        slot.message = message;

        writeIndex = (writeIndex + 1) % kMaxEntries;
        if (entryCount < kMaxEntries)
            ++entryCount;
        else
            ++droppedCount;

        ++totalLogged;
        ++revision;

        if (consoleOutputEnabled)
        {
            DBG (formatEntryLine (slot));
        }
    }

    std::array<Entry, kMaxEntries> entries {};
    size_t writeIndex { 0 };
    size_t entryCount { 0 };
    uint64_t totalLogged { 0 };
    uint64_t droppedCount { 0 };
    uint64_t revision { 0 };
    double startTimeMs { -1.0 };
    bool consoleOutputEnabled { false };
};

#endif // JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
