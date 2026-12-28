/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>

//==============================================================================
VloomAudioProcessorEditor::VloomAudioProcessorEditor (VloomAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (400, 400);
    setLookAndFeel (&themeLookAndFeel);

    // 新コード確定時の履歴キュー追加コールバック
    chordDetector.setNewChordCallback ([this] (const std::vector<int>& notes)
    {
        ChordEvent newChord = ChordEvent::fromMidiNotes (notes);
        chordHistory.pushChord (std::move (newChord));
        latestTransitionGrowth = 0.0f;
        chordAttackImpulse = 1.0f;
    });

    // 後踏みペダリング（シンコペーション・ペダル）による残響音パージ時の最新コード更新コールバック
    chordDetector.setUpdateChordCallback ([this] (const std::vector<int>& notes)
    {
        chordHistory.updateLatestChord (ChordEvent::fromMidiNotes (notes));
        // アルペジオ追加等の更新時は過剰な明滅を避けるため控えめに持ち上げる
        chordAttackImpulse = std::max (chordAttackImpulse, 0.55f);
    });

    // カラーテーマ選択（JUCE ComboBox の ID は 1 始まりのため +1 して管理）
    for (int i = 0; i < Theme::themeCount; ++i)
        themeComboBox.addItem (Theme::getThemeName (static_cast<Theme::ThemeId> (i)), i + 1);
    themeComboBox.onChange = [this]()
    {
        const int selectedIdx = Theme::clampThemeId (themeComboBox.getSelectedId() - 1);
        audioProcessor.setThemeId (selectedIdx);
        applyTheme (static_cast<Theme::ThemeId> (selectedIdx));
        updateResetButtonVisibilities();
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    };
    settingsContent.addAndMakeVisible (themeComboBox);

    auto configureSlider = [this] (juce::Slider& slider,
                                   double minVal,
                                   double maxVal,
                                   double stepVal,
                                   const juce::String& suffix)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setRange (minVal, maxVal, stepVal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 22);
        slider.setTextValueSuffix (suffix);
        settingsContent.addAndMakeVisible (slider);
    };

    configureSlider (historySizeSlider, 2.0, 16.0, 1.0, " chords");
    historySizeSlider.onValueChange = [this]()
    {
        const int newSize = static_cast<int> (std::round (historySizeSlider.getValue()));
        audioProcessor.setMaxHistorySize (newSize);
        chordHistory.setMaxHistorySize (static_cast<size_t> (newSize));
        updatePresetSelectionUI();
        updateResetButtonVisibilities();
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    };

    configureSlider (quantizeWindowSlider, 15.0, 200.0, 5.0, " ms");
    quantizeWindowSlider.onValueChange = [this]()
    {
        const double newMs = quantizeWindowSlider.getValue();
        audioProcessor.setQuantizeWindowMs (newMs);
        chordDetector.setQuantizeWindowMs (newMs);
        updateResetButtonVisibilities();
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    };

    configureSlider (arpeggioThresholdSlider, 100.0, 1200.0, 25.0, " ms");
    arpeggioThresholdSlider.onValueChange = [this]()
    {
        const double newMs = arpeggioThresholdSlider.getValue();
        audioProcessor.setArpeggioThresholdMs (newMs);
        chordDetector.setArpeggioThresholdMs (newMs);
        updateResetButtonVisibilities();
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    };

    layoutModeComboBox.addItem ("Circle of Fifths", 1);
    layoutModeComboBox.addItem ("Chromatic Circle", 2);
    layoutModeComboBox.onChange = [this]()
    {
        const int selectedId = layoutModeComboBox.getSelectedId();
        if (selectedId <= 0)
            return;

        const int mode = juce::jlimit (0, 1, selectedId - 1);
        audioProcessor.setLayoutMode (mode);
        projection.setLayoutMode (static_cast<PerspectiveProjection::LayoutMode> (mode));
        updatePresetSelectionUI();
        updateResetButtonVisibilities();
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
        repaint();
    };
    settingsContent.addAndMakeVisible (layoutModeComboBox);

    auto configureToggle = [this] (juce::ToggleButton& toggle, auto setter)
    {
        toggle.onClick = [this, &toggle, setter]()
        {
            (audioProcessor.*setter) (toggle.getToggleState());
            updatePresetSelectionUI();
            updateResetButtonVisibilities();
            lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
            repaint();
        };
        settingsContent.addAndMakeVisible (toggle);
    };

    configureToggle (showIntervalSurfacesToggle, &VloomAudioProcessor::setShowIntervalSurfaces);
    configureToggle (showVoiceLeadingToggle, &VloomAudioProcessor::setShowVoiceLeading);
    configureToggle (showPastChordsToggle, &VloomAudioProcessor::setShowPastChords);
    configureToggle (showGuidesToggle, &VloomAudioProcessor::setShowGuides);
    configureToggle (showNoteNamesToggle, &VloomAudioProcessor::setShowNoteNames);
    configureToggle (autoExposureToggle, &VloomAudioProcessor::setEnableAutoExposure);

    // 表示クリア用 MIDI CC トリガー設定（1行構成・空欄で無効 / 0〜127で有効）
    clearTriggerNumberEditor.setMultiLine (false);
    clearTriggerNumberEditor.setReturnKeyStartsNewLine (false);
    clearTriggerNumberEditor.setInputRestrictions (3, "0123456789");
    clearTriggerNumberEditor.setSelectAllWhenFocused (true);
    clearTriggerNumberEditor.setJustification (juce::Justification::centred);
    clearTriggerNumberEditor.setFont (juce::FontOptions (12.0f));
    clearTriggerNumberEditor.onTextChange = [this]()
    {
        const auto text = clearTriggerNumberEditor.getText().trim();
        const int targetNum = text.isEmpty()
            ? -1
            : VloomAudioProcessor::clampClearMidiTriggerNumber (text.getIntValue());
        audioProcessor.setClearMidiTriggerNumber (targetNum);
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
        updateResetButtonVisibilities();
    };
    auto commitClearCcNumber = [this]()
    {
        const auto text = clearTriggerNumberEditor.getText().trim();
        const int targetNum = text.isEmpty()
            ? -1
            : VloomAudioProcessor::clampClearMidiTriggerNumber (text.getIntValue());
        audioProcessor.setClearMidiTriggerNumber (targetNum);
        clearTriggerNumberEditor.setText (targetNum >= 0 ? juce::String (targetNum) : juce::String(), juce::dontSendNotification);
        lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    };
    clearTriggerNumberEditor.onReturnKey = [this, commitClearCcNumber]()
    {
        commitClearCcNumber();
        clearTriggerNumberEditor.giveAwayKeyboardFocus();
    };
    clearTriggerNumberEditor.onFocusLost = commitClearCcNumber;
    clearTriggerNumberEditor.onEscapeKey = [this]()
    {
        const int currentNum = audioProcessor.getClearMidiTriggerNumber();
        clearTriggerNumberEditor.setText (currentNum >= 0 ? juce::String (currentNum) : juce::String(), juce::dontSendNotification);
        clearTriggerNumberEditor.giveAwayKeyboardFocus();
    };
    settingsContent.addAndMakeVisible (clearTriggerNumberEditor);

    const auto& presets = VloomAudioProcessor::getDisplayPresets();
    for (size_t i = 0; i < presetButtons.size(); ++i)
    {
        auto& btn = presetButtons[i];
        const juce::String presetId (presets[i].id);
        btn.setButtonText (presets[i].displayName);
        btn.setClickingTogglesState (false);
        btn.onClick = [this, presetId]()
        {
            audioProcessor.applyPreset (presetId);
            syncSettingsFromProcessor();
            repaint();
        };
        settingsContent.addAndMakeVisible (btn);
    }

    settingsContent.onToggleDisplayLayers = [this]()
    {
        settingsContent.setExpanded (! settingsContent.isExpanded());
        updateSettingsModalLayout();
    };

    checkUpdatesButton.onClick = [this]()
    {
        updateChecker.startCheck (true);
        refreshUpdateCheckerState();
    };
    settingsContent.addAndMakeVisible (checkUpdatesButton);

    updateStatusLabel.setFont (juce::FontOptions (10.5f));
    updateStatusLabel.setJustificationType (juce::Justification::centredLeft);
    updateStatusLabel.setBorderSize (juce::BorderSize<int> (0));
    updateStatusLabel.setMinimumHorizontalScale (0.75f);
    updateStatusLabel.setInterceptsMouseClicks (false, false);
    settingsContent.addAndMakeVisible (updateStatusLabel);

    openReleaseButton.onClick = [this]()
    {
        const juce::String expectedPrefix = "https://github.com/" + updateChecker.getRepoSlug() + "/";
        if (updateCheckResult.status == UpdateChecker::Status::UpdateAvailable
            && updateCheckResult.releaseUrl.startsWith (expectedPrefix))
        {
            juce::URL (updateCheckResult.releaseUrl).launchInDefaultBrowser();
        }
    };
    settingsContent.addChildComponent (openReleaseButton);

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    chordDetector.setDebugLogger (&debugMidiLogger);

    debugLogCountLabel.setFont (juce::FontOptions (10.0f));
    debugLogCountLabel.setJustificationType (juce::Justification::centredRight);
    debugLogCountLabel.setBorderSize (juce::BorderSize<int> (0));
    debugLogCountLabel.setMinimumHorizontalScale (0.75f);
    debugLogCountLabel.setInterceptsMouseClicks (false, false);
    settingsContent.addAndMakeVisible (debugLogCountLabel);

    debugCopyLogButton.onClick = [this]()
    {
        const juce::String logText = debugMidiLogger.exportAsText();
        juce::SystemClipboard::copyTextToClipboard (logText);
        debugFeedbackMessage = "Copied " + juce::String (static_cast<int> (debugMidiLogger.getEntryCount())) + " entries";
        lastDebugFeedbackTimeMs = juce::Time::getMillisecondCounterHiRes();
        debugStatusLabel.setText (debugFeedbackMessage, juce::dontSendNotification);
    };
    settingsContent.addAndMakeVisible (debugCopyLogButton);

    debugExportLogButton.onClick = [this]()
    {
        const juce::String defaultName = "vloom-debug-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + ".log";
        const juce::File defaultFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                           .getChildFile (defaultName);
        const juce::String textToSave = debugMidiLogger.exportAsText();
        debugLogFileChooser = std::make_unique<juce::FileChooser> ("Export VLOOM Debug Log", defaultFile, "*.log;*.txt");
        juce::Component::SafePointer<VloomAudioProcessorEditor> safeThis (this);
        debugLogFileChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis, textToSave] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                const juce::File targetFile = chooser.getResult();
                if (targetFile != juce::File())
                {
                    const bool saved = targetFile.replaceWithText (textToSave, false, false, "\n");
                    safeThis->debugFeedbackMessage = saved
                        ? ("Saved: " + targetFile.getFileName())
                        : "Export failed";
                    safeThis->lastDebugFeedbackTimeMs = juce::Time::getMillisecondCounterHiRes();
                    safeThis->debugStatusLabel.setText (safeThis->debugFeedbackMessage, juce::dontSendNotification);
                }
                safeThis->debugLogFileChooser.reset();
            });
    };
    settingsContent.addAndMakeVisible (debugExportLogButton);

    debugClearLogButton.onClick = [this]()
    {
        debugMidiLogger.clear (juce::Time::getMillisecondCounterHiRes());
        lastDebugLogRevision = static_cast<uint64_t> (-1);
        debugFeedbackMessage = "Cleared";
        lastDebugFeedbackTimeMs = juce::Time::getMillisecondCounterHiRes();
        refreshDebugLogStats();
    };
    settingsContent.addAndMakeVisible (debugClearLogButton);

    debugConsoleToggle.setToggleState (false, juce::dontSendNotification);
    debugConsoleToggle.onClick = [this]()
    {
        const bool enabled = debugConsoleToggle.getToggleState();
        debugMidiLogger.setConsoleOutputEnabled (enabled);
        debugFeedbackMessage = enabled ? "Console DBG: ON" : "Console DBG: OFF";
        lastDebugFeedbackTimeMs = juce::Time::getMillisecondCounterHiRes();
        debugStatusLabel.setText (debugFeedbackMessage, juce::dontSendNotification);
    };
    settingsContent.addAndMakeVisible (debugConsoleToggle);

    debugStatusLabel.setFont (juce::FontOptions (10.0f));
    debugStatusLabel.setJustificationType (juce::Justification::centredLeft);
    debugStatusLabel.setBorderSize (juce::BorderSize<int> (0));
    debugStatusLabel.setMinimumHorizontalScale (0.75f);
    debugStatusLabel.setInterceptsMouseClicks (false, false);
    settingsContent.addAndMakeVisible (debugStatusLabel);
#endif

    settingsViewport.setViewedComponent (&settingsContent, false);
    settingsViewport.setScrollBarsShown (true, false);
    auto configureResetButton = [this] (ResetIconButton& button,
                                        const juce::String& tooltip,
                                        std::function<void()> onReset)
    {
        button.setTooltip (tooltip);
        button.onClick = std::move (onReset);
        settingsContent.addChildComponent (button);
    };

    configureResetButton (resetThemeButton, "Reset Theme to default", [this]()
    {
        audioProcessor.setThemeId (VloomAudioProcessor::defaultThemeId);
        syncSettingsFromProcessor();
    });
    configureResetButton (resetQuantizeWindowButton, "Reset Quantize Window to default", [this]()
    {
        audioProcessor.setQuantizeWindowMs (VloomAudioProcessor::defaultQuantizeWindowMs);
        syncSettingsFromProcessor();
    });
    configureResetButton (resetArpeggioThresholdButton, "Reset Arpeggio Window to default", [this]()
    {
        audioProcessor.setArpeggioThresholdMs (VloomAudioProcessor::defaultArpeggioThresholdMs);
        syncSettingsFromProcessor();
    });
    configureResetButton (resetLayoutModeButton, "Reset Layout Mode to default", [this]()
    {
        audioProcessor.setLayoutMode (VloomAudioProcessor::defaultLayoutMode);
        syncSettingsFromProcessor();
        repaint();
    });
    configureResetButton (resetHistorySizeButton, "Reset History Generations to default", [this]()
    {
        audioProcessor.setMaxHistorySize (VloomAudioProcessor::defaultMaxHistorySize);
        syncSettingsFromProcessor();
        repaint();
    });

    auto configureToggleResetButton = [&] (ResetIconButton& button,
                                             const juce::String& tooltip,
                                             auto setter,
                                             bool defaultValue)
    {
        configureResetButton (button, tooltip, [this, setter, defaultValue]()
        {
            (audioProcessor.*setter) (defaultValue);
            syncSettingsFromProcessor();
            repaint();
        });
    };

    configureToggleResetButton (resetShowIntervalSurfacesButton,
                                "Reset Interval Ribbons to default",
                                &VloomAudioProcessor::setShowIntervalSurfaces,
                                VloomAudioProcessor::defaultShowIntervalSurfaces);
    configureToggleResetButton (resetShowVoiceLeadingButton,
                                "Reset Voice Leading Lines to default",
                                &VloomAudioProcessor::setShowVoiceLeading,
                                VloomAudioProcessor::defaultShowVoiceLeading);
    configureToggleResetButton (resetShowPastChordsButton,
                                "Reset Past Chord Tunnel to default",
                                &VloomAudioProcessor::setShowPastChords,
                                VloomAudioProcessor::defaultShowPastChords);
    configureToggleResetButton (resetShowGuidesButton,
                                "Reset Background Guides to default",
                                &VloomAudioProcessor::setShowGuides,
                                VloomAudioProcessor::defaultShowGuides);
    configureToggleResetButton (resetShowNoteNamesButton,
                                "Reset Note Name Labels to default",
                                &VloomAudioProcessor::setShowNoteNames,
                                VloomAudioProcessor::defaultShowNoteNames);
    configureToggleResetButton (resetAutoExposureButton,
                                "Reset Auto Exposure to default",
                                &VloomAudioProcessor::setEnableAutoExposure,
                                VloomAudioProcessor::defaultEnableAutoExposure);
    configureResetButton (resetClearTriggerNumberButton, "Reset Clear Trigger CC to default", [this]()
    {
        audioProcessor.setClearMidiTriggerNumber (VloomAudioProcessor::defaultClearMidiTriggerNumber);
        syncSettingsFromProcessor();
    });

    settingsViewport.setScrollBarThickness (5);
    addChildComponent (settingsViewport);

    syncSettingsFromProcessor();
    lastHandledClearTriggerCount = audioProcessor.getClearTriggerCount();

    // 起動時にバックグラウンドでサイレントに最新リリースを確認
    updateChecker.startCheck (false);

    startTimerHz (60);
    setResizable (true, false);
    setResizeLimits (300, 300, 1000, 1000);
}

VloomAudioProcessorEditor::~VloomAudioProcessorEditor()
{
    stopTimer();
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    chordDetector.setDebugLogger (nullptr);
    debugLogFileChooser.reset();
#endif
    settingsViewport.setViewedComponent (nullptr, false);
    setLookAndFeel (nullptr);
}

//==============================================================================
void VloomAudioProcessorEditor::timerCallback()
{
    const double currentTimeMs = juce::Time::getMillisecondCounterHiRes();
    float dtSec = 0.0f;
    if (lastTimerTimeMs > 0.0)
        dtSec = juce::jlimit (0.0f, 0.1f, static_cast<float> ((currentTimeMs - lastTimerTimeMs) * 0.001));
    lastTimerTimeMs = currentTimeMs;

    if (audioProcessor.getSettingsRevision() != lastSyncedSettingsRevision)
    {
        syncSettingsFromProcessor();
    }

    refreshUpdateCheckerState();

    // 既存の発光インパルスをフレームレート非依存で指数減衰させる
    // （この後のイベント処理で再トリガーされた場合はピーク値をそのまま描画フレームへ残す）
    const float noteDecayFactor  = std::exp (-dtSec / 0.26f);
    const float chordDecayFactor = std::exp (-dtSec / 0.24f);

    chordAttackImpulse *= chordDecayFactor;
    if (chordAttackImpulse < 0.005f)
        chordAttackImpulse = 0.0f;

    for (size_t i = 0; i < noteAttackImpulse.size(); ++i)
    {
        noteAttackImpulse[i] *= noteDecayFactor;
        if (noteAttackImpulse[i] < 0.005f)
            noteAttackImpulse[i] = 0.0f;
    }

    // FIFO 溢れ時のフォールバッククリア要求を確認
    const uint32_t currentClearCount = audioProcessor.getClearTriggerCount();
    if (currentClearCount != lastHandledClearTriggerCount)
    {
        lastHandledClearTriggerCount = currentClearCount;
        clearDisplay();
    }

    // ロックフリーFIFOから未読イベントを取り出してコード境界判定エンジンへ渡す
    audioProcessor.popMidiEvents ([this, currentTimeMs] (const QueuedMidiEvent& event)
    {
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
        debugMidiLogger.logMidiEvent (event, currentTimeMs);
#endif
        if (event.type == QueuedMidiEvent::Type::clearDisplay)
            clearDisplay();
        else
            chordDetector.processMidiEvent (event, currentTimeMs);
    });

    chordDetector.update (currentTimeMs);

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    if (settingsModalAlpha > 0.01f)
        refreshDebugLogStats();
#endif

    // 各ピッチクラスの発音開始エッジ（false -> true）を検出して打鍵インパルスを立てる（高速再打鍵対応）
    int soundingCount = 0;
    float noteImpulseSum = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        const auto idx = static_cast<size_t> (i);
        const bool isSounding = chordDetector.isCircleIndexSounding (i);
        if (isSounding && ! prevSoundingState[idx])
            noteAttackImpulse[idx] = 1.0f;
        prevSoundingState[idx] = isSounding;

        if (isSounding)
        {
            ++soundingCount;
            noteImpulseSum += noteAttackImpulse[idx];
        }
    }

    // カメラ明順応（自動露出遅延）モデルの更新（60Hz フレームレート非依存）
    const float glowFactor = getBackgroundGlowFactor();
    if (audioProcessor.getEnableAutoExposure() && glowFactor > 0.01f)
    {
        const auto& currentChordState = chordDetector.getCurrentChordState();
        const float noteDensity = juce::jlimit (0.0f, 0.72f, static_cast<float> (soundingCount) / 6.0f * 0.72f);
        const float chordDensity = currentChordState.isDimmed
            ? 0.0f
            : juce::jlimit (0.0f, 0.28f, static_cast<float> (currentChordState.notes.size()) / 5.0f * 0.28f);
        const float impulseEnergy = 0.58f * chordAttackImpulse
            + 0.11f * juce::jmin (noteImpulseSum, 4.0f);
        const float ribbonDensity = audioProcessor.getShowIntervalSurfaces()
            ? (juce::jmin (static_cast<float> (chordHistory.size()) * 0.035f, 0.20f)
               + (currentChordState.notes.size() >= 3 && ! currentChordState.isDimmed ? 0.10f : 0.0f))
            : 0.0f;

        const float instantLuminance = juce::jlimit (0.0f, 1.65f,
                                                     (noteDensity + chordDensity + impulseEnergy + ribbonDensity) * glowFactor);

        // 明順応（暗→明）は約0.42秒で追従し、暗順応（明→暗）は約1.25秒で緩やかに戻る
        const float adaptTauSec = (instantLuminance > adaptedExposure) ? 0.42f : 1.25f;
        const float adaptAlpha = 1.0f - std::exp (-dtSec / adaptTauSec);
        adaptedExposure += (instantLuminance - adaptedExposure) * adaptAlpha;

        // 瞬間光量が順応状態を上回った分（露出オーバー量）をトーンマッピングしてソフトクランプ
        const float rawOverExposure = std::max (0.0f, instantLuminance - adaptedExposure);
        const float targetBloom = rawOverExposure / (rawOverExposure + 0.55f);

        // 立ち上がりをわずかに滑らかにして光学的なレンズ／網膜の応答に近づける
        const float bloomTauSec = (targetBloom > exposureBloomLevel) ? 0.055f : 0.16f;
        const float bloomAlpha = 1.0f - std::exp (-dtSec / bloomTauSec);
        exposureBloomLevel += (targetBloom - exposureBloomLevel) * bloomAlpha;
        if (exposureBloomLevel < 0.002f)
            exposureBloomLevel = 0.0f;
    }
    else
    {
        const float releaseAlpha = 1.0f - std::exp (-dtSec / 0.18f);
        adaptedExposure *= (1.0f - releaseAlpha);
        exposureBloomLevel *= (1.0f - releaseAlpha);
        if (adaptedExposure < 0.002f)
            adaptedExposure = 0.0f;
        if (exposureBloomLevel < 0.002f)
            exposureBloomLevel = 0.0f;
    }

    // コード履歴キューのアニメーション更新
    chordHistory.updateAnimation (0.2f);

    // 最新コード遷移の声部線・リボン伸長アニメーション更新（初回フレームは dtSec == 0）
    if (latestTransitionGrowth < 1.0f)
        latestTransitionGrowth = juce::jmin (1.0f, latestTransitionGrowth + dtSec / kTransitionGrowthDurationSec);

    // 設定ドロワーの表示・非表示アニメーション更新
    const float targetModalAlpha = isSettingsModalOpen ? 1.0f : 0.0f;
    if (std::abs (settingsModalAlpha - targetModalAlpha) > 0.004f)
    {
        settingsModalAlpha += (targetModalAlpha - settingsModalAlpha) * 0.26f;
        updateSettingsModalLayout();
    }
    else if (settingsModalAlpha != targetModalAlpha)
    {
        settingsModalAlpha = targetModalAlpha;
        updateSettingsModalLayout();
    }

    repaint();
}

void VloomAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (activeTheme.background);

    // =========================================================================
    // ペインターズアルゴリズム（Zソート: 奥から手前へ順次描画）
    // 1. 背景ガイド（消失点クロスヘア・タイムトンネル奥行き基準）
    // 2. 過去コード履歴レイヤー（Z大 -> Z小 の逆順で奥から手前へ描画）
    // 3. ボイスリーディング遷移ライン（世代間の声部接続・多層ブルーム光の糸）
    // 4. 最前面（Z=0）のメイン五度圏リング・現在コード・音名ラベル
    // =========================================================================
    drawBackgroundGuides (g);
    drawPastChordLayers (g);
    drawVoiceLeadingConnections (g);
    drawForegroundChordLayer (g);

    // カメラ明順応（自動露出遅延）エフェクト（UIボタン・ドロワーより下のレイヤーのみに適用）
    drawAutoExposureOverlay (g);

    // 右上のクリアボタン・設定アイコン（歯車ボタン）と右端サイドドロワーの描画
    drawClearButton (g);
    drawSettingsGearButton (g);
    if (settingsModalAlpha > 0.005f)
    {
        drawSettingsModalOverlay (g);
    }
}

void VloomAudioProcessorEditor::drawBackgroundGuides (juce::Graphics& g)
{
    if (!audioProcessor.getShowGuides())
        return;

    // 中心クロスヘア（消失点目盛）＆ガイドドット（明順応時は虹彩適応として背景ガイドをわずかに抑える）
    const float irisDim = audioProcessor.getEnableAutoExposure()
        ? (1.0f - juce::jlimit (0.0f, 0.28f, adaptedExposure * 0.20f))
        : 1.0f;
    g.setColour (activeTheme.guideGrid.withMultipliedAlpha (irisDim));
    const float crossLength = circleRadius * 0.06f;
    g.drawLine (circleCenter.x - crossLength, circleCenter.y, circleCenter.x + crossLength, circleCenter.y, circleThickness * 0.8f);
    g.drawLine (circleCenter.x, circleCenter.y - crossLength, circleCenter.x, circleCenter.y + crossLength, circleThickness * 0.8f);

    const float centerDotRadius = circleThickness * 1.2f;
    g.fillEllipse (circleCenter.x - centerDotRadius, circleCenter.y - centerDotRadius, centerDotRadius * 2.0f, centerDotRadius * 2.0f);
}

void VloomAudioProcessorEditor::drawPastChordLayers (juce::Graphics& g)
{
    if (!audioProcessor.getShowPastChords())
        return;

    const auto& chords = chordHistory.getChords();
    if (chords.size() <= 1)
        return;

    // Zソート: 最も奥（末尾）から手前（index 1）へ向かって描画する
    for (size_t idx = chords.size() - 1; idx >= 1; --idx)
    {
        const auto& pastChord = chords[idx];
        if (pastChord.isEmpty())
            continue;

        const float layerAlpha = pastChord.alpha * 0.58f;
        drawChordRingAndPolygon (g, pastChord, layerAlpha, false);
    }
}

namespace
{
    // 双曲線イーズアウト（x*(1+k)/(x+k)）：初速は極めて速く飛び出し、終盤は止まらずに極限まで減速して着地する
    float easeOutDecelerate (float t) noexcept
    {
        const float x = juce::jlimit (0.0f, 1.0f, t);
        constexpr float kKnee = 0.075f;
        return (x * (1.0f + kKnee)) / (x + kKnee);
    }

    // 奥から消滅する退域アニメーション用の滑らかなイージング（smoothstep 0〜1）
    float easeInOutSmooth (float t) noexcept
    {
        const float x = juce::jlimit (0.0f, 1.0f, t);
        return x * x * (3.0f - 2.0f * x);
    }
}

void VloomAudioProcessorEditor::drawVoiceLeadingConnections (juce::Graphics& g)
{
    const bool showRibbons = audioProcessor.getShowIntervalSurfaces();
    const bool showLines   = audioProcessor.getShowVoiceLeading();

    if (!showRibbons && !showLines)
    {
        surfaceLineTints.clear();
        return;
    }

    const auto& chords = chordHistory.getChords();
    if (chords.size() <= 1)
    {
        surfaceLineTints.clear();
        return;
    }

    // 離鍵時も最前面コードの明瞭さを維持し、奥との前後関係が逆転しないようにする（fgAlpha = 1.0f）
    constexpr float fgAlpha = 1.0f;

    // コード履歴全体のノート構成スナップショットを比較し、変化があった場合のみ複数世代ソルバーを再計算
    bool cacheNeedsUpdate = (voiceLeadingCache.chordNotesSnapshot.size() != chords.size());
    if (!cacheNeedsUpdate)
    {
        for (size_t i = 0; i < chords.size(); ++i)
        {
            if (voiceLeadingCache.chordNotesSnapshot[i] != chords[i].midiNotes)
            {
                cacheNeedsUpdate = true;
                break;
            }
        }
    }

    if (cacheNeedsUpdate)
    {
        voiceLeadingCache.chordNotesSnapshot.resize (chords.size());
        for (size_t i = 0; i < chords.size(); ++i)
            voiceLeadingCache.chordNotesSnapshot[i] = chords[i].midiNotes;

        voiceLeadingCache.connections = VoiceLeadingSolver::solveMultiGeneration (chords);
    }

    const auto& connections = voiceLeadingCache.connections;
    const float easedGrowth = easeOutDecelerate (latestTransitionGrowth);

    auto renderPass = [&] (bool drawBassPass)
    {
        for (const auto& conn : connections)
        {
            if (conn.isBassLine() != drawBassPass)
                continue;

            const int fromIdx = conn.fromGenerationIndex;
            const int toIdx   = conn.toGenerationIndex;
            if (fromIdx <= toIdx || fromIdx < 0 || toIdx < 0
                || static_cast<size_t> (fromIdx) >= chords.size()
                || static_cast<size_t> (toIdx)   >= chords.size())
            {
                continue;
            }

            const auto& fromChord = chords[static_cast<size_t> (fromIdx)];
            const auto& toChord   = chords[static_cast<size_t> (toIdx)];
            if (fromChord.isEmpty() || toChord.isEmpty())
                continue;

            const float fromZ = fromChord.zPosition;
            const float toZ   = (toIdx == 0) ? 0.0f : toChord.zPosition;

            // 最新コード（index 0）へ到達する接続は、隣接（1->0）でも世代スキップ（2->0, 3->0）でも最新解決として扱う
            const bool isLatestTransition = (toIdx == 0);

            // 世代スキップ（span >= 2）の線分は中間世代のリングを邪魔しないよう透明感を調整
            const float skipDamp = conn.isSkippedGeneration()
                ? ((conn.generationSpan == 2) ? 0.85f : 0.74f)
                : 1.0f;

            const float threadGrowth  = isLatestTransition ? easedGrowth : 1.0f;
            const float threadRetract = fromChord.isRetiring ? easeInOutSmooth (fromChord.retireProgress) : 0.0f;
            const float depthT = std::pow (juce::jlimit (0.0f, 1.0f, toZ), 1.45f);
            auto lerpDepth = [depthT] (float frontVal, float pastVal) noexcept
            {
                return frontVal + (pastVal - frontVal) * depthT;
            };

            if (drawBassPass)
            {
                const float bassGenDamp = lerpDepth (1.0f, 0.82f) * skipDamp;
                const float fromAlpha = fromChord.alpha * 0.68f * bassGenDamp;
                const float toAlpha   = lerpDepth (fgAlpha, toChord.alpha * 0.78f) * bassGenDamp;
                drawSingleVoiceLeadingThread (g, conn, fromZ, toZ, fromAlpha, toAlpha, isLatestTransition, threadGrowth, threadRetract);
            }
            else
            {
                const float normalGenDamp  = lerpDepth (1.0f, 0.48f) * skipDamp;
                const float tensionGenDamp = lerpDepth (1.0f, 0.82f) * skipDamp;
                const float damp = conn.isTritoneResolution() ? tensionGenDamp : normalGenDamp;
                const float fromAlpha = fromChord.alpha * 0.58f * damp;
                const float toAlpha   = lerpDepth (fgAlpha, toChord.alpha * 0.68f) * damp;
                drawSingleVoiceLeadingThread (g, conn, fromZ, toZ, fromAlpha, toAlpha, isLatestTransition, threadGrowth, threadRetract);
            }
        }
    };

    // 0. インターバル・サーフェス（光膜リボン）を最下層として描画
    if (showRibbons)
        drawIntervalSurfaces (g, connections);
    else
        surfaceLineTints.clear();

    if (!showLines)
        return;

    // 1. 一般声部（PivotNote / Stepwise / Converged / TritoneResolution、世代スキップを含む）を奥から順に描画
    renderPass (false);

    // 2. ベースライン（骨格）をその上に重ねて描画（奥に行っても他よりしっかり残る減衰率）
    renderPass (true);
}

//==============================================================================
// インターバル・サーフェス（光膜リボン）
// 世代遷移ごとに「主要声部スレッド抽出 → リボン候補生成 → 1枚ずつ形状別に描画」の順で処理する
//==============================================================================
namespace
{
    // リボンを正規化範囲 [startProgress, endProgress]（各 0〜1）で切り詰め、
    // 奥から手前へ伸びる途中形状（end < 1）および奥から手前へ消えていく退域形状（start > 0）を生成する
    bool sliceQuadByRange (const IntervalSurface::Quad& quad,
                           const IntervalSurface::Style& style,
                           float startProgress,
                           float endProgress,
                           IntervalSurface::Quad& outQuad,
                           IntervalSurface::Style& outStyle)
    {
        const float s = juce::jlimit (0.0f, 1.0f, startProgress);
        const float e = juce::jlimit (0.0f, 1.0f, endProgress);
        if (e - s <= 0.002f)
            return false;

        outQuad.fromB = (s > 0.0001f) ? (quad.fromB + (quad.toB - quad.fromB) * s) : quad.fromB;
        outQuad.toB   = (e < 0.9999f) ? (quad.fromB + (quad.toB - quad.fromB) * e) : quad.toB;
        outQuad.waypointsA.clear();

        if (quad.waypointsA.empty())
        {
            outQuad.fromA = (s > 0.0001f) ? (quad.fromA + (quad.toA - quad.fromA) * s) : quad.fromA;
            outQuad.toA   = (e < 0.9999f) ? (quad.fromA + (quad.toA - quad.fromA) * e) : quad.toA;
        }
        else
        {
            std::vector<juce::Point<float>> polyline;
            polyline.reserve (quad.waypointsA.size() + 2);
            polyline.push_back (quad.fromA);
            for (const auto& wp : quad.waypointsA)
                polyline.push_back (wp);
            polyline.push_back (quad.toA);

            std::vector<float> cumLen (polyline.size(), 0.0f);
            for (size_t i = 1; i < polyline.size(); ++i)
                cumLen[i] = cumLen[i - 1] + polyline[i - 1].getDistanceFrom (polyline[i]);

            const float totalLen = cumLen.back();
            if (totalLen <= 1.0e-4f)
            {
                outQuad.fromA = (s > 0.0001f) ? (quad.fromA + (quad.toA - quad.fromA) * s) : quad.fromA;
                outQuad.toA   = (e < 0.9999f) ? (quad.fromA + (quad.toA - quad.fromA) * e) : quad.toA;
            }
            else
            {
                const float startLen = totalLen * s;
                const float endLen   = totalLen * e;

                auto sampleAt = [&] (float targetLen) -> juce::Point<float>
                {
                    if (targetLen <= 1.0e-4f)
                        return polyline.front();
                    if (targetLen >= totalLen - 1.0e-4f)
                        return polyline.back();

                    for (size_t i = 1; i < polyline.size(); ++i)
                    {
                        const float segLen = cumLen[i] - cumLen[i - 1];
                        if (segLen <= 1.0e-4f)
                            continue;
                        if (cumLen[i] >= targetLen)
                        {
                            const float localT = juce::jlimit (0.0f, 1.0f, (targetLen - cumLen[i - 1]) / segLen);
                            return polyline[i - 1] + (polyline[i] - polyline[i - 1]) * localT;
                        }
                    }
                    return polyline.back();
                };

                outQuad.fromA = sampleAt (startLen);
                outQuad.toA   = sampleAt (endLen);

                for (size_t i = 1; i + 1 < polyline.size(); ++i)
                {
                    if (cumLen[i] > startLen + 1.0e-4f && cumLen[i] < endLen - 1.0e-4f)
                        outQuad.waypointsA.push_back (polyline[i]);
                }
            }
        }

        outStyle = style;
        outStyle.fromZ       = style.fromZ + (style.toZ - style.fromZ) * s;
        outStyle.toZ         = style.fromZ + (style.toZ - style.fromZ) * e;
        outStyle.colFrom     = HarmonicColour::interpolate (style.colFrom, style.colTo, s);
        outStyle.colTo       = HarmonicColour::interpolate (style.colFrom, style.colTo, e);
        outStyle.opacityFrom = style.opacityFrom + (style.opacityTo - style.opacityFrom) * s;
        outStyle.opacityTo   = style.opacityFrom + (style.opacityTo - style.opacityFrom) * e;

        if (s > 0.001f)
        {
            // 奥の境界線がくっきり切れて見えないよう、退域端を滑らかにぼかしつつ終端へ消す
            outStyle.opacityFrom *= (1.0f - s) * (1.0f - s);
            outStyle.opacityTo   *= (1.0f - s * s);
        }
        return true;
    }

    // 知覚均等グラデーションの中間ストップ数（光膜リボン・声部線で共通利用）
    constexpr int kGradientInnerStops = 8;

    template <typename ColourAtFn>
    juce::ColourGradient makePerceptualGradient (juce::Point<float> pStart,
                                                 juce::Point<float> pEnd,
                                                 int innerStops,
                                                 ColourAtFn&& colourAt)
    {
        juce::Point<float> safeEnd = pEnd;
        if (pStart.getDistanceFrom (safeEnd) < 1.5f)
            safeEnd.y += 1.5f;

        juce::ColourGradient grad (
            colourAt (0.0f), pStart.x,  pStart.y,
            colourAt (1.0f), safeEnd.x, safeEnd.y,
            false);

        for (int s = 1; s <= innerStops; ++s)
        {
            const float frac = static_cast<float> (s) / static_cast<float> (innerStops + 1);
            grad.addColour (static_cast<double> (frac), colourAt (frac));
        }

        return grad;
    }

    // 最新遷移のみに重ねるラジアル光沢の強さ・白への混色
    constexpr float kSheenAlphaScale = 0.32f;
    constexpr float kSheenWhiteMix   = 0.34f;

    // リボンの縁になる声部線へ混ぜるリボン色の割合。
    // 声部自身の色（動いた距離の意味）を主としたまま、リボンとの一体感だけを足す程度に抑える
    constexpr float kLineRibbonTintMix = 0.25f;

    // 世代遷移ごとのグループ化キー（奥の世代から手前の世代へ描画する Painter's Algorithm 順）
    struct TransitionKey
    {
        int fromIdx;
        int toIdx;
        bool operator< (const TransitionKey& o) const noexcept
        {
            if (fromIdx != o.fromIdx)
                return fromIdx > o.fromIdx;
            return toIdx > o.toIdx;
        }
    };

    int connectionPriority (const VoiceLeadingConnection& c) noexcept
    {
        switch (c.type)
        {
            case VoiceLeadingConnection::Type::TritoneResolution: return 5;
            case VoiceLeadingConnection::Type::Stepwise:          return 4;
            case VoiceLeadingConnection::Type::PivotNote:         return 3;
            case VoiceLeadingConnection::Type::BassLine:          return 2;
            case VoiceLeadingConnection::Type::Converged:         return 1;
        }
        return 0;
    }

    // 指定したコード上に実際に描画されるポリゴン辺またはトライトーン軸が存在するかを判定
    bool hasDrawnChordEdge (const ChordEvent& chord,
                            int cA,
                            int cB,
                            PerspectiveProjection::LayoutMode layoutMode = PerspectiveProjection::LayoutMode::CircleOfFifths) noexcept
    {
        if (cA == cB || cA < 0 || cB < 0 || cA >= 12 || cB >= 12)
            return false;

        const auto& idx = chord.circleIndices;
        if (idx.size() < 2)
            return false;

        if (idx.size() == 2)
            return (idx[0] == cA && idx[1] == cB) || (idx[0] == cB && idx[1] == cA);

        // 表示レイアウト順（五度圏順 / 半音環順）ポリゴンの外周辺（隣接ペア）
        std::array<int, 12> ordered {};
        const size_t count = std::min (idx.size(), ordered.size());
        for (size_t k = 0; k < count; ++k)
            ordered[k] = idx[k];

        if (layoutMode != PerspectiveProjection::LayoutMode::CircleOfFifths)
        {
            std::sort (ordered.begin(),
                       ordered.begin() + static_cast<std::array<int, 12>::difference_type> (count),
                       [layoutMode] (int lhs, int rhs) noexcept
                       {
                           return PerspectiveProjection::circleIndexToDisplaySlot (lhs, layoutMode)
                                < PerspectiveProjection::circleIndexToDisplaySlot (rhs, layoutMode);
                       });
        }

        for (size_t k = 0; k < count; ++k)
        {
            const int u = ordered[k];
            const int v = ordered[(k + 1) % count];
            if ((u == cA && v == cB) || (u == cB && v == cA))
                return true;
        }

        // 4和音以上で内角対角線として明示描画されるトライトーン軸
        for (const auto& tp : chord.tritonePairs)
        {
            if ((tp.first == cA && tp.second == cB) || (tp.first == cB && tp.second == cA))
                return true;
        }

        return false;
    }

    // 世代遷移の濃さ（終点深度 toZ に連動して連続減衰し、1世代奥へ下がる際の急変を防ぐ）
    float generationDamping (int fromIdx, int toIdx, float toZ) noexcept
    {
        const int span = fromIdx - toIdx;
        // 3世代以上またぐ同時解決も最新遷移（toIdx == 0）では淡く視認できるよう 0.55 に抑える
        const float skipDamp = (span >= 3) ? 0.55f : ((span == 2) ? 0.72f : 1.0f);
        const float z = std::max (0.0f, toZ);
        float ageDamp = 0.0f;
        if (z <= 1.0f)
        {
            // toZ: 0 -> 1 の間は初期の段差を和らげるよう滑らかに 1.00 -> 0.43 へ減衰
            const float t = std::pow (z, 1.45f);
            ageDamp = 1.0f + (0.43f - 1.0f) * t;
        }
        else if (z < 4.0f)
        {
            // toZ >= 1 以降は従来の各世代値（1: 0.43, 2: 0.28, 3: 0.13, 4: 0.00）を連続補間
            ageDamp = std::max (0.0f, 0.58f - 0.15f * z);
        }
        return ageDamp * skipDamp;
    }

    // 同一の五度圏頂点からの重複分岐・収束（オクターブ重複やベース跳躍の二重化）を整理し、
    // 各五度圏頂点につき最も和声的優先度の高い1対1の主要声部スレッドを、五度圏インデックス順で返す
    std::vector<VoiceLeadingConnection> selectPrimaryThreads (std::vector<VoiceLeadingConnection>& rawGroup)
    {
        std::sort (rawGroup.begin(), rawGroup.end(),
                   [] (const VoiceLeadingConnection& a, const VoiceLeadingConnection& b)
                   {
                       const int pa = connectionPriority (a);
                       const int pb = connectionPriority (b);
                       if (pa != pb)
                           return pa > pb;
                       return std::abs (a.toMidiNote - a.fromMidiNote) < std::abs (b.toMidiNote - b.fromMidiNote);
                   });

        std::vector<VoiceLeadingConnection> primaryThreads;
        primaryThreads.reserve (rawGroup.size());
        juce::uint16 usedFromMask = 0;
        juce::uint16 usedToMask   = 0;

        for (const auto& conn : rawGroup)
        {
            if (conn.fromCircleIndex < 0 || conn.fromCircleIndex >= 12
                || conn.toCircleIndex < 0 || conn.toCircleIndex >= 12)
            {
                continue;
            }

            const juce::uint16 fromBit = static_cast<juce::uint16> (1u << conn.fromCircleIndex);
            const juce::uint16 toBit   = static_cast<juce::uint16> (1u << conn.toCircleIndex);

            if ((usedFromMask & fromBit) != 0 || (usedToMask & toBit) != 0)
                continue;

            usedFromMask |= fromBit;
            usedToMask   |= toBit;
            primaryThreads.push_back (conn);
        }

        std::sort (primaryThreads.begin(), primaryThreads.end(),
                   [] (const VoiceLeadingConnection& a, const VoiceLeadingConnection& b)
                   {
                       return a.fromCircleIndex < b.fromCircleIndex;
                   });

        return primaryThreads;
    }

    // 2本の主要声部スレッドの全ペアから、実際にコード辺として描画され、かつ綺麗な凸面になるリボン候補を作る
    std::vector<IntervalSurface::Candidate> collectSurfaceCandidates (
        const std::vector<VoiceLeadingConnection>& primaryThreads,
        const ChordEvent& fromChord,
        const ChordEvent& toChord,
        float fromZ,
        float toZ,
        const PerspectiveProjection& projection)
    {
        std::vector<IntervalSurface::Candidate> surfaces;

        for (size_t a = 0; a < primaryThreads.size(); ++a)
        {
            for (size_t b = a + 1; b < primaryThreads.size(); ++b)
            {
                const auto& cA = primaryThreads[a];
                const auto& cB = primaryThreads[b];

                const int fromA = cA.fromCircleIndex;
                const int fromB = cB.fromCircleIndex;
                const int toA   = cA.toCircleIndex;
                const int toB   = cB.toCircleIndex;

                const auto layoutMode = projection.getLayoutMode();

                const int distFrom = ChordEvent::circleDistance (fromA, fromB);
                const int distTo   = ChordEvent::circleDistance (toA, toB);
                if (distFrom <= 0 || distTo <= 0)
                    continue;

                const bool isTritoneEvent = (distFrom == 6 || distTo == 6);
                const bool hasFromEdge = hasDrawnChordEdge (fromChord, fromA, fromB, layoutMode);
                const bool hasToEdge   = hasDrawnChordEdge (toChord, toA, toB, layoutMode);

                // 通常辺は始点・終点ともに描画辺であることを必須とし、
                // トライトーン関連辺はトライトーン側が描画辺であれば、5和音以上等で非隣接となる2音先もリボン化する
                const bool hasRequiredEdges = isTritoneEvent
                    ? ((distFrom == 6 && hasFromEdge) || (distTo == 6 && hasToEdge))
                    : (hasFromEdge && hasToEdge);
                if (! hasRequiredEdges)
                    continue;

                // 非トライトーン辺は、表示レイアウト上の向きが反転する折れ重なりや自己交差リボンを除外し、クリーンな凸面のみを残す
                if (! isTritoneEvent)
                {
                    const int slotFromA = PerspectiveProjection::circleIndexToDisplaySlot (fromA, layoutMode);
                    const int slotFromB = PerspectiveProjection::circleIndexToDisplaySlot (fromB, layoutMode);
                    const int slotToA   = PerspectiveProjection::circleIndexToDisplaySlot (toA,   layoutMode);
                    const int slotToB   = PerspectiveProjection::circleIndexToDisplaySlot (toB,   layoutMode);
                    const int dFrom = IntervalSurface::signedCircleDelta (slotFromA, slotFromB);
                    const int dTo   = IntervalSurface::signedCircleDelta (slotToA,   slotToB);
                    if (dFrom * dTo <= 0)
                        continue;

                    const juce::Point<float> pFromA = projection.projectCircleIndex (fromA, fromZ, 1.0f);
                    const juce::Point<float> pFromB = projection.projectCircleIndex (fromB, fromZ, 1.0f);
                    const juce::Point<float> pToA   = projection.projectCircleIndex (toA,   toZ,   1.0f);
                    const juce::Point<float> pToB   = projection.projectCircleIndex (toB,   toZ,   1.0f);

                    if (IntervalSurface::segmentsProperlyIntersect (pFromA, pToA, pFromB, pToB)
                        || IntervalSurface::segmentsProperlyIntersect (pFromA, pFromB, pToA, pToB))
                    {
                        continue;
                    }
                }

                surfaces.push_back ({ a, b, distFrom, distTo, isTritoneEvent, (distFrom != distTo) });
            }
        }

        return surfaces;
    }

    // 3和音以上の閉じたポリゴンで全外周辺の非トライトーン面が同時に残った場合、
    // 残りの面と完全に重なる最大スパンの折り返し辺1つを除外して二重塗りの濁りを防ぐ
    void dropRedundantWrapSurface (std::vector<IntervalSurface::Candidate>& surfaces, const ChordEvent& fromChord)
    {
        size_t nonTritoneCount = 0;
        for (const auto& s : surfaces)
        {
            if (! s.isTritoneEvent)
                ++nonTritoneCount;
        }

        // トライトーン面の追加で外周辺の枚数を誤判定しないよう、非トライトーン面のみで閉合を判定する
        if (fromChord.circleIndices.size() < 3 || nonTritoneCount < fromChord.circleIndices.size())
            return;

        int dropIdx = -1;
        int maxSpanScore = -1;
        for (size_t i = 0; i < surfaces.size(); ++i)
        {
            if (surfaces[i].isTritoneEvent)
                continue;

            const int spanScore = (surfaces[i].distFrom + surfaces[i].distTo) * 2
                                  + (surfaces[i].hasIntervalChange ? 0 : 1);
            if (spanScore > maxSpanScore)
            {
                maxSpanScore = spanScore;
                dropIdx = static_cast<int> (i);
            }
        }

        if (dropIdx >= 0)
            surfaces.erase (surfaces.begin() + dropIdx);
    }

    // 音程が変化・解決する面を主役とし、平行移動面（distFrom == distTo）は繊細なガラス膜に抑える
    // toZ に応じて最前面（0.0）から過去世代（>= 1.0）の不透明度へ滑らかにフェードする
    float peakSurfaceOpacity (const IntervalSurface::Candidate& surf, float toZ) noexcept
    {
        const float t = std::pow (juce::jlimit (0.0f, 1.0f, toZ), 1.45f);
        auto lerpOpacity = [t] (float frontOpacity, float pastOpacity) noexcept
        {
            return frontOpacity + (pastOpacity - frontOpacity) * t;
        };

        if (surf.isTritoneEvent)
            return lerpOpacity (0.30f, 0.16f);
        if (surf.hasIntervalChange)
            return lerpOpacity (0.23f, 0.12f);
        return lerpOpacity (0.12f, 0.06f);
    }

    // 世代遷移の共通条件（世代減衰・コードのアルファ）を反映した、リボン1枚分のスタイルを作る
    IntervalSurface::Style makeSurfaceStyle (const IntervalSurface::TransitionContext& ctx,
                                             juce::Colour colFrom,
                                             juce::Colour colTo,
                                             float aerialResistance,
                                             float peakOpacity) noexcept
    {
        IntervalSurface::Style style;
        style.colFrom = colFrom;
        style.colTo   = colTo;
        style.fromZ = ctx.fromZ;
        style.toZ   = ctx.toZ;
        style.aerialResistance = aerialResistance;
        style.opacityFrom = peakOpacity * 0.72f * ctx.genDamp * ctx.fromAlpha;
        style.opacityTo   = peakOpacity * 1.00f * ctx.genDamp * ctx.toAlpha;
        style.isLatestTransition = ctx.isLatestTransition;
        return style;
    }

    // 単音への収束リボン（始点のトライトーンペア -> 終点の1音）の不透明度。
    // 3度などへの完全な解決よりも解決感が弱いため、トライトーン面より抑える
    constexpr float kConvergenceOpacityScale = 0.70f;

    // 五度圏インデックスのペアを順序非依存で比較できるよう昇順に揃える
    std::pair<int, int> normalizePair (int a, int b) noexcept
    {
        return (a <= b) ? std::pair<int, int> { a, b } : std::pair<int, int> { b, a };
    }

    bool isPairInList (const std::vector<std::pair<int, int>>& pairs,
                       const std::pair<int, int>& pair) noexcept
    {
        const auto norm = normalizePair (pair.first, pair.second);
        for (const auto& p : pairs)
        {
            if (normalizePair (p.first, p.second) == norm)
                return true;
        }
        return false;
    }

    // 始点コードのトライトーンペアが、終点の1音へ収束するリボン
    struct ConvergenceRibbon
    {
        std::pair<int, int> fromPair;                     // 始点のトライトーンペア（五度圏インデックス）
        int targetCircleIndex { -1 };                     // 収束先の五度圏インデックス
        std::vector<VoiceLeadingConnection> threads;      // そのペアから収束先へ接続している声部線
    };

    // 同じ始点コード・同じトライトーンペアが、別々の世代で解決するリボンに既に含まれているか
    bool isPairClaimedBySplit (const std::vector<SplitResolution::Resolution>& splits,
                               int fromIdx,
                               const std::pair<int, int>& pair) noexcept
    {
        const auto norm = normalizePair (pair.first, pair.second);
        for (const auto& split : splits)
        {
            if (split.fromIdx == fromIdx && normalizePair (split.fromPair.first, split.fromPair.second) == norm)
                return true;
        }
        return false;
    }

    std::vector<ConvergenceRibbon> collectConvergenceRibbons (
        const std::vector<VoiceLeadingConnection>& rawGroup,
        const ChordEvent& fromChord,
        const ChordEvent& toChord,
        int fromIdx,
        const std::vector<SplitResolution::Resolution>& splits,
        const std::vector<std::pair<int, int>>& claimedPairs)
    {
        std::vector<ConvergenceRibbon> ribbons;
        if (toChord.circleIndices.empty())
            return ribbons;

        const bool isSingleNoteTarget = (toChord.circleIndices.size() == 1);

        for (const auto& pair : fromChord.tritonePairs)
        {
            // もう一方の音が別の世代で解決する場合は、そちらのリボン（片方ずつの解決）に任せる
            if (isPairClaimedBySplit (splits, fromIdx, pair))
                continue;

            if (isSingleNoteTarget)
            {
                const int target = toChord.circleIndices.front();
                ConvergenceRibbon ribbon;
                ribbon.fromPair = pair;
                ribbon.targetCircleIndex = target;
                for (const auto& conn : rawGroup)
                {
                    if (conn.toCircleIndex == target
                        && (conn.fromCircleIndex == pair.first || conn.fromCircleIndex == pair.second))
                    {
                        ribbon.threads.push_back (conn);
                    }
                }

                if (! ribbon.threads.empty())
                    ribbons.push_back (std::move (ribbon));
            }
            else
            {
                // 既に四角形リボンとして描画されたペアは二重描画を避ける
                if (isPairInList (claimedPairs, pair))
                    continue;

                // 片側のみトライトーン解決、または2音が同じ終点音へ合流するトライトーン解決を三角収束リボンにする
                int sharedTarget = -1;
                bool hasMultipleTargets = false;
                bool hasTritoneRes = false;
                ConvergenceRibbon ribbon;
                ribbon.fromPair = pair;

                for (const auto& conn : rawGroup)
                {
                    if (conn.fromCircleIndex != pair.first && conn.fromCircleIndex != pair.second)
                        continue;

                    if (sharedTarget < 0)
                        sharedTarget = conn.toCircleIndex;
                    else if (conn.toCircleIndex != sharedTarget)
                    {
                        hasMultipleTargets = true;
                        break;
                    }

                    if (conn.isTritoneResolution())
                        hasTritoneRes = true;

                    ribbon.threads.push_back (conn);
                }

                if (! hasMultipleTargets && hasTritoneRes
                    && sharedTarget >= 0 && sharedTarget < 12
                    && ! ribbon.threads.empty())
                {
                    ribbon.targetCircleIndex = sharedTarget;
                    ribbons.push_back (std::move (ribbon));
                }
            }
        }

        return ribbons;
    }
}

void VloomAudioProcessorEditor::drawIntervalSurfaces (
    juce::Graphics& g,
    const std::vector<VoiceLeadingConnection>& connections)
{
    // 前フレームの記録を破棄（リボンが無いフレームで古い色が残らないよう、早期 return より前に行う）
    surfaceLineTints.clear();

    const auto& chords = chordHistory.getChords();
    if (chords.size() <= 1 || connections.empty())
        return;

    std::map<TransitionKey, std::vector<VoiceLeadingConnection>> genGroups;
    for (const auto& conn : connections)
        genGroups[{ conn.fromGenerationIndex, conn.toGenerationIndex }].push_back (conn);

    // 3世代以上またぐ遷移は、トライトーン解決を含む遷移のみリボン対象にする（同時解決を4角形リボンで描くため同遷移の声部を残す）
    for (auto it = genGroups.begin(); it != genGroups.end(); )
    {
        const int span = it->first.fromIdx - it->first.toIdx;
        if (span > 2)
        {
            const bool hasTritoneRes = std::any_of (it->second.begin(), it->second.end(),
                                                    [] (const VoiceLeadingConnection& c) { return c.isTritoneResolution(); });
            if (! hasTritoneRes)
            {
                it = genGroups.erase (it);
                continue;
            }
        }
        ++it;
    }

    // トライトーンの2音が別々の世代で解決する場合（片方ずつの解決・世代をまたぐ解決）は、世代グループをまたいで別途リボンにする
    const auto splitResolutions = SplitResolution::collect (connections, chords);

    for (auto& entry : genGroups)
    {
        const int fromIdx = entry.first.fromIdx;
        const int toIdx   = entry.first.toIdx;

        if (fromIdx <= toIdx || fromIdx < 0 || toIdx < 0
            || static_cast<size_t> (fromIdx) >= chords.size()
            || static_cast<size_t> (toIdx)   >= chords.size())
        {
            continue;
        }

        const auto& fromChord = chords[static_cast<size_t> (fromIdx)];
        const auto& toChord   = chords[static_cast<size_t> (toIdx)];
        // 接続が1本だけでも、単音への収束リボン（トライトーンペア -> 単音）が成立し得るため 2 本未満でも通す
        if (fromChord.isEmpty() || toChord.isEmpty() || entry.second.empty())
            continue;

        drawTransitionSurfaces (g, fromChord, toChord, fromIdx, toIdx, entry.second, splitResolutions);
    }

    // 世代をまたぐリボンは、通常のリボンの上に重ねる
    drawSplitResolutionSurfaces (g, chords, splitResolutions);
}

void VloomAudioProcessorEditor::drawTransitionSurfaces (
    juce::Graphics& g,
    const ChordEvent& fromChord,
    const ChordEvent& toChord,
    int fromIdx,
    int toIdx,
    std::vector<VoiceLeadingConnection>& rawGroup,
    const std::vector<SplitResolution::Resolution>& splitResolutions)
{
    const bool isLatestTransition = (toIdx == 0);
    const float toZ = isLatestTransition ? 0.0f : toChord.zPosition;
    const float genDamp = generationDamping (fromIdx, toIdx, toZ);
    if (genDamp <= 0.01f)
        return;

    IntervalSurface::TransitionContext ctx;
    ctx.fromIdx = fromIdx;
    ctx.fromZ = fromChord.zPosition;
    ctx.toZ   = toZ;
    ctx.genDamp = genDamp;
    ctx.fromAlpha = fromChord.alpha;
    ctx.toAlpha   = isLatestTransition ? 1.0f : toChord.alpha;
    ctx.isLatestTransition = isLatestTransition;
    ctx.growthProgress = isLatestTransition ? easeOutDecelerate (latestTransitionGrowth) : 1.0f;
    ctx.retractProgress = fromChord.isRetiring ? easeInOutSmooth (fromChord.retireProgress) : 0.0f;

    const bool tritoneOnly = (fromIdx - toIdx) > 2;
    const auto claimedPairs = drawPairSurfaces (g, ctx, fromChord, toChord, rawGroup, tritoneOnly);
    drawConvergenceSurfaces (g, ctx, fromChord, toChord, rawGroup, splitResolutions, claimedPairs);
}

// 2本の主要声部スレッドで作るリボン（コード辺 -> コード辺）
std::vector<std::pair<int, int>> VloomAudioProcessorEditor::drawPairSurfaces (
    juce::Graphics& g,
    const IntervalSurface::TransitionContext& ctx,
    const ChordEvent& fromChord,
    const ChordEvent& toChord,
    std::vector<VoiceLeadingConnection>& rawGroup,
    bool tritoneOnly)
{
    std::vector<std::pair<int, int>> claimedPairs;

    const auto primaryThreads = selectPrimaryThreads (rawGroup);
    if (primaryThreads.size() < 2)
        return claimedPairs;

    auto surfaces = collectSurfaceCandidates (primaryThreads, fromChord, toChord, ctx.fromZ, ctx.toZ, projection);
    if (tritoneOnly)
    {
        surfaces.erase (std::remove_if (surfaces.begin(), surfaces.end(),
                                        [] (const IntervalSurface::Candidate& s) { return ! s.isTritoneEvent; }),
                        surfaces.end());
    }
    if (surfaces.empty())
        return claimedPairs;

    dropRedundantWrapSurface (surfaces, fromChord);

    // トライトーン解決面が他の面の上に鮮やかに乗るよう最後に描画
    std::stable_sort (surfaces.begin(), surfaces.end(),
                      [] (const IntervalSurface::Candidate& lhs, const IntervalSurface::Candidate& rhs)
                      {
                          return static_cast<int> (lhs.isTritoneEvent) < static_cast<int> (rhs.isTritoneEvent);
                      });

    for (const auto& surf : surfaces)
    {
        const auto& connA = primaryThreads[surf.idxA];
        const auto& connB = primaryThreads[surf.idxB];

        const IntervalSurface::Style style = makeSurfaceStyle (ctx,
                                                               getIntervalColour (surf.distFrom, 1.0f),
                                                               getIntervalColour (surf.distTo,   1.0f),
                                                               surf.isTritoneEvent ? 0.55f : 0.22f,
                                                               peakSurfaceOpacity (surf, ctx.toZ));
        if (style.opacityFrom < 0.004f && style.opacityTo < 0.004f)
            continue;

        const IntervalSurface::Quad quad {
            projection.projectCircleIndex (connA.fromCircleIndex, ctx.fromZ, 1.0f),
            projection.projectCircleIndex (connB.fromCircleIndex, ctx.fromZ, 1.0f),
            projection.projectCircleIndex (connA.toCircleIndex,   ctx.toZ,   1.0f),
            projection.projectCircleIndex (connB.toCircleIndex,   ctx.toZ,   1.0f)
        };

        if (ctx.retractProgress > 0.001f || ctx.growthProgress < 0.999f)
        {
            IntervalSurface::Quad slicedQuad;
            IntervalSurface::Style slicedStyle;
            if (sliceQuadByRange (quad, style, ctx.retractProgress, ctx.growthProgress, slicedQuad, slicedStyle))
                drawIntervalSurface (g, slicedStyle, slicedQuad);
        }
        else
        {
            drawIntervalSurface (g, style, quad);
        }
        claimedPairs.push_back (normalizePair (connA.fromCircleIndex, connB.fromCircleIndex));

        // 縁線の色馴染みは伸長途中でちらつかないよう完了後のスタイルを参照する
        recordSurfaceLineTint (connA, style);
        recordSurfaceLineTint (connB, style);
    }

    return claimedPairs;
}

// 始点のトライトーンペアが、終点の1音へ収束するリボン（三角形：トライトーン -> 1音）
// 例: B+F -> C、G7 -> C（単音終点）、または複数音終点でも片側のみトライトーン解決する／2音が同音へ合流する場合
void VloomAudioProcessorEditor::drawConvergenceSurfaces (
    juce::Graphics& g,
    const IntervalSurface::TransitionContext& ctx,
    const ChordEvent& fromChord,
    const ChordEvent& toChord,
    const std::vector<VoiceLeadingConnection>& rawGroup,
    const std::vector<SplitResolution::Resolution>& splitResolutions,
    const std::vector<std::pair<int, int>>& claimedPairs)
{
    const auto ribbons = collectConvergenceRibbons (rawGroup, fromChord, toChord, ctx.fromIdx, splitResolutions, claimedPairs);
    if (ribbons.empty())
        return;

    // トライトーン面と同じ基準の濃さから、完全な解決（3度など）ではない分だけ抑える
    const IntervalSurface::Candidate tritoneRef { 0, 0, 6, 0, true, true };
    const float peakOpacity = peakSurfaceOpacity (tritoneRef, ctx.toZ) * kConvergenceOpacityScale;

    const IntervalSurface::Style style = makeSurfaceStyle (ctx,
                                                           getIntervalColour (6, 1.0f),  // 緊張（トライトーン）
                                                           getIntervalColour (0, 1.0f),  // 1音への収束（同音）
                                                           0.55f,
                                                           peakOpacity);
    if (style.opacityFrom < 0.004f && style.opacityTo < 0.004f)
        return;

    for (const auto& ribbon : ribbons)
    {
        const juce::Point<float> convergencePoint = projection.projectCircleIndex (ribbon.targetCircleIndex, ctx.toZ, 1.0f);
        const IntervalSurface::Quad quad {
            projection.projectCircleIndex (ribbon.fromPair.first,  ctx.fromZ, 1.0f),
            projection.projectCircleIndex (ribbon.fromPair.second, ctx.fromZ, 1.0f),
            convergencePoint,
            convergencePoint
        };

        if (ctx.retractProgress > 0.001f || ctx.growthProgress < 0.999f)
        {
            IntervalSurface::Quad slicedQuad;
            IntervalSurface::Style slicedStyle;
            if (sliceQuadByRange (quad, style, ctx.retractProgress, ctx.growthProgress, slicedQuad, slicedStyle))
                drawIntervalSurface (g, slicedStyle, slicedQuad);
        }
        else
        {
            drawIntervalSurface (g, style, quad);
        }

        for (const auto& thread : ribbon.threads)
            recordSurfaceLineTint (thread, style);
    }
}

// トライトーンの2音が別々の世代で解決するリボン（トライトーンペア -> 各音の解決先）
// 例: B+F -> C -> C+E では、B は1世代先の C へ、F は2世代先の E へ解決する。
// 先に解決した声部（B->C）が、その後も手前の世代まで続く（C->C）場合は、リボンの縁もその声部に沿って伸ばし、
// 手前の辺が最新コードの C-E で平らになる多角形（B・F・E・手前の C・奥の C の五角形）にする。
// 声部を手前の世代まで辿れない場合は、解決先の2点が異なる奥行きにある、ねじれた四角形のままにする
void VloomAudioProcessorEditor::drawSplitResolutionSurfaces (
    juce::Graphics& g,
    const std::deque<ChordEvent>& chords,
    const std::vector<SplitResolution::Resolution>& splitResolutions)
{
    // 解決先のコードの Z 位置とアルファ（最新コードは Z = 0、アルファ = 1）
    auto zOf     = [&] (int idx) noexcept { return (idx == 0) ? 0.0f : chords[static_cast<size_t> (idx)].zPosition; };
    auto alphaOf = [&] (int idx) noexcept { return (idx == 0) ? 1.0f : chords[static_cast<size_t> (idx)].alpha; };

    for (const auto& split : splitResolutions)
    {
        const int earlyGen = split.early.toGenerationIndex;
        const int lateGen  = split.late.toGenerationIndex;
        const auto& fromChord = chords[static_cast<size_t> (split.fromIdx)];
        const bool followsEarlyVoice = (split.earlyChain.size() >= 2);

        const float dampEarly = generationDamping (split.fromIdx, earlyGen, zOf (earlyGen));
        const float dampLate  = generationDamping (split.fromIdx, lateGen,  zOf (lateGen));
        if (std::max (dampEarly, dampLate) <= 0.01f)
            continue;

        IntervalSurface::TransitionContext ctx;
        ctx.fromIdx = split.fromIdx;
        ctx.fromZ = fromChord.zPosition;
        ctx.fromAlpha = fromChord.alpha;
        ctx.isLatestTransition = (lateGen == 0);
        ctx.growthProgress = ctx.isLatestTransition ? easeOutDecelerate (latestTransitionGrowth) : 1.0f;
        ctx.retractProgress = fromChord.isRetiring ? easeInOutSmooth (fromChord.retireProgress) : 0.0f;
        if (followsEarlyVoice)
        {
            // 手前の辺は、後から解決する声部の世代にそろう
            ctx.toZ       = zOf (lateGen);
            ctx.genDamp   = dampLate;
            ctx.toAlpha   = alphaOf (lateGen);
        }
        else
        {
            ctx.toZ       = 0.5f * (zOf (earlyGen) + zOf (lateGen));
            ctx.genDamp   = 0.5f * (dampEarly + dampLate);
            ctx.toAlpha   = 0.5f * (alphaOf (earlyGen) + alphaOf (lateGen));
        }

        // 先に解決した声部の、手前側の端点（辿れた場合は後から解決する声部と同じ世代、辿れない場合は解決先そのもの）
        const SplitResolution::Node earlyEnd = followsEarlyVoice
            ? split.earlyChain.back()
            : SplitResolution::Node { earlyGen, split.early.toCircleIndex };

        // 解決先の2音の間隔の色（C-E なら長3度）。同音ならスカイブルー
        const int resolvedDist = ChordEvent::circleDistance (earlyEnd.circle, split.late.toCircleIndex);
        const IntervalSurface::Candidate tritoneRef { 0, 0, 6, resolvedDist, true, true };
        const IntervalSurface::Style style = makeSurfaceStyle (ctx,
                                                               getIntervalColour (6, 1.0f),
                                                               getIntervalColour (resolvedDist, 1.0f),
                                                               0.55f,
                                                               peakSurfaceOpacity (tritoneRef, ctx.toZ));
        if (style.opacityFrom < 0.004f && style.opacityTo < 0.004f)
            continue;

        IntervalSurface::Quad quad {
            projection.projectCircleIndex (split.early.fromCircleIndex, ctx.fromZ,        1.0f),
            projection.projectCircleIndex (split.late.fromCircleIndex,  ctx.fromZ,        1.0f),
            projection.projectCircleIndex (earlyEnd.circle,             zOf (earlyEnd.gen), 1.0f),
            projection.projectCircleIndex (split.late.toCircleIndex,    zOf (lateGen),    1.0f)
        };

        // 経路の途中の点（末尾は手前の辺の端点なので含めない）を、先に解決した声部の縁の経由点にする
        if (followsEarlyVoice)
        {
            for (size_t i = 0; i + 1 < split.earlyChain.size(); ++i)
            {
                const auto& node = split.earlyChain[i];
                quad.waypointsA.push_back (projection.projectCircleIndex (node.circle, zOf (node.gen), 1.0f));
            }
        }

        if (ctx.retractProgress > 0.001f || ctx.growthProgress < 0.999f)
        {
            IntervalSurface::Quad slicedQuad;
            IntervalSurface::Style slicedStyle;
            if (sliceQuadByRange (quad, style, ctx.retractProgress, ctx.growthProgress, slicedQuad, slicedStyle))
                drawIntervalSurface (g, slicedStyle, slicedQuad);
        }
        else
        {
            drawIntervalSurface (g, style, quad);
        }

        recordSurfaceLineTint (split.early, style);
        recordSurfaceLineTint (split.late, style);
    }
}

void VloomAudioProcessorEditor::recordSurfaceLineTint (
    const VoiceLeadingConnection& conn,
    const IntervalSurface::Style& style)
{
    const IntervalSurface::ThreadKey key { conn.fromGenerationIndex, conn.toGenerationIndex,
                                           conn.fromCircleIndex,     conn.toCircleIndex };
    const float visibility = style.opacityFrom + style.opacityTo;

    // 複数のリボンに接する線は、最も見えやすいリボンの色に合わせる
    const auto existing = surfaceLineTints.find (key);
    if (existing != surfaceLineTints.end() && existing->second.visibility >= visibility)
        return;

    surfaceLineTints[key] = { style.colFrom, style.colTo, visibility };
}

// 継ぎ目ゼロ（Zero-Seam）連続ベクター光膜描画
// 1) 反行トライトーン等で声部線が交差する場合は、厳密な交点 X で2つの凸三角形へ分割
// 2) コード辺同士が交差する特殊な回転ケースも、自己交差なしに2三角形へ分割
// 3) 非交差面は単一の連続4頂点パスとして一括描画（分割筋・葉脈ゼロ）
void VloomAudioProcessorEditor::drawIntervalSurface (
    juce::Graphics& g,
    const IntervalSurface::Style& style,
    const IntervalSurface::Quad& quad)
{
    juce::Point<float> crossPt;
    float ta = 0.5f, tb = 0.5f;

    // 声部Aの縁が経由点を持つ場合、声部Bの線と交差し得るのは、その最初の線分
    const juce::Point<float> firstA = quad.waypointsA.empty() ? quad.toA : quad.waypointsA.front();

    if (IntervalSurface::findSegmentIntersection (quad.fromA, firstA, quad.fromB, quad.toB, crossPt, ta, tb))
        fillCrossedVoiceSurface (g, style, quad, crossPt, ta, tb);
    else if (IntervalSurface::findSegmentIntersection (quad.fromA, quad.fromB, quad.toA, quad.toB, crossPt, ta, tb))
        fillCrossedChordEdgeSurface (g, style, quad, crossPt);
    else
        fillConvexSurface (g, style, quad);
}

void VloomAudioProcessorEditor::fillCrossedVoiceSurface (
    juce::Graphics& g,
    const IntervalSurface::Style& style,
    const IntervalSurface::Quad& quad,
    juce::Point<float> crossPt,
    float ta,
    float tb)
{
    const float tCross = juce::jlimit (0.15f, 0.85f, 0.5f * (ta + tb));
    const float alphaCross = (style.opacityFrom + (style.opacityTo - style.opacityFrom) * tCross) * 0.88f;

    // Lobe 1: 始点コード辺 (fromA - fromB) から交点 X へ収束する三角形
    juce::Path lobeFrom;
    lobeFrom.startNewSubPath (quad.fromA);
    lobeFrom.lineTo (quad.fromB);
    lobeFrom.lineTo (crossPt);
    lobeFrom.closeSubPath();

    const juce::Point<float> footFrom = IntervalSurface::projectPointToLine (crossPt, quad.fromA, quad.fromB);

    IntervalSurface::AuroraFill fillFrom;
    fillFrom.axisStart  = footFrom;
    fillFrom.axisEnd    = crossPt;
    fillFrom.tStart     = 0.0f;
    fillFrom.tEnd       = tCross;
    fillFrom.alphaStart = style.opacityFrom;
    fillFrom.alphaEnd   = alphaCross;
    fillFrom.sheenCenter = (quad.fromA + quad.fromB + crossPt) * (1.0f / 3.0f);
    fillFrom.sheenRadius = 0.52f * std::max (quad.fromA.getDistanceFrom (quad.fromB),
                                             footFrom.getDistanceFrom (crossPt));
    fillFrom.tMid       = 0.5f * tCross;
    fillSurfaceWithAurora (g, style, lobeFrom, fillFrom);

    // Lobe 2: 交点 X から終点コード辺 (toB - toA) へ開く図形（経由点がなければ三角形、あれば経由点を含む多角形）
    juce::Path lobeTo;
    lobeTo.startNewSubPath (crossPt);
    lobeTo.lineTo (quad.toB);
    lobeTo.lineTo (quad.toA);
    for (auto it = quad.waypointsA.rbegin(); it != quad.waypointsA.rend(); ++it)
        lobeTo.lineTo (*it);
    lobeTo.closeSubPath();

    juce::Point<float> lobeToVertexSum = crossPt + quad.toA + quad.toB;
    for (const auto& waypoint : quad.waypointsA)
        lobeToVertexSum += waypoint;
    const float lobeToVertexCount = 3.0f + static_cast<float> (quad.waypointsA.size());

    const juce::Point<float> footTo = IntervalSurface::projectPointToLine (crossPt, quad.toA, quad.toB);

    IntervalSurface::AuroraFill fillTo;
    fillTo.axisStart  = crossPt;
    fillTo.axisEnd    = footTo;
    fillTo.tStart     = tCross;
    fillTo.tEnd       = 1.0f;
    fillTo.alphaStart = alphaCross;
    fillTo.alphaEnd   = style.opacityTo;
    fillTo.sheenCenter = lobeToVertexSum * (1.0f / lobeToVertexCount);
    fillTo.sheenRadius = 0.52f * std::max (quad.toA.getDistanceFrom (quad.toB),
                                           footTo.getDistanceFrom (crossPt));
    fillTo.tMid       = 0.5f * (tCross + 1.0f);
    fillSurfaceWithAurora (g, style, lobeTo, fillTo);
}

void VloomAudioProcessorEditor::fillCrossedChordEdgeSurface (
    juce::Graphics& g,
    const IntervalSurface::Style& style,
    const IntervalSurface::Quad& quad,
    juce::Point<float> crossPt)
{
    // 声部線A（fromA→toA）側と声部線B（fromB→toB）側の2三角形に分け、それぞれ声部線に沿って塗る
    auto fillVoiceTriangle = [&] (juce::Point<float> from,
                                  juce::Point<float> to,
                                  bool crossPointFirst)
    {
        juce::Path tri;
        if (crossPointFirst)
        {
            tri.startNewSubPath (crossPt);
            tri.lineTo (from);
            tri.lineTo (to);
        }
        else
        {
            tri.startNewSubPath (from);
            tri.lineTo (crossPt);
            tri.lineTo (to);
        }
        tri.closeSubPath();

        IntervalSurface::AuroraFill fill;
        fill.axisStart   = from;
        fill.axisEnd     = to;
        fill.tStart      = 0.0f;
        fill.tEnd        = 1.0f;
        fill.alphaStart  = style.opacityFrom;
        fill.alphaEnd    = style.opacityTo;
        fill.sheenCenter = (from + crossPt + to) * (1.0f / 3.0f);
        fill.sheenRadius = 0.45f * from.getDistanceFrom (to);
        fill.tMid        = 0.5f;
        fillSurfaceWithAurora (g, style, tri, fill);
    };

    fillVoiceTriangle (quad.fromA, quad.toA, false);
    fillVoiceTriangle (quad.fromB, quad.toB, true);
}

void VloomAudioProcessorEditor::fillConvexSurface (
    juce::Graphics& g,
    const IntervalSurface::Style& style,
    const IntervalSurface::Quad& quad)
{
    // 非交差の凸図形：分割なしの単一パス＋両コード辺の平均法線軸グラデーションで滑らかに一括描画
    // （声部Aの縁が途中の世代を経由する場合は、その経由点を含む多角形）
    juce::Path quadPath;
    quadPath.startNewSubPath (quad.fromA);
    for (const auto& waypoint : quad.waypointsA)
        quadPath.lineTo (waypoint);
    quadPath.lineTo (quad.toA);
    quadPath.lineTo (quad.toB);
    quadPath.lineTo (quad.fromB);
    quadPath.closeSubPath();

    const juce::Point<float> midFrom  = (quad.fromA + quad.fromB) * 0.5f;
    const juce::Point<float> midTo    = (quad.toA + quad.toB) * 0.5f;
    const juce::Point<float> centroid = (midFrom + midTo) * 0.5f;
    const juce::Point<float> flowDir  = midTo - midFrom;

    // コード辺の法線（流れの向きに揃える）
    auto orientedEdgeNormal = [&] (juce::Point<float> e1, juce::Point<float> e2) noexcept -> juce::Point<float>
    {
        const juce::Point<float> edge = e2 - e1;
        const float len = edge.getDistanceFromOrigin();
        if (len < 1.0e-4f)
            return {};

        juce::Point<float> n (-edge.y / len, edge.x / len);
        if (n.x * flowDir.x + n.y * flowDir.y < 0.0f)
            n = -n;
        return n;
    };

    juce::Point<float> axisDir = orientedEdgeNormal (quad.fromA, quad.fromB)
                               + orientedEdgeNormal (quad.toA, quad.toB);
    const float axisLen = axisDir.getDistanceFromOrigin();
    if (axisLen > 1.0e-4f)
    {
        axisDir /= axisLen;
    }
    else
    {
        const float flowLen = flowDir.getDistanceFromOrigin();
        axisDir = (flowLen > 1.0e-4f) ? (flowDir / flowLen) : juce::Point<float> (0.0f, -1.0f);
    }

    const float sFrom = (midFrom.x - centroid.x) * axisDir.x + (midFrom.y - centroid.y) * axisDir.y;
    float sTo         = (midTo.x   - centroid.x) * axisDir.x + (midTo.y   - centroid.y) * axisDir.y;
    if (std::abs (sTo - sFrom) < 2.0f)
        sTo = sFrom + 2.0f;

    IntervalSurface::AuroraFill fill;
    fill.axisStart   = centroid + axisDir * sFrom;
    fill.axisEnd     = centroid + axisDir * sTo;
    fill.tStart      = 0.0f;
    fill.tEnd        = 1.0f;
    fill.alphaStart  = style.opacityFrom;
    fill.alphaEnd    = style.opacityTo;
    fill.sheenCenter = centroid;
    fill.sheenRadius = 0.52f * std::max (quad.fromA.getDistanceFrom (quad.toB),
                                         quad.fromB.getDistanceFrom (quad.toA));
    fill.tMid        = 0.5f;
    fillSurfaceWithAurora (g, style, quadPath, fill);
}

// リボン上の位置 tNorm（0=始点コード辺, 1=終点コード辺）での色：和声補間 → 空気遠近法
juce::Colour VloomAudioProcessorEditor::getSurfaceColour (
    const IntervalSurface::Style& style,
    float tNorm,
    float alpha) const
{
    const float clamped = juce::jlimit (0.0f, 1.0f, tNorm);
    const float zAtT = style.fromZ + (style.toZ - style.fromZ) * clamped;
    const juce::Colour harmonic = HarmonicColour::interpolate (style.colFrom, style.colTo, clamped);
    return applyAerialPerspective (harmonic, zAtT, juce::jlimit (0.0f, 1.0f, alpha), style.aerialResistance);
}

void VloomAudioProcessorEditor::fillSurfaceWithAurora (
    juce::Graphics& g,
    const IntervalSurface::Style& style,
    const juce::Path& shapePath,
    const IntervalSurface::AuroraFill& fill)
{
    const float attackImp = style.isLatestTransition ? chordAttackImpulse : 0.0f;
    const float surfaceAlphaBoost = 1.0f + 0.90f * attackImp;

    const juce::ColourGradient grad = makePerceptualGradient (
        fill.axisStart,
        fill.axisEnd,
        kGradientInnerStops,
        [&] (float frac)
        {
            const float tVal = fill.tStart + (fill.tEnd - fill.tStart) * frac;
            const float aVal = juce::jlimit (0.0f, 0.85f,
                                             (fill.alphaStart + (fill.alphaEnd - fill.alphaStart) * frac) * surfaceAlphaBoost);
            juce::Colour col = getSurfaceColour (style, tVal, aVal);
            if (attackImp > 0.001f)
                col = applyGlowImpulse (col, attackImp * 0.90f);
            return col;
        });

    g.setGradientFill (grad);
    g.fillPath (shapePath);

    // 分割線を一切作らずに同一パスへ柔らかなラジアル光沢を重ね、ガラス／オーロラ膜の透明感を出す（toZ が奥へ進むにつれ滑らかに減衰）
    const float sheenDepthFade = 1.0f - std::pow (juce::jlimit (0.0f, 1.0f, style.toZ), 1.45f);
    if (sheenDepthFade <= 0.01f || fill.sheenRadius <= 4.0f)
        return;

    const float sheenBoost = 1.0f + 1.50f * attackImp;
    const float glowFactor = getBackgroundGlowFactor();
    const float sheenAlpha = juce::jlimit (0.0f, 0.82f, kSheenAlphaScale * glowFactor * sheenDepthFade * sheenBoost * std::max (fill.alphaStart, fill.alphaEnd));
    if (sheenAlpha < 0.003f)
        return;

    const juce::Colour baseMidCol = getSurfaceColour (style, fill.tMid, 1.0f);
    const juce::Colour sheenMixTarget = activeTheme.isLight ? activeTheme.accent : juce::Colours::white;
    const juce::Colour midCol = applyGlowImpulse (
        HarmonicColour::interpolateLab (
            baseMidCol, sheenMixTarget, kSheenWhiteMix * (activeTheme.isLight ? 0.45f : 1.0f) * (1.0f - 0.70f * attackImp)),
        attackImp * 0.95f);
    const juce::Point<float> rimPt = fill.sheenCenter + juce::Point<float> (fill.sheenRadius, 0.0f);
    juce::ColourGradient radialSheen (
        midCol.withAlpha (sheenAlpha), fill.sheenCenter.x, fill.sheenCenter.y,
        midCol.withAlpha (0.0f),       rimPt.x,            rimPt.y,
        true);
    radialSheen.addColour (0.55, midCol.withAlpha (sheenAlpha * 0.42f));
    g.setGradientFill (radialSheen);
    g.fillPath (shapePath);
}

void VloomAudioProcessorEditor::drawSingleVoiceLeadingThread (
    juce::Graphics& g,
    const VoiceLeadingConnection& conn,
    float fromZ,
    float toZ,
    float fromAlpha,
    float toAlpha,
    bool isLatestTransition,
    float growthProgress,
    float retractProgress)
{
    const float s = juce::jlimit (0.0f, 1.0f, retractProgress);
    const float e = juce::jlimit (0.0f, 1.0f, growthProgress);
    if (e - s <= 0.002f)
        return;

    const bool isRetracting = (s > 0.001f);
    const bool isGrowing    = (e < 0.999f);
    const bool isSliced     = (isRetracting || isGrowing);

    const juce::Point<float> pFrom       = projection.projectCircleIndex (conn.fromCircleIndex, fromZ, 1.0f);
    const juce::Point<float> pTo         = projection.projectCircleIndex (conn.toCircleIndex,   toZ,   1.0f);
    const juce::Point<float> drawStartPt = isRetracting ? (pFrom + (pTo - pFrom) * s) : pFrom;
    const juce::Point<float> drawEndPt   = isGrowing    ? (pFrom + (pTo - pFrom) * e) : pTo;

    const float midZ = (fromZ + toZ) * 0.5f;
    // ベースラインは奥に行っても細くなりすぎないよう最小スケールを高めに確保
    const float minScale = conn.isBassLine() ? 0.50f : 0.35f;
    const float baseThickness = projection.getProjectedSize (pitchLine_thickness, midZ, minScale);

    float thicknessMultiplier = 1.0f;
    float alphaBoost = 1.0f;
    float aerialResistance = 0.0f;
    juce::Colour rawStartColour = activeTheme.pointNormal;
    juce::Colour rawEndColour   = activeTheme.pointNormal;

    // 他の遷移と同じ色体系（同音保持ならピボット系、移動なら五度圏距離に応じた調和カラー）を算出
    auto resolveMovementColours = [&] (juce::Colour& outStart, juce::Colour& outEnd)
    {
        if (conn.circleDistance == 0)
        {
            outStart = activeTheme.pivotStart;
            outEnd   = activeTheme.pivotEnd;
        }
        else
        {
            const int dist = juce::jlimit (1, 6, conn.circleDistance);
            outStart = activeTheme.intervalColours[static_cast<size_t> (dist)];
            outEnd   = HarmonicColour::interpolateLab (
                outStart, activeTheme.isLight ? activeTheme.pointRoot : juce::Colours::white, 0.16f);
        }
    };

    switch (conn.type)
    {
        case VoiceLeadingConnection::Type::BassLine:
        {
            // ルート音（ベースライン）の遷移色は他の遷移と同じ色体系に揃え、
            // 「線の厚み」と「空気遠近への減衰耐性」で進行の骨格を表現する（太すぎずスマートに引き締め）
            thicknessMultiplier = isLatestTransition ? 1.40f : 1.22f;
            alphaBoost = isLatestTransition ? 1.05f : 1.25f;
            aerialResistance = 0.38f;
            resolveMovementColours (rawStartColour, rawEndColour);
            break;
        }
        case VoiceLeadingConnection::Type::PivotNote:
        {
            // 共通音の保持は平行に伸びるクリーンなエレクトリックシアンの光軸
            thicknessMultiplier = isLatestTransition ? 0.92f : 0.72f;
            alphaBoost = 0.90f;
            aerialResistance = 0.10f;
            rawStartColour = activeTheme.pivotStart;
            rawEndColour   = activeTheme.pivotEnd;
            break;
        }
        case VoiceLeadingConnection::Type::TritoneResolution:
        {
            // トライトーン解決の色は他の声部と同じく五度圏の移動距離の色に統一する（緊張→解決の色はリボン側で表現）
            // 霧の奥でも解決の軌跡が微かに発光し続けるよう高い空気遠近耐性を持たせる
            thicknessMultiplier = isLatestTransition ? 1.35f : 1.15f;
            alphaBoost = 1.20f;
            aerialResistance = 0.62f;
            resolveMovementColours (rawStartColour, rawEndColour);
            break;
        }
        case VoiceLeadingConnection::Type::Stepwise:
        {
            // 半音・全音の近接移動は五度圏距離に応じた鮮やかな調和カラー
            thicknessMultiplier = isLatestTransition ? 0.95f : 0.75f;
            alphaBoost = 1.0f;
            aerialResistance = (conn.circleDistance >= 5) ? 0.30f : 0.0f;
            resolveMovementColours (rawStartColour, rawEndColour);
            break;
        }
        case VoiceLeadingConnection::Type::Converged:
        {
            // 合流ラインは少し繊細な線幅で解決先へ吸い込まれるように描画
            thicknessMultiplier = isLatestTransition ? 0.80f : 0.60f;
            alphaBoost = 0.80f;
            aerialResistance = 0.0f;
            const int dist = juce::jlimit (1, 6, conn.circleDistance > 0 ? conn.circleDistance : 2);
            rawStartColour = activeTheme.intervalColours[static_cast<size_t> (dist)];
            rawEndColour   = HarmonicColour::interpolateLab (activeTheme.pointNormal, rawStartColour, 0.4f);
            break;
        }
    }

    // 世代スキップ接続（span >= 2）は中間層の視認性を損なわないよう、やや繊細で洗練された線幅にする
    if (conn.isSkippedGeneration())
    {
        thicknessMultiplier *= (conn.generationSpan == 2) ? 0.88f : 0.80f;
        aerialResistance = std::max (aerialResistance, 0.22f);
    }

    // リボンの縁になっている声部線は、リボンの始点側・終点側の色をわずかに混ぜて、リボンと馴染ませる
    // （声部自身の色が主のまま。リボンに接しない線は変化しない）
    const auto tint = surfaceLineTints.find ({ conn.fromGenerationIndex, conn.toGenerationIndex,
                                               conn.fromCircleIndex,     conn.toCircleIndex });
    if (tint != surfaceLineTints.end())
    {
        rawStartColour = HarmonicColour::interpolateLab (rawStartColour, tint->second.colFrom, kLineRibbonTintMix);
        rawEndColour   = HarmonicColour::interpolateLab (rawEndColour,   tint->second.colTo,   kLineRibbonTintMix);
    }

    const float attackImp = isLatestTransition ? chordAttackImpulse : 0.0f;
    if (attackImp > 0.001f)
    {
        rawStartColour = applyGlowImpulse (rawStartColour, attackImp * 0.90f);
        rawEndColour   = applyGlowImpulse (rawEndColour,   attackImp * 0.90f);
    }

    const float attackAlphaBoost = 1.0f + 0.45f * attackImp;
    const float finalFromAlpha = juce::jlimit (0.0f, 1.0f, fromAlpha * alphaBoost * attackAlphaBoost);
    const float finalToAlpha   = juce::jlimit (0.0f, 1.0f, toAlpha   * alphaBoost * attackAlphaBoost);
    const float strokeWidth    = std::max (0.75f, baseThickness * thicknessMultiplier * (1.0f + 0.34f * attackImp));

    // 始点（奥 fromZ）から終点（手前 toZ）へ OKLCH 補間＋深度に応じた空気遠近法を事前サンプルし、
    // 多層ブルーム全体で同じ知覚グラデーションを共有する
    constexpr int kThreadTotalStops = kGradientInnerStops + 2;
    std::array<juce::Colour, kThreadTotalStops> threadBaseColours;
    for (int i = 0; i < kThreadTotalStops; ++i)
    {
        const float frac = static_cast<float> (i) / static_cast<float> (kThreadTotalStops - 1);
        const float zAtT = fromZ + (toZ - fromZ) * frac;
        const juce::Colour colAtT = HarmonicColour::interpolate (rawStartColour, rawEndColour, frac);
        threadBaseColours[static_cast<size_t> (i)] = applyAerialPerspective (colAtT, zAtT, 1.0f, aerialResistance);
    }

    const juce::Line<float> line (drawStartPt, drawEndPt);

    // =========================================================================
    // 多層ブルーム（Multi-layer Bloom）＋ 被写界深度（Depth of Field）レンダリング
    // 奥ほどシャープな芯（Core）を溶かし、太く柔らかい拡散光（Halo）の比率を高めてレンズボケを表現する
    // =========================================================================
    const float fromBlur = getDepthOfFieldBlurFactor (fromZ);
    const float toBlur   = getDepthOfFieldBlurFactor (toZ);
    const float avgBlur  = 0.5f * (fromBlur + toBlur);

    auto drawGradientLayer = [&] (float width, float fromAlphaScale, float toAlphaScale)
    {
        const float aFrom = finalFromAlpha * fromAlphaScale;
        const float aTo   = finalToAlpha   * toAlphaScale;
        const juce::ColourGradient grad = makePerceptualGradient (
            drawStartPt,
            drawEndPt,
            kGradientInnerStops,
            [&] (float frac)
            {
                const float scaledFrac = isSliced ? (s + (e - s) * frac) : frac;
                const int idx = juce::jlimit (0, kThreadTotalStops - 1,
                                              static_cast<int> (std::lround (scaledFrac * static_cast<float> (kThreadTotalStops - 1))));
                const float retractFade = isRetracting
                    ? (juce::jlimit (0.0f, 1.0f, frac * 3.5f) * (1.0f - s * s))
                    : 1.0f;
                const float alphaAtT = (aFrom + (aTo - aFrom) * scaledFrac) * retractFade;
                return threadBaseColours[static_cast<size_t> (idx)].withMultipliedAlpha (alphaAtT);
            });
        g.setGradientFill (grad);
        g.drawLine (line, width);
    };

    const float glowFactor = getBackgroundGlowFactor();

    if (glowFactor > 0.01f)
    {
        // Layer 1: 最外層ロングテール裾野（大気中に広がる極めて淡い超広域オーラ）
        // 中心から外側へ向けて幅が指数的・幾何級数的に広がる比率を維持したまま、全体をスマートに縮小
        const float wideTailWidth = strokeWidth * (conn.isBassLine() ? 5.2f : 4.5f) * (1.0f + avgBlur * 0.70f);
        drawGradientLayer (wideTailWidth,
                           (0.065f + fromBlur * 0.055f) * glowFactor,
                           (0.085f + toBlur * 0.050f) * glowFactor);

        // Layer 2: 外層ソフトハロー（ロングテールの中間裾野を滑らかに繋ぐ柔らかい光彩）
        const float haloWidth = strokeWidth * (conn.isBassLine() ? 2.8f : 2.4f) * (1.0f + avgBlur * 0.55f);
        drawGradientLayer (haloWidth,
                           (0.15f + fromBlur * 0.11f) * glowFactor,
                           (0.19f + toBlur * 0.09f) * glowFactor);

        // Layer 3: 中間層ソフトガウスローブ（ボケの中核を担う充実した光帯）
        const float bloomWidth = strokeWidth * (conn.isBassLine() ? 1.55f : 1.35f) * (1.0f + avgBlur * 0.38f);
        drawGradientLayer (bloomWidth,
                           (0.36f + fromBlur * 0.08f) * glowFactor,
                           (0.44f + toBlur * 0.07f) * glowFactor);
    }

    // Layer 4: メインのカラー線（明背景では滲みのないクリーンな線幅に整える）
    const float mainLineWidth = (glowFactor > 0.01f)
        ? (strokeWidth * 0.75f * (1.0f + avgBlur * 0.15f))
        : (strokeWidth * 0.88f);
    drawGradientLayer (mainLineWidth,
                       0.85f * (1.0f - fromBlur * (glowFactor > 0.01f ? 0.45f : 0.25f)),
                       0.95f * (1.0f - toBlur   * (glowFactor > 0.01f ? 0.45f : 0.25f)));

    // Layer 5: 中心高エネルギーコア（手前はシャープなピントの芯、奥に行くほどボケて消失する）
    const float coreWidth = std::max (0.6f, strokeWidth * 0.30f);
    const float fromFog = getAerialFogFactor (fromZ, aerialResistance);
    const float toFog   = getAerialFogFactor (toZ,   aerialResistance);
    const float fromCoreSharpness = std::max (0.04f, 1.0f - fromBlur * 0.88f);
    const float toCoreSharpness   = std::max (0.04f, 1.0f - toBlur   * 0.88f);

    // 芯線の白飛びを抑え、元の色彩（調和カラー）の深みを主体に残す上品なハイライト（ライト背景では白混色を避け鮮明さを保つ）
    const juce::Colour coreRawStart = activeTheme.isLight
        ? applyGlowImpulse (rawStartColour, attackImp * 0.45f)
        : applyGlowImpulse (
            HarmonicColour::interpolateLab (
                rawStartColour, juce::Colours::white, 0.28f * (1.0f - fromFog * 0.6f)),
            attackImp * 0.45f);
    const juce::Colour coreRawEnd = activeTheme.isLight
        ? applyGlowImpulse (rawEndColour, attackImp * 0.45f)
        : applyGlowImpulse (
            HarmonicColour::interpolateLab (
                rawEndColour, juce::Colours::white, 0.30f * (1.0f - toFog * 0.6f)),
            attackImp * 0.45f);
    const float coreAlphaFrom = juce::jlimit (0.0f, 1.0f, finalFromAlpha * (0.82f + 0.18f * attackImp) * fromCoreSharpness);
    const float coreAlphaTo   = juce::jlimit (0.0f, 1.0f, finalToAlpha   * (0.90f + 0.10f * attackImp) * toCoreSharpness);

    const juce::ColourGradient coreGrad = makePerceptualGradient (
        drawStartPt,
        drawEndPt,
        kGradientInnerStops,
        [&] (float frac)
        {
            const float scaledFrac = isSliced ? (s + (e - s) * frac) : frac;
            const float zAtT = fromZ + (toZ - fromZ) * scaledFrac;
            const float retractFade = isRetracting
                ? (juce::jlimit (0.0f, 1.0f, frac * 3.5f) * (1.0f - s * s))
                : 1.0f;
            const float alphaAtT = (coreAlphaFrom + (coreAlphaTo - coreAlphaFrom) * scaledFrac) * retractFade;
            const juce::Colour colAtT = HarmonicColour::interpolate (coreRawStart, coreRawEnd, scaledFrac);
            return applyAerialPerspective (colAtT, zAtT, alphaAtT, aerialResistance);
        });
    g.setGradientFill (coreGrad);
    g.drawLine (line, coreWidth);

    // Layer 6: 端点（音ノードとの接続部／伸長中は先端）の結合グロー
    if (isLatestTransition && glowFactor > 0.01f)
    {
        const float dotGlowRadius = strokeWidth * (1.35f + 0.45f * attackImp);
        const int tipIdx = isGrowing
            ? juce::jlimit (0, kThreadTotalStops - 1,
                            static_cast<int> (std::lround (e * static_cast<float> (kThreadTotalStops - 1))))
            : (kThreadTotalStops - 1);
        const float tipAlpha = isGrowing
            ? (finalFromAlpha + (finalToAlpha - finalFromAlpha) * e)
            : finalToAlpha;
        const float dotGlowAlpha = juce::jlimit (0.0f, 1.0f, tipAlpha * (0.32f + 0.42f * attackImp) * glowFactor);
        g.setColour (threadBaseColours[static_cast<size_t> (tipIdx)].withMultipliedAlpha (dotGlowAlpha));
        g.fillEllipse (drawEndPt.x - dotGlowRadius, drawEndPt.y - dotGlowRadius, dotGlowRadius * 2.0f, dotGlowRadius * 2.0f);
    }
}

juce::String VloomAudioProcessorEditor::getNoteNameForCircleIndex (int circleIdx) const
{
    const int normIdx = ((circleIdx % 12) + 12) % 12;
    if (projection.getLayoutMode() == PerspectiveProjection::LayoutMode::Chromatic)
    {
        const int pitchClass = PerspectiveProjection::circleIndexToDisplaySlot (
            normIdx, PerspectiveProjection::LayoutMode::Chromatic);
        return chromaticNoteNames[static_cast<size_t> (pitchClass)];
    }

    return circleNoteNames[normIdx];
}

juce::Colour VloomAudioProcessorEditor::applyGlowImpulse (juce::Colour base, float impulse) const noexcept
{
    const float imp = juce::jlimit (0.0f, 1.0f, impulse);
    if (imp <= 0.001f)
        return base;

    HarmonicColour::OkLab lab = HarmonicColour::toOkLab (base);
    if (activeTheme.isLight)
    {
        // ライト背景では黒ずみを防ぐため明度変化をごく控えめにし、彩度だけ上品に押し出す
        lab.L = std::min (lab.L, std::max (0.28f, lab.L - 0.05f * imp));
        const float chromaBoost = 1.0f + 0.25f * imp;
        lab.a *= chromaBoost;
        lab.b *= chromaBoost;
    }
    else
    {
        // 白飛びさせず、元の色相・彩度を押し出しながら明度を上げる
        lab.L = std::max (lab.L, std::min (0.90f, lab.L + 0.18f * imp));
        const float chromaBoost = 1.0f + 0.55f * imp;
        lab.a *= chromaBoost;
        lab.b *= chromaBoost;
    }
    return HarmonicColour::fromOkLab (lab, base.getFloatAlpha());
}

namespace
{
    void drawRadialGlow (juce::Graphics& g,
                         juce::Point<float> center,
                         float radius,
                         juce::Colour baseColour,
                         float innerAlpha,
                         float midAlpha)
    {
        juce::ColourGradient glow (
            baseColour.withAlpha (innerAlpha), center.x, center.y,
            baseColour.withAlpha (0.0f),       center.x + radius, center.y,
            true);
        glow.addColour (0.45, baseColour.withAlpha (midAlpha));
        g.setGradientFill (glow);
        g.fillEllipse (center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
    }

    // 加算合成風の白熱コア色を生成（外側ハローの彩度は維持し、高エネルギー中心部のみ白熱クリップさせる）
    juce::Colour makeIncandescentCoreColour (juce::Colour vivid, float heat) noexcept
    {
        const float h = juce::jlimit (0.0f, 1.0f, heat);
        if (h <= 0.001f)
            return vivid;

        HarmonicColour::OkLab lab = HarmonicColour::toOkLab (vivid);
        lab.L = juce::jlimit (0.0f, 0.99f, lab.L + (0.99f - lab.L) * (0.42f + 0.52f * h));
        const float chromaFade = 1.0f - 0.72f * h * h;
        lab.a *= chromaFade;
        lab.b *= chromaFade;
        return HarmonicColour::fromOkLab (lab, vivid.getFloatAlpha());
    }

    // 逆二乗則に近い多段階減衰の加算風ポイントフレア（暗い背景に白膜を張らず光源周囲のみ発光）
    void drawAdditiveRadialFlare (juce::Graphics& g,
                                  juce::Point<float> center,
                                  float radius,
                                  juce::Colour vividColour,
                                  float intensity)
    {
        if (radius <= 0.5f || intensity <= 0.002f)
            return;

        const juce::Colour coreHot = makeIncandescentCoreColour (vividColour, juce::jlimit (0.0f, 1.0f, 0.78f * intensity));
        const juce::Colour midBright = makeIncandescentCoreColour (vividColour, juce::jlimit (0.0f, 1.0f, 0.32f * intensity));

        juce::ColourGradient flare (
            coreHot.withAlpha (juce::jlimit (0.0f, 0.92f, 0.74f * intensity)), center.x, center.y,
            vividColour.withAlpha (0.0f), center.x + radius, center.y,
            true);
        flare.addColour (0.16, midBright.withAlpha (juce::jlimit (0.0f, 0.65f, 0.44f * intensity)));
        flare.addColour (0.42, vividColour.withAlpha (juce::jlimit (0.0f, 0.32f, 0.19f * intensity)));
        flare.addColour (0.72, vividColour.withAlpha (juce::jlimit (0.0f, 0.12f, 0.06f * intensity)));

        g.setGradientFill (flare);
        g.fillEllipse (center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
    }
}

void VloomAudioProcessorEditor::drawAutoExposureOverlay (juce::Graphics& g)
{
    if (! audioProcessor.getEnableAutoExposure())
        return;

    const float glowFactor = getBackgroundGlowFactor();
    const float strength = juce::jlimit (0.0f, 1.0f, exposureBloomLevel) * glowFactor;
    if (strength <= 0.004f || circleRadius <= 4.0f)
        return;

    // 暗部への全画面ベールは張らず、アクティブな線分・頂点・音名のみを高彩度ハロー＋白熱コアで加算風に発光させる
    const float clamped = strength / (strength + 0.48f);
    const auto& chordState = chordDetector.getCurrentChordState();
    const float defaultLineThickness = projection.getProjectedSize (pitchLine_thickness, 0.0f, 0.3f)
                                     * 1.35f * (1.0f + 0.38f * chordAttackImpulse);

    // 1. アクティブコード多角形のエッジに加算風の多層ブルーム＋白熱コアを重ねる
    if (! chordState.isDimmed && cachedForegroundChord.circleIndices.size() >= 2)
    {
        for (size_t i = 0; i < cachedForegroundChord.circleIndices.size(); ++i)
        {
            const int idxA = cachedForegroundChord.circleIndices[i];
            const auto startPt = projection.projectCircleIndex (idxA, 0.0f, 1.0f);

            for (size_t j = i + 1; j < cachedForegroundChord.circleIndices.size(); ++j)
            {
                const int idxB = cachedForegroundChord.circleIndices[j];
                const int dist = ChordEvent::circleDistance (idxA, idxB);
                const auto endPt = projection.projectCircleIndex (idxB, 0.0f, 1.0f);
                const juce::Line<float> line (startPt, endPt);

                const juce::Colour vividCol = applyGlowImpulse (getIntervalColour (dist, 1.0f), 0.35f + 0.65f * clamped);
                const juce::Colour sheathCol = makeIncandescentCoreColour (vividCol, 0.34f * clamped);
                const juce::Colour hotCoreCol = makeIncandescentCoreColour (vividCol, 0.78f * clamped);

                // 外層：高彩度の広がり（色味を失わない光学ハロー）
                g.setColour (vividCol.withAlpha (juce::jlimit (0.0f, 0.14f, 0.09f * clamped)));
                g.drawLine (line, defaultLineThickness * (5.2f + 3.2f * clamped));

                // 中層：高輝度色光の拡散
                g.setColour (vividCol.withAlpha (juce::jlimit (0.0f, 0.28f, 0.21f * clamped)));
                g.drawLine (line, defaultLineThickness * (2.6f + 1.5f * clamped));

                // 内層：加算飽和へ向かう明るいシース
                g.setColour (sheathCol.withAlpha (juce::jlimit (0.0f, 0.48f, 0.38f * clamped)));
                g.drawLine (line, defaultLineThickness * (1.45f + 0.45f * clamped));

                // 芯線：白熱クリップした高エネルギーフィラメント
                g.setColour (hotCoreCol.withAlpha (juce::jlimit (0.0f, 0.78f, 0.64f * clamped)));
                g.drawLine (line, juce::jmax (0.9f, defaultLineThickness * 0.70f));
            }
        }
    }

    // 2. 発音中頂点ポイントに逆二乗減衰の加算風ポイントフレア＋白熱ピンポイントを描画
    const bool showNoteNames = audioProcessor.getShowNoteNames();
    for (int i = 0; i < 12; ++i)
    {
        if (! chordDetector.isCircleIndexSounding (i))
            continue;

        const bool isBass = (i == cachedForegroundChord.bassCircleIndex);
        const float noteImp = noteAttackImpulse[static_cast<size_t> (i)];
        const juce::Colour rawPt = isBass ? activeTheme.pointRoot : activeTheme.pointNormal;
        const juce::Colour vividPt = applyGlowImpulse (isBass ? rawPt : activeTheme.accent,
                                                       juce::jlimit (0.0f, 1.0f, 0.40f + 0.60f * clamped + 0.25f * noteImp));

        const auto ringPt = projection.projectCircleIndex (i, 0.0f, 1.0f);
        const float flareRadius = pitchPoint_radius * (4.8f + 4.8f * clamped + 1.4f * noteImp);
        drawAdditiveRadialFlare (g, ringPt, flareRadius, vividPt, clamped);

        const float hotDotRadius = pitchPoint_radius * (0.72f + 0.25f * clamped);
        g.setColour (makeIncandescentCoreColour (vividPt, 0.85f * clamped)
                         .withAlpha (juce::jlimit (0.0f, 0.82f, 0.62f * clamped)));
        g.fillEllipse (ringPt.x - hotDotRadius, ringPt.y - hotDotRadius, hotDotRadius * 2.0f, hotDotRadius * 2.0f);

        // 外周の音名ラベルにも色付きの極淡いフレアのみ添え、文字の視認性を保つ
        if (showNoteNames)
        {
            const auto labelPt = projection.projectCircleIndex (i, 0.0f, 1.1f);
            drawRadialGlow (g,
                            labelPt,
                            labelCircle_size * (0.72f + 0.18f * clamped),
                            vividPt,
                            juce::jlimit (0.0f, 0.22f, 0.16f * clamped),
                            juce::jlimit (0.0f, 0.10f, 0.07f * clamped));
        }
    }
}

void VloomAudioProcessorEditor::drawForegroundChordLayer (juce::Graphics& g)
{
    const auto& chordState = chordDetector.getCurrentChordState();
    // 離鍵時も最前面コード全体のアルファは 1.0f を維持し、1つ奥の世代より薄くなる逆転現象を防ぐ
    constexpr float alphaMultiplier = 1.0f;

    if (cachedForegroundNotes != chordState.notes)
    {
        cachedForegroundNotes = chordState.notes;
        cachedForegroundChord = ChordEvent::fromMidiNotes (cachedForegroundNotes);
    }

    cachedForegroundChord.zPosition = 0.0f;
    cachedForegroundChord.alpha = alphaMultiplier;
    cachedForegroundChord.generation = 0;
    const auto& foregroundChord = cachedForegroundChord;

    // 最前面のリング・インターバル多角形・構成音ポイントを描画
    drawChordRingAndPolygon (g, foregroundChord, alphaMultiplier, true);

    // 最前面（Z=0）の発音中ノート頂点オーラおよび外周12音名ラベルを描画
    const bool showNoteNames = audioProcessor.getShowNoteNames();
    const float glowFactor = getBackgroundGlowFactor();
    const juce::Font regularFont (juce::FontOptions (labelCircle_fontsize, juce::Font::plain));
    const juce::Font boldFont    (juce::FontOptions (labelCircle_fontsize * 1.06f, juce::Font::bold));

    for (int i = 0; i < 12; ++i)
    {
        const bool isInChord  = foregroundChord.hasCircleIndex (i);
        const bool isSounding = chordDetector.isCircleIndexSounding (i);
        const bool isBass     = (i == foregroundChord.bassCircleIndex);
        const float noteImp   = isSounding ? noteAttackImpulse[static_cast<size_t> (i)] : 0.0f;

        if (isSounding)
        {
            const auto ringPt = projection.projectCircleIndex (i, 0.0f, 1.0f);

            // リング上の頂点ポイントに発音中の光彩オーラを付与（音名ラベル非表示時でも維持、明背景では自然に非表示）
            if (glowFactor > 0.01f)
            {
                const juce::Colour glowBase = applyGlowImpulse (isBass ? activeTheme.pointRoot : activeTheme.accent, noteImp);
                const float ptHaloRadius = pitchPoint_radius * (3.1f + 2.0f * noteImp);
                const float ptHaloAlpha0 = juce::jlimit (0.0f, 1.0f, (0.45f + 0.50f * noteImp) * glowFactor);
                const float ptHaloAlpha1 = juce::jlimit (0.0f, 1.0f, (0.20f + 0.32f * noteImp) * glowFactor);
                drawRadialGlow (g, ringPt, ptHaloRadius, glowBase, ptHaloAlpha0, ptHaloAlpha1);
            }

            // コード未確定の発音中ノート（単音・経過音など）にもリング上に丸マーカーを描画
            if (!isInChord)
            {
                const float soundingDotRadius = pitchPoint_radius * 1.05f;
                const float soundingDotDiameter = soundingDotRadius * 2.0f;
                g.setColour (activeTheme.pointNormal.withAlpha (0.92f));
                g.fillEllipse (ringPt.x - soundingDotRadius,
                               ringPt.y - soundingDotRadius,
                               soundingDotDiameter,
                               soundingDotDiameter);
            }
        }

        if (!showNoteNames)
            continue;

        const auto p = projection.projectCircleIndex (i, 0.0f, 1.1f);
        const juce::Rectangle<float> labelBounds (p.x - labelCircle_size * 0.5f,
                                                 p.y - labelCircle_size * 0.5f,
                                                 labelCircle_size,
                                                 labelCircle_size);

        if (isSounding)
        {
            // 現在押鍵中（またはペダル保持中）のアクティブ音：明背景では滲みオーラを消し太字ハイライトのみにする
            if (glowFactor > 0.01f)
            {
                const juce::Colour glowBase = applyGlowImpulse (isBass ? activeTheme.pointRoot : activeTheme.accent, noteImp * 0.40f);
                const float glowRadius = labelCircle_size * (0.62f + 0.14f * noteImp);
                const float labelGlowAlpha0 = juce::jlimit (0.0f, 1.0f, (0.36f + 0.18f * noteImp) * glowFactor);
                const float labelGlowAlpha1 = juce::jlimit (0.0f, 1.0f, (0.16f + 0.08f * noteImp) * glowFactor);
                drawRadialGlow (g, p, glowRadius, glowBase, labelGlowAlpha0, labelGlowAlpha1);
            }

            g.setFont (boldFont);
            g.setColour (activeTheme.textPrimary);
            g.drawText (getNoteNameForCircleIndex (i), labelBounds, juce::Justification::centred);
        }
        else
        {
            // 離鍵後の確定構成音はクリーンな通常ハイライト（発光なし）、非構成音は控えめなグレー
            g.setFont (regularFont);
            const juce::Colour textColour = isInChord ? activeTheme.pointNormal.withAlpha (0.88f) : activeTheme.inactiveNote;
            g.setColour (textColour);
            g.drawText (getNoteNameForCircleIndex (i), labelBounds, juce::Justification::centred);
        }
    }
}

void VloomAudioProcessorEditor::drawChordRingAndPolygon (
    juce::Graphics& g,
    const ChordEvent& chord,
    float effectiveAlpha,
    bool isForeground)
{
    const float z = chord.zPosition;
    const float dofBlur = isForeground ? 0.0f : getDepthOfFieldBlurFactor (z);
    const float glowFactor = getBackgroundGlowFactor();
    const float projectedRadius = projection.getProjectedRadius (z);
    const float projectedDiameter = projectedRadius * 2.0f;
    const float ringThickness = projection.getProjectedSize (circleThickness, z, 0.35f);

    // 1. 深度 Z における五度圏リング（空気遠近＋被写界深度により奥のリングほど柔らかくボケて霞む）
    if (audioProcessor.getShowGuides())
    {
        const juce::Colour pastRingBase = activeTheme.isLight
            ? activeTheme.circle.darker (0.10f)
            : activeTheme.circle.brighter (0.08f);
        const float minRingAlpha = chord.isRetiring ? 0.0f : 0.10f;
        const float ringAlpha = isForeground ? 1.0f : juce::jlimit (minRingAlpha, 0.65f, effectiveAlpha * 0.78f);
        if (!isForeground && dofBlur > 0.05f && glowFactor > 0.01f)
        {
            const juce::Colour ringBlurCol = applyAerialPerspective (
                pastRingBase, z, ringAlpha * 0.38f * dofBlur * glowFactor, 0.15f);
            g.setColour (ringBlurCol);
            g.drawEllipse (circleCenter.x - projectedRadius,
                           circleCenter.y - projectedRadius,
                           projectedDiameter,
                           projectedDiameter,
                           ringThickness * (1.0f + dofBlur * 1.9f));
        }

        const float ringCoreAlpha = isForeground
            ? 1.0f
            : ringAlpha * (1.0f - dofBlur * (glowFactor > 0.01f ? 0.48f : 0.25f));
        const juce::Colour ringCol = isForeground
            ? activeTheme.circle
            : applyAerialPerspective (pastRingBase, z, ringCoreAlpha, 0.15f);
        g.setColour (ringCol);
        g.drawEllipse (circleCenter.x - projectedRadius,
                       circleCenter.y - projectedRadius,
                       projectedDiameter,
                       projectedDiameter,
                       ringThickness);
    }

    if (chord.circleIndices.empty())
        return;

    const float defaultLineThickness = projection.getProjectedSize (pitchLine_thickness, z, 0.3f);
    const float ptRadius = projection.getProjectedSize (pitchPoint_radius, z, 0.35f);

    // 2. 構成音間のインターバル線と頂点ポイントを透視投影座標＋空気遠近法で描画
    // 安定音程（dist=1..4）は奥へ行くほど霞んで背景に溶け込み、
    // トライトーン（dist=6）や短2度（dist=5）の緊張音程は空気遠近に耐性を持ち霧の奥でも微かに発光し続ける
    for (size_t i = 0; i < chord.circleIndices.size(); ++i)
    {
        const int idxA = chord.circleIndices[i];
        const juce::Point<float> startPoint = projection.projectCircleIndex (idxA, z, 1.0f);

        for (size_t j = i + 1; j < chord.circleIndices.size(); ++j)
        {
            const int idxB = chord.circleIndices[j];
            const int dist = ChordEvent::circleDistance (idxA, idxB);

            const juce::Point<float> endPoint = projection.projectCircleIndex (idxB, z, 1.0f);
            const juce::Line<float> intervalLine (startPoint, endPoint);

            const juce::Colour baseIntervalCol = getIntervalColour (dist, 1.0f);

            float lineAlpha = effectiveAlpha;
            // 最前面コードは定常時はクリーンな線幅を維持し、確定瞬間のみ発光インパルスで一瞬際立たせる
            float lineThickness = isForeground
                ? (defaultLineThickness * 1.35f * (1.0f + 0.38f * chordAttackImpulse))
                : defaultLineThickness;
            float aerialResistance = 0.0f;

            if (!isForeground)
            {
                if (dist == 6) // トライトーン（最大緊張）: ペアごとに未解決なら空気遠近耐性(0.65)と発光を持続、解決済みなら落ち着かせる
                {
                    const bool pairResolved = chord.isTritonePairResolved (idxA, idxB);
                    if (!pairResolved)
                    {
                        lineAlpha = juce::jlimit (0.0f, 1.0f, effectiveAlpha * 1.65f);
                        lineThickness = projection.getProjectedSize (pitchLine_thickness * 1.5f, z, 0.45f);
                        aerialResistance = 0.65f;
                    }
                    else
                    {
                        // 既に解決したトライトーンペアは発光を消し、安定音程に近い落ち着いた輝度へ減衰
                        lineAlpha = effectiveAlpha * 0.72f;
                        lineThickness = projection.getProjectedSize (pitchLine_thickness * 1.1f, z, 0.35f);
                        aerialResistance = 0.15f;
                    }
                }
                else if (dist == 5) // 半音緊張（短2度/長7度）: 中程度の空気遠近耐性
                {
                    lineAlpha = juce::jlimit (0.0f, 1.0f, effectiveAlpha * 1.32f);
                    lineThickness = projection.getProjectedSize (pitchLine_thickness * 1.25f, z, 0.40f);
                    aerialResistance = 0.35f;
                }
                else // 安定音程（完全5度/4度、長短3度/6度など）: 空気遠近で奥の霧へ滑らかに減衰
                {
                    lineAlpha = effectiveAlpha * 0.62f;
                    aerialResistance = 0.0f;
                }

                // 被写界深度（DoF）ソフトガウスブラー層：明背景では滲みを抑えシャープに保つ
                if (glowFactor > 0.01f)
                {
                    const float outerBlurWidth = lineThickness * (2.2f + dofBlur * 2.0f);
                    const float outerBlurAlpha = lineAlpha * ((dist == 6) ? 0.24f : 0.16f) * (0.35f + dofBlur * 0.65f) * glowFactor;
                    g.setColour (applyAerialPerspective (baseIntervalCol, z, outerBlurAlpha, aerialResistance));
                    g.drawLine (intervalLine, outerBlurWidth);

                    const float midBlurWidth = lineThickness * (1.3f + dofBlur * 0.9f);
                    const float midBlurAlpha = lineAlpha * 0.42f * (0.4f + dofBlur * 0.6f) * glowFactor;
                    g.setColour (applyAerialPerspective (baseIntervalCol, z, midBlurAlpha, aerialResistance));
                    g.drawLine (intervalLine, midBlurWidth);
                }
            }

            // 中心の芯：手前（Z=0）は100%シャープ、奥に行くほど芯のアルファを落としてボケに溶かす
            const float coreLineAlpha = isForeground
                ? lineAlpha
                : lineAlpha * (1.0f - dofBlur * (glowFactor > 0.01f ? 0.62f : 0.30f));
            const juce::Colour finalLineCol = isForeground
                ? applyGlowImpulse (getIntervalColour (dist, coreLineAlpha), chordAttackImpulse)
                : applyAerialPerspective (baseIntervalCol, z, coreLineAlpha, aerialResistance);

            if (isForeground && chordAttackImpulse > 0.01f && glowFactor > 0.01f)
            {
                const float flashAlpha = juce::jlimit (0.0f, 1.0f, coreLineAlpha * 0.55f * chordAttackImpulse * glowFactor);
                g.setColour (finalLineCol.withMultipliedAlpha (flashAlpha));
                g.drawLine (intervalLine, lineThickness * 2.7f);
            }

            g.setColour (finalLineCol);
            g.drawLine (intervalLine, lineThickness);
        }

        const bool isRoot = (idxA == chord.bassCircleIndex);
        const juce::Colour rawPtColour = isRoot ? activeTheme.pointRoot : activeTheme.pointNormal;
        const float ptResistance = isRoot ? 0.35f : 0.0f;

        if (!isForeground && dofBlur > 0.05f && glowFactor > 0.01f)
        {
            // 奥の頂点ポイントの玉ボケ（Bokeh）ハロー
            const float bokehRadius = ptRadius * (1.50f + dofBlur * 1.35f);
            const juce::Colour bokehCol = applyAerialPerspective (
                rawPtColour, z, effectiveAlpha * 0.36f * dofBlur * glowFactor, ptResistance);
            g.setColour (bokehCol);
            g.fillEllipse (startPoint.x - bokehRadius, startPoint.y - bokehRadius, bokehRadius * 2.0f, bokehRadius * 2.0f);
        }

        const float perNoteImp = (idxA >= 0 && idxA < 12) ? noteAttackImpulse[static_cast<size_t> (idxA)] : 0.0f;
        const float noteImp = isForeground ? std::max (chordAttackImpulse * 0.85f, perNoteImp) : 0.0f;
        const float ptCoreAlpha = isForeground
            ? effectiveAlpha
            : effectiveAlpha * (1.0f - dofBlur * (glowFactor > 0.01f ? 0.48f : 0.25f));
        const juce::Colour finalPtColour = isForeground
            ? applyGlowImpulse (rawPtColour.withMultipliedAlpha (ptCoreAlpha), noteImp)
            : applyAerialPerspective (rawPtColour, z, ptCoreAlpha, ptResistance);

        // 最前面の頂点ノードは定常時はクリーンに保ち、打鍵／確定インパルス時のみ一時的に拡大・増光
        const float drawPtRadius = isForeground ? (ptRadius * 1.15f * (1.0f + 0.38f * noteImp)) : ptRadius;
        if (isForeground && noteImp > 0.02f && glowFactor > 0.01f)
        {
            const float flashPtRadius = drawPtRadius * (1.85f + 0.55f * noteImp);
            g.setColour (finalPtColour.withMultipliedAlpha (0.36f * noteImp * glowFactor));
            g.fillEllipse (startPoint.x - flashPtRadius, startPoint.y - flashPtRadius, flashPtRadius * 2.0f, flashPtRadius * 2.0f);
        }
        g.setColour (finalPtColour);
        g.fillEllipse (startPoint.x - drawPtRadius, startPoint.y - drawPtRadius, drawPtRadius * 2.0f, drawPtRadius * 2.0f);
    }
}

void VloomAudioProcessorEditor::resized()
{
    drawingArea = getLocalBounds().toFloat().reduced (0.0f);
    
    // 五度圏の中央配置は常に維持（サイドドロワー表示時もメイン領域のシフトは行わない）
    circleCenter = drawingArea.getCentre();
    circleRadius = juce::jmin (drawingArea.getWidth(), drawingArea.getHeight()) * 0.4f;
    circleDiameter = 2.0f * circleRadius;
    circleThickness = 0.02f / 3.0f * circleRadius;

    // ウィンドウサイズに応じて3D透視投影の基準パラメータを更新
    projection.setViewport (circleCenter, circleRadius, 0.28f);
    
    labelCircle_size = 0.15f * circleRadius;
    labelCircle_fontsize = 0.1f * circleRadius;
    
    pitchLine_thickness = 0.01f * circleRadius;
    
    pitchPoint_radius = 0.015f * circleRadius;
    pitchPoint_diameter = 2.0f * pitchPoint_radius;

    // 右上のクリアボタン・歯車アイコンボタン領域
    constexpr float topBtnSize = 28.0f;
    constexpr float topBtnMargin = 10.0f;
    constexpr float topBtnGap = 6.0f;
    gearButtonBounds = juce::Rectangle<float> (static_cast<float> (getWidth()) - topBtnSize - topBtnMargin,
                                               topBtnMargin,
                                               topBtnSize,
                                               topBtnSize);
    clearButtonBounds = juce::Rectangle<float> (gearButtonBounds.getX() - topBtnGap - topBtnSize,
                                                topBtnMargin,
                                                topBtnSize,
                                                topBtnSize);

    updateSettingsModalLayout();
}

void VloomAudioProcessorEditor::applyTheme (Theme::ThemeId id)
{
    activeTheme = Theme::getTheme (id);
    updateThemeDerivedCache();
    settingsContent.setPalette (activeTheme);

    // テーマ基本色からコントロール用の中間色を導出（Dark Slate で既存配色と同等を維持）
    const juce::Colour controlBg   = activeTheme.drawerBorder.interpolatedWith (activeTheme.drawerBackground, 0.55f);
    const juce::Colour controlText = Theme::getControlTextColour (activeTheme);
    const juce::Colour textBoxBg   = activeTheme.background;
    const juce::Colour textBoxLine = activeTheme.drawerBorder.interpolatedWith (activeTheme.drawerBackground, 0.20f);
    const juce::Colour buttonBg    = activeTheme.drawerBorder.interpolatedWith (activeTheme.drawerBackground, 0.50f);

    auto styleSlider = [&] (juce::Slider& slider)
    {
        slider.setColour (juce::Slider::backgroundColourId, controlBg);
        slider.setColour (juce::Slider::trackColourId, activeTheme.accent);
        slider.setColour (juce::Slider::thumbColourId, activeTheme.textPrimary);
        slider.setColour (juce::Slider::textBoxTextColourId, controlText);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, textBoxBg);
        slider.setColour (juce::Slider::textBoxOutlineColourId, textBoxLine);
    };

    styleSlider (historySizeSlider);
    styleSlider (quantizeWindowSlider);
    styleSlider (arpeggioThresholdSlider);

    auto styleToggle = [&] (juce::ToggleButton& toggle)
    {
        toggle.setColour (juce::ToggleButton::textColourId, controlText);
        toggle.setColour (juce::ToggleButton::tickColourId, activeTheme.accent);
        toggle.setColour (juce::ToggleButton::tickDisabledColourId, activeTheme.inactiveNote);
    };

    styleToggle (showIntervalSurfacesToggle);
    styleToggle (showVoiceLeadingToggle);
    styleToggle (showPastChordsToggle);
    styleToggle (showGuidesToggle);
    styleToggle (showNoteNamesToggle);
    styleToggle (autoExposureToggle);

    auto styleComboBox = [&] (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, textBoxBg);
        box.setColour (juce::ComboBox::textColourId, activeTheme.textPrimary);
        box.setColour (juce::ComboBox::outlineColourId, textBoxLine);
        box.setColour (juce::ComboBox::arrowColourId, activeTheme.textSecondary);
        box.setColour (juce::ComboBox::focusedOutlineColourId, activeTheme.accent);
        box.setColour (juce::ComboBox::buttonColourId, controlBg);
    };

    styleComboBox (themeComboBox);
    styleComboBox (layoutModeComboBox);

    clearTriggerNumberEditor.setColour (juce::TextEditor::backgroundColourId, textBoxBg);
    clearTriggerNumberEditor.setColour (juce::TextEditor::textColourId, activeTheme.textPrimary);
    clearTriggerNumberEditor.setColour (juce::TextEditor::outlineColourId, textBoxLine);
    clearTriggerNumberEditor.setColour (juce::TextEditor::focusedOutlineColourId, activeTheme.accent);
    clearTriggerNumberEditor.setColour (juce::TextEditor::highlightColourId, activeTheme.accent.withAlpha (0.28f));
    clearTriggerNumberEditor.setColour (juce::TextEditor::highlightedTextColourId, activeTheme.textPrimary);
    clearTriggerNumberEditor.applyColourToAllText (activeTheme.textPrimary, true);
    clearTriggerNumberEditor.setTextToShowWhenEmpty ("Off", activeTheme.textSecondary.withAlpha (0.70f));

    themeLookAndFeel.setColour (juce::PopupMenu::backgroundColourId, activeTheme.drawerBackground);
    themeLookAndFeel.setColour (juce::PopupMenu::textColourId, activeTheme.textPrimary);
    themeLookAndFeel.setColour (juce::PopupMenu::highlightedBackgroundColourId, activeTheme.accent.withAlpha (activeTheme.isLight ? 0.24f : 0.30f));
    themeLookAndFeel.setColour (juce::PopupMenu::highlightedTextColourId, activeTheme.textPrimary);

    settingsViewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, activeTheme.inactiveNote);
    settingsViewport.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
    settingsViewport.getVerticalScrollBar().setColour (juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);

    checkUpdatesButton.setColour (juce::TextButton::buttonColourId, buttonBg);
    checkUpdatesButton.setColour (juce::TextButton::buttonOnColourId, activeTheme.drawerBorder);
    checkUpdatesButton.setColour (juce::TextButton::textColourOffId, controlText);
    checkUpdatesButton.setColour (juce::TextButton::textColourOnId, activeTheme.textPrimary);

    const juce::Colour releaseTextColour = activeTheme.isLight ? activeTheme.accent.darker (0.30f) : activeTheme.accent;
    openReleaseButton.setColour (juce::TextButton::buttonColourId, activeTheme.accent.withAlpha (0.18f));
    openReleaseButton.setColour (juce::TextButton::buttonOnColourId, activeTheme.accent.withAlpha (0.30f));
    openReleaseButton.setColour (juce::TextButton::textColourOffId, releaseTextColour);
    openReleaseButton.setColour (juce::TextButton::textColourOnId, releaseTextColour);

    auto styleResetButton = [this] (ResetIconButton& button)
    {
        button.setPalette (activeTheme);
    };

    styleResetButton (resetThemeButton);
    styleResetButton (resetQuantizeWindowButton);
    styleResetButton (resetArpeggioThresholdButton);
    styleResetButton (resetLayoutModeButton);
    styleResetButton (resetHistorySizeButton);
    styleResetButton (resetShowIntervalSurfacesButton);
    styleResetButton (resetShowVoiceLeadingButton);
    styleResetButton (resetShowPastChordsButton);
    styleResetButton (resetShowGuidesButton);
    styleResetButton (resetShowNoteNamesButton);
    styleResetButton (resetAutoExposureButton);
    styleResetButton (resetClearTriggerNumberButton);

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    auto styleDebugButton = [&] (juce::TextButton& btn)
    {
        btn.setColour (juce::TextButton::buttonColourId, buttonBg);
        btn.setColour (juce::TextButton::buttonOnColourId, activeTheme.drawerBorder);
        btn.setColour (juce::TextButton::textColourOffId, controlText);
        btn.setColour (juce::TextButton::textColourOnId, activeTheme.textPrimary);
    };
    styleDebugButton (debugCopyLogButton);
    styleDebugButton (debugExportLogButton);
    styleDebugButton (debugClearLogButton);
    styleToggle (debugConsoleToggle);
    debugLogCountLabel.setColour (juce::Label::textColourId, activeTheme.textSecondary);
    debugStatusLabel.setColour (juce::Label::textColourId, activeTheme.textSecondary);
#endif

    updatePresetSelectionUI();
    updateUpdateStatusAppearance();
    repaint();
}

void VloomAudioProcessorEditor::syncSettingsFromProcessor()
{
    const int historySize = audioProcessor.getMaxHistorySize();
    const double quantizeMs = audioProcessor.getQuantizeWindowMs();
    const double arpeggioMs = audioProcessor.getArpeggioThresholdMs();
    const int themeId = audioProcessor.getThemeId();
    const int layoutMode = audioProcessor.getLayoutMode();

    chordHistory.setMaxHistorySize (static_cast<size_t> (historySize));
    chordDetector.setQuantizeWindowMs (quantizeMs);
    chordDetector.setArpeggioThresholdMs (arpeggioMs);
    projection.setLayoutMode (static_cast<PerspectiveProjection::LayoutMode> (layoutMode));

    themeComboBox.setSelectedId (themeId + 1, juce::dontSendNotification);
    applyTheme (static_cast<Theme::ThemeId> (themeId));

    historySizeSlider.setValue (static_cast<double> (historySize), juce::dontSendNotification);
    quantizeWindowSlider.setValue (quantizeMs, juce::dontSendNotification);
    arpeggioThresholdSlider.setValue (arpeggioMs, juce::dontSendNotification);
    layoutModeComboBox.setSelectedId (layoutMode + 1, juce::dontSendNotification);

    showIntervalSurfacesToggle.setToggleState (audioProcessor.getShowIntervalSurfaces(), juce::dontSendNotification);
    showVoiceLeadingToggle.setToggleState (audioProcessor.getShowVoiceLeading(), juce::dontSendNotification);
    showPastChordsToggle.setToggleState (audioProcessor.getShowPastChords(), juce::dontSendNotification);
    showGuidesToggle.setToggleState (audioProcessor.getShowGuides(), juce::dontSendNotification);
    showNoteNamesToggle.setToggleState (audioProcessor.getShowNoteNames(), juce::dontSendNotification);
    autoExposureToggle.setToggleState (audioProcessor.getEnableAutoExposure(), juce::dontSendNotification);

    const int clearNumber = audioProcessor.getClearMidiTriggerNumber();
    if (! clearTriggerNumberEditor.hasKeyboardFocus (true))
        clearTriggerNumberEditor.setText (clearNumber >= 0 ? juce::String (clearNumber) : juce::String(), juce::dontSendNotification);

    updatePresetSelectionUI();
    updateResetButtonVisibilities();
    lastSyncedSettingsRevision = audioProcessor.getSettingsRevision();
    updateSettingsModalLayout();
}

void VloomAudioProcessorEditor::updatePresetSelectionUI()
{
    const juce::String activePresetId = audioProcessor.getPresetId();
    const auto& presets = VloomAudioProcessor::getDisplayPresets();

    const juce::Colour idleButtonBg = activeTheme.drawerBorder.interpolatedWith (activeTheme.drawerBackground, 0.65f);
    const juce::Colour idleButtonOnBg = activeTheme.drawerBorder.interpolatedWith (activeTheme.drawerBackground, 0.40f);
    const juce::Colour labelText = Theme::getControlTextColour (activeTheme);

    juce::String statusLabel = "Custom";
    for (size_t i = 0; i < presetButtons.size(); ++i)
    {
        const bool isActive = (activePresetId == presets[i].id);
        auto& btn = presetButtons[i];
        btn.setToggleState (isActive, juce::dontSendNotification);

        if (isActive)
        {
            statusLabel = presets[i].displayName;
            btn.setColour (juce::TextButton::buttonColourId, activeTheme.accent.withAlpha (0.20f));
            btn.setColour (juce::TextButton::buttonOnColourId, activeTheme.accent.withAlpha (0.24f));
            btn.setColour (juce::TextButton::textColourOffId, activeTheme.textPrimary);
            btn.setColour (juce::TextButton::textColourOnId, activeTheme.textPrimary);
            btn.setColour (juce::ComboBox::outlineColourId, activeTheme.accent.withAlpha (0.85f));
        }
        else
        {
            btn.setColour (juce::TextButton::buttonColourId, idleButtonBg);
            btn.setColour (juce::TextButton::buttonOnColourId, idleButtonOnBg);
            btn.setColour (juce::TextButton::textColourOffId, activeTheme.textSecondary);
            btn.setColour (juce::TextButton::textColourOnId, labelText);
            btn.setColour (juce::ComboBox::outlineColourId, activeTheme.drawerBorder.withAlpha (0.75f));
        }

        btn.repaint();
    }

    settingsContent.setCurrentPresetName (statusLabel);
    settingsContent.repaint();
}

namespace
{
    constexpr int kSettingsScrollBarGutter        = 6; // 5px スクロールバー + 1px 余白を常に確保し、スクロール有無による横幅ズレを防止
    constexpr int kSettingsLeftPad                = 12;
    constexpr int kSettingsRightPad               = 8; // kSettingsScrollBarGutter(6) + 8 = 14 でヘッダー/フッターと左右対称
    constexpr int kSettingsContentTopPad          = 6;
    constexpr int kSettingsSliderRowStep          = 44;

    constexpr int kSettingsPresetsSectionGap      = 10;
    constexpr int kSettingsPresetsHeaderH         = 18;
    constexpr int kSettingsPresetsGridGap         = 5;
    constexpr int kSettingsPresetButtonH          = 24;
    constexpr int kSettingsPresetGridRowGap       = 5;
    constexpr int kSettingsPresetGridColGap       = 6;

    constexpr int kSettingsLayersSectionGap       = 10;
    constexpr int kSettingsLayersHeaderH          = 24;
    constexpr int kSettingsLayersToggleGap        = 6;
    constexpr int kSettingsToggleH                = 20;
    constexpr int kSettingsToggleStep             = 23;
    constexpr int kSettingsResetBtnW              = 18;
    constexpr int kSettingsResetBtnH              = 18;
    constexpr int kSettingsResetBtnGap            = 4;
    constexpr int kSettingsContentBottomPad       = 8;

    constexpr int kSettingsPresetsSectionTop      = kSettingsContentTopPad + kSettingsSliderRowStep * 3 + kSettingsPresetsSectionGap; // 148
    constexpr int kSettingsPresetsHeaderTop       = kSettingsPresetsSectionTop + 6; // 154
    constexpr int kSettingsPresetsGridTop         = kSettingsPresetsHeaderTop + kSettingsPresetsHeaderH + kSettingsPresetsGridGap; // 177
    constexpr int kSettingsPresetsGridBottom      = kSettingsPresetsGridTop + kSettingsPresetButtonH * 2 + kSettingsPresetGridRowGap; // 230

    constexpr int kSettingsLayersSectionTop       = kSettingsPresetsGridBottom + kSettingsLayersSectionGap; // 240
    constexpr int kSettingsLayersHeaderTop        = kSettingsLayersSectionTop + 2; // 242
    constexpr int kSettingsDetailsLayoutTop       = kSettingsLayersHeaderTop + kSettingsLayersHeaderH + kSettingsLayersToggleGap; // 272
    constexpr int kSettingsDetailsHistoryTop      = kSettingsDetailsLayoutTop + kSettingsSliderRowStep; // 316
    constexpr int kSettingsToggleTop              = kSettingsDetailsHistoryTop + kSettingsSliderRowStep + 4; // 364

    constexpr int kSettingsMidiClearSectionGap    = 10;
    constexpr int kSettingsMidiClearHeaderTopGap  = 4;
    constexpr int kSettingsMidiClearHeaderH       = 16;
    constexpr int kSettingsMidiClearCtrlTopGap    = 4;
    constexpr int kSettingsMidiClearRowH          = 22;
    constexpr int kSettingsMidiClearCcLabelW      = 24;
    constexpr int kSettingsMidiClearCcBoxW        = 64;

    constexpr int kSettingsUpdatesSectionGap      = 10;
    constexpr int kSettingsUpdatesHeaderTopGap    = 4;
    constexpr int kSettingsUpdatesHeaderH         = 16;
    constexpr int kSettingsUpdatesBtnTopGap       = 4;
    constexpr int kSettingsUpdatesBtnH            = 24;
    constexpr int kSettingsUpdatesItemGap         = 6;
    constexpr int kSettingsUpdatesStatusH         = 16;
    constexpr int kSettingsUpdatesOpenBtnH        = 24;

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    constexpr int kSettingsDebugSectionGap        = 10;
    constexpr int kSettingsDebugHeaderTopGap      = 4;
    constexpr int kSettingsDebugHeaderH           = 16;
    constexpr int kSettingsDebugBtnTopGap         = 4;
    constexpr int kSettingsDebugBtnH              = 22;
    constexpr int kSettingsDebugBtnGap            = 5;
    constexpr int kSettingsDebugToggleTopGap      = 4;
    constexpr int kSettingsDebugToggleH           = 20;
    constexpr int kSettingsDebugStatusTopGap      = 2;
    constexpr int kSettingsDebugStatusH           = 14;
#endif
}

int VloomAudioProcessorEditor::SettingsContentComponent::getMidiClearSectionTop() const noexcept
{
    return expanded
        ? (kSettingsToggleTop + kSettingsToggleStep * 5 + kSettingsToggleH + kSettingsMidiClearSectionGap)
        : (kSettingsLayersHeaderTop + kSettingsLayersHeaderH + kSettingsMidiClearSectionGap);
}

int VloomAudioProcessorEditor::SettingsContentComponent::getUpdatesSectionTop() const noexcept
{
    const int midiClearBottom = getMidiClearSectionTop() + kSettingsMidiClearHeaderTopGap + kSettingsMidiClearHeaderH
                              + kSettingsMidiClearCtrlTopGap + kSettingsMidiClearRowH;
    return midiClearBottom + kSettingsUpdatesSectionGap;
}

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
void VloomAudioProcessorEditor::SettingsContentComponent::setDebugSectionTop (int y) noexcept
{
    if (debugSectionTop != y)
    {
        debugSectionTop = y;
        repaint();
    }
}

void VloomAudioProcessorEditor::refreshDebugLogStats()
{
    const uint64_t currentRev = debugMidiLogger.getRevision();
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const bool feedbackExpired = debugFeedbackMessage.isNotEmpty() && (nowMs - lastDebugFeedbackTimeMs > 3000.0);

    if (currentRev == lastDebugLogRevision && ! feedbackExpired)
        return;

    if (feedbackExpired)
        debugFeedbackMessage.clear();

    lastDebugLogRevision = currentRev;
    const size_t count = debugMidiLogger.getEntryCount();
    const uint64_t dropped = debugMidiLogger.getDroppedCount();

    juce::String countText = juce::String (static_cast<int> (count)) + " / " + juce::String (static_cast<int> (DebugMidiLogger::kMaxEntries));
    if (dropped > 0)
        countText << " (+" << juce::String (static_cast<juce::int64> (dropped)) << ")";
    debugLogCountLabel.setText (countText, juce::dontSendNotification);

    if (debugFeedbackMessage.isNotEmpty())
        debugStatusLabel.setText (debugFeedbackMessage, juce::dontSendNotification);
    else
        debugStatusLabel.setText ("MIDI + chord ring buffer", juce::dontSendNotification);
}
#endif

void VloomAudioProcessorEditor::refreshUpdateCheckerState()
{
    const uint32_t currentRevision = updateChecker.getRevision();
    if (currentRevision == lastUpdateCheckerRevision)
        return;

    lastUpdateCheckerRevision = currentRevision;
    updateCheckResult = updateChecker.getResult();
    updateUpdateStatusAppearance();
    updateSettingsModalLayout();
    repaint();
}

void VloomAudioProcessorEditor::updateUpdateStatusAppearance()
{
    const bool isManual    = updateChecker.isLastCheckManual();
    const bool isChecking  = (updateCheckResult.status == UpdateChecker::Status::Checking);
    const bool isAvailable = (updateCheckResult.status == UpdateChecker::Status::UpdateAvailable);

    checkUpdatesButton.setEnabled (! isChecking);

    switch (updateCheckResult.status)
    {
        case UpdateChecker::Status::Checking:
            updateStatusLabel.setColour (juce::Label::textColourId, activeTheme.textSecondary);
            updateStatusLabel.setText ("Checking for updates...", juce::dontSendNotification);
            break;

        case UpdateChecker::Status::UpToDate:
            updateStatusLabel.setColour (juce::Label::textColourId, activeTheme.intervalColours[3]);
            updateStatusLabel.setText ("Up to date (v" + updateChecker.getCurrentVersion() + ")",
                                       juce::dontSendNotification);
            break;

        case UpdateChecker::Status::UpdateAvailable:
            updateStatusLabel.setColour (juce::Label::textColourId, activeTheme.accent);
            updateStatusLabel.setText ("New version v" + updateCheckResult.latestVersion + " available!",
                                       juce::dontSendNotification);
            break;

        case UpdateChecker::Status::Error:
            if (isManual)
            {
                updateStatusLabel.setColour (juce::Label::textColourId, activeTheme.intervalColours[6]);
                updateStatusLabel.setText ("Could not check updates", juce::dontSendNotification);
            }
            else
            {
                // 起動時の自動チェック失敗時はUIにノイズを出さずサイレントに扱う
                updateStatusLabel.setText ({}, juce::dontSendNotification);
            }
            break;

        case UpdateChecker::Status::Idle:
        default:
            updateStatusLabel.setText ({}, juce::dontSendNotification);
            break;
    }

    openReleaseButton.setVisible (isAvailable);
}

juce::Rectangle<float> VloomAudioProcessorEditor::SettingsContentComponent::getLayersHeaderBounds() const noexcept
{
    const float w = static_cast<float> (getWidth());
    return juce::Rectangle<float> (8.0f,
                                   static_cast<float> (kSettingsLayersHeaderTop),
                                   juce::jmax (0.0f, w - 10.0f),
                                   static_cast<float> (kSettingsLayersHeaderH));
}

void VloomAudioProcessorEditor::SettingsContentComponent::setExpanded (bool shouldExpand)
{
    if (expanded == shouldExpand)
        return;

    expanded = shouldExpand;
    repaint();
}

void VloomAudioProcessorEditor::SettingsContentComponent::setPalette (const Theme::Palette& newPalette)
{
    palette = newPalette;
    repaint();
}

void VloomAudioProcessorEditor::SettingsContentComponent::setCurrentPresetName (const juce::String& name)
{
    if (currentPresetName == name)
        return;

    currentPresetName = name;
    repaint();
}

void VloomAudioProcessorEditor::SettingsContentComponent::paint (juce::Graphics& g)
{
    const float contentX = static_cast<float> (kSettingsLeftPad);
    const float contentW = static_cast<float> (getWidth() - kSettingsLeftPad - kSettingsRightPad);
    if (contentW <= 0.0f)
        return;

    const float baseTop    = static_cast<float> (kSettingsContentTopPad);
    const float rowStep    = static_cast<float> (kSettingsSliderRowStep);

    const juce::Colour labelColour   = Theme::getControlTextColour (palette);
    const juce::Colour dividerColour = Theme::getDividerColour (palette);

    const float controlX = contentX + static_cast<float> (kSettingsResetBtnW + kSettingsResetBtnGap);
    const float labelW = juce::jmax (0.0f, contentW - static_cast<float> (kSettingsResetBtnW + kSettingsResetBtnGap));

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (labelColour);
    g.drawText ("Theme",
                juce::Rectangle<float> (controlX, baseTop, labelW, 16.0f),
                juce::Justification::centredLeft, false);

    g.drawText ("Quantize Window",
                juce::Rectangle<float> (controlX, baseTop + rowStep, labelW, 16.0f),
                juce::Justification::centredLeft, false);

    g.drawText ("Arpeggio Window",
                juce::Rectangle<float> (controlX, baseTop + rowStep * 2.0f, labelW, 16.0f),
                juce::Justification::centredLeft, false);

    // プリセットセクション区切り線 ＆ 見出し（右端に現在のプリセット名または Custom を表示）
    const float presetsSectionTop = static_cast<float> (kSettingsPresetsSectionTop);
    g.setColour (dividerColour.withAlpha (0.8f));
    g.drawHorizontalLine (static_cast<int> (presetsSectionTop),
                          12.0f,
                          static_cast<float> (getWidth()) - 6.0f);

    const juce::Rectangle<float> presetsHeaderBounds (contentX,
                                                      static_cast<float> (kSettingsPresetsHeaderTop),
                                                      contentW,
                                                      static_cast<float> (kSettingsPresetsHeaderH));
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (palette.textSecondary);
    g.drawText ("PRESETS", presetsHeaderBounds, juce::Justification::centredLeft, false);

    const bool isCustomPreset = (currentPresetName == "Custom");
    g.setFont (juce::FontOptions (10.5f));
    g.setColour (isCustomPreset
        ? palette.textSecondary
        : (palette.isLight ? palette.accent.darker (0.25f) : palette.accent));
    g.drawText (currentPresetName, presetsHeaderBounds, juce::Justification::centredRight, false);

    // セクション区切り線 ＆ 折りたたみ可能な視覚・詳細設定見出し
    const float layersSectionTop = static_cast<float> (kSettingsLayersSectionTop);
    g.setColour (dividerColour.withAlpha (0.8f));
    g.drawHorizontalLine (static_cast<int> (layersSectionTop),
                          12.0f,
                          static_cast<float> (getWidth()) - 6.0f);

    const juce::Rectangle<float> headerBounds = getLayersHeaderBounds();
    if (isLayersHeaderHovered)
    {
        g.setColour (palette.textPrimary.withAlpha (0.06f));
        g.fillRoundedRectangle (headerBounds, 4.0f);
    }

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (isLayersHeaderHovered ? labelColour : palette.textSecondary);
    g.drawText ("VISUAL DETAILS",
                juce::Rectangle<float> (contentX, headerBounds.getY(), contentW - 18.0f, headerBounds.getHeight()),
                juce::Justification::centredLeft, false);

    // 開閉状態を示すシェブロンアイコン（右向き: 折りたたみ / 下向き: 展開）
    const float cx = contentX + contentW - 7.0f;
    const float cy = headerBounds.getCentreY();
    juce::Path chevron;
    if (expanded)
    {
        chevron.startNewSubPath (cx - 3.5f, cy - 1.5f);
        chevron.lineTo (cx, cy + 2.2f);
        chevron.lineTo (cx + 3.5f, cy - 1.5f);
    }
    else
    {
        chevron.startNewSubPath (cx - 1.8f, cy - 3.5f);
        chevron.lineTo (cx + 2.0f, cy);
        chevron.lineTo (cx - 1.8f, cy + 3.5f);
    }
    g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (expanded)
    {
        g.setFont (juce::FontOptions (11.0f));
        g.setColour (labelColour);
        g.drawText ("Layout Mode",
                    juce::Rectangle<float> (controlX, static_cast<float> (kSettingsDetailsLayoutTop), labelW, 16.0f),
                    juce::Justification::centredLeft, false);

        g.drawText ("History Generations",
                    juce::Rectangle<float> (controlX, static_cast<float> (kSettingsDetailsHistoryTop), labelW, 16.0f),
                    juce::Justification::centredLeft, false);
    }

    // セクション区切り線 ＆ 表示クリア用 MIDI トリガー設定セクション
    const float midiClearSectionTop = static_cast<float> (getMidiClearSectionTop());
    g.setColour (dividerColour.withAlpha (0.8f));
    g.drawHorizontalLine (static_cast<int> (midiClearSectionTop),
                          12.0f,
                          static_cast<float> (getWidth()) - 6.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (palette.textSecondary);
    g.drawText ("CLEAR TRIGGER",
                juce::Rectangle<float> (contentX,
                                        midiClearSectionTop + static_cast<float> (kSettingsMidiClearHeaderTopGap),
                                        contentW,
                                        static_cast<float> (kSettingsMidiClearHeaderH)),
                juce::Justification::centredLeft, false);

    const float midiClearRowTop = midiClearSectionTop
        + static_cast<float> (kSettingsMidiClearHeaderTopGap + kSettingsMidiClearHeaderH + kSettingsMidiClearCtrlTopGap);
    g.setFont (juce::FontOptions (11.5f));
    g.setColour (labelColour);
    g.drawText ("CC",
                juce::Rectangle<float> (controlX,
                                        midiClearRowTop,
                                        static_cast<float> (kSettingsMidiClearCcLabelW),
                                        static_cast<float> (kSettingsMidiClearRowH)),
                juce::Justification::centredLeft, false);

    // セクション区切り線 ＆ アップデート確認セクション見出し
    const float updatesSectionTop = static_cast<float> (getUpdatesSectionTop());
    g.setColour (dividerColour.withAlpha (0.8f));
    g.drawHorizontalLine (static_cast<int> (updatesSectionTop),
                          12.0f,
                          static_cast<float> (getWidth()) - 6.0f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.setColour (palette.textSecondary);
    g.drawText ("UPDATES",
                juce::Rectangle<float> (contentX,
                                        updatesSectionTop + static_cast<float> (kSettingsUpdatesHeaderTopGap),
                                        contentW,
                                        static_cast<float> (kSettingsUpdatesHeaderH)),
                juce::Justification::centredLeft, false);

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    if (debugSectionTop > 0)
    {
        const float debugTop = static_cast<float> (debugSectionTop);
        g.setColour (dividerColour.withAlpha (0.8f));
        g.drawHorizontalLine (debugSectionTop,
                              12.0f,
                              static_cast<float> (getWidth()) - 6.0f);

        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (palette.textSecondary);
        g.drawText ("DEBUG",
                    juce::Rectangle<float> (contentX,
                                            debugTop + static_cast<float> (kSettingsDebugHeaderTopGap),
                                            contentW * 0.45f,
                                            static_cast<float> (kSettingsDebugHeaderH)),
                    juce::Justification::centredLeft, false);
    }
#endif
}

void VloomAudioProcessorEditor::SettingsContentComponent::mouseMove (const juce::MouseEvent& event)
{
    const bool hovered = getLayersHeaderBounds().contains (event.position);
    if (hovered != isLayersHeaderHovered)
    {
        isLayersHeaderHovered = hovered;
        setMouseCursor (isLayersHeaderHovered ? juce::MouseCursor::PointingHandCursor
                                              : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void VloomAudioProcessorEditor::SettingsContentComponent::mouseExit (const juce::MouseEvent& event)
{
    juce::ignoreUnused (event);
    if (isLayersHeaderHovered)
    {
        isLayersHeaderHovered = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void VloomAudioProcessorEditor::SettingsContentComponent::mouseDown (const juce::MouseEvent& event)
{
    if (getLayersHeaderBounds().contains (event.position) && onToggleDisplayLayers)
        onToggleDisplayLayers();
}

VloomAudioProcessorEditor::ResetIconButton::ResetIconButton (const juce::String& name)
    : juce::Button (name)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void VloomAudioProcessorEditor::ResetIconButton::setPalette (const Theme::Palette& newPalette)
{
    palette = newPalette;
    repaint();
}

void VloomAudioProcessorEditor::ResetIconButton::paintButton (juce::Graphics& g,
                                                                bool shouldDrawButtonAsHighlighted,
                                                                bool shouldDrawButtonAsDown)
{
    const auto bounds = getLocalBounds().toFloat();
    if (shouldDrawButtonAsDown)
    {
        g.setColour (palette.accent.withAlpha (palette.isLight ? 0.24f : 0.28f));
        g.fillRoundedRectangle (bounds, 4.0f);
    }
    else if (shouldDrawButtonAsHighlighted)
    {
        g.setColour (palette.textPrimary.withAlpha (palette.isLight ? 0.10f : 0.12f));
        g.fillRoundedRectangle (bounds, 4.0f);
    }

    const juce::Colour iconColour = (shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
        ? (palette.isLight ? palette.accent.darker (0.25f) : palette.accent)
        : palette.textSecondary.interpolatedWith (Theme::getControlTextColour (palette), 0.35f);
    g.setColour (iconColour);

    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float r  = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.28f;
    const float strokeThickness = juce::jmax (1.25f, r * 0.30f);

    // 反時計回りの丸戻り矢印（↺）をベクター描画
    const float startAngle = -0.35f * juce::MathConstants<float>::pi;
    const float endAngle   =  1.22f * juce::MathConstants<float>::pi;

    juce::Path arrowPath;
    arrowPath.addCentredArc (cx, cy, r, r, 0.0f, startAngle, endAngle, true);

    const float tipX = cx + r * std::sin (startAngle);
    const float tipY = cy - r * std::cos (startAngle);
    // 始点（反時計回り先端）から弧に沿って時計回りへ戻る接線方向 (+cos, +sin) を基準に矢じりの2辺を描く
    const float backX = std::cos (startAngle);
    const float backY = std::sin (startAngle);
    const float arrowLen = r * 0.62f;
    const float wingAngle = juce::degreesToRadians (42.0f);
    const float cosW = std::cos (wingAngle);
    const float sinW = std::sin (wingAngle);

    const float wing1X = tipX + arrowLen * (backX * cosW - backY * sinW);
    const float wing1Y = tipY + arrowLen * (backX * sinW + backY * cosW);
    const float wing2X = tipX + arrowLen * (backX * cosW + backY * sinW);
    const float wing2Y = tipY + arrowLen * (-backX * sinW + backY * cosW);

    arrowPath.startNewSubPath (wing1X, wing1Y);
    arrowPath.lineTo (tipX, tipY);
    arrowPath.lineTo (wing2X, wing2Y);

    g.strokePath (arrowPath,
                  juce::PathStrokeType (strokeThickness,
                                        juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));
}

void VloomAudioProcessorEditor::updateResetButtonVisibilities()
{
    const bool showDetails = settingsContent.isExpanded();

    resetThemeButton.setVisible (audioProcessor.getThemeId() != VloomAudioProcessor::defaultThemeId);
    resetQuantizeWindowButton.setVisible (std::abs (audioProcessor.getQuantizeWindowMs() - VloomAudioProcessor::defaultQuantizeWindowMs) > 0.001);
    resetArpeggioThresholdButton.setVisible (std::abs (audioProcessor.getArpeggioThresholdMs() - VloomAudioProcessor::defaultArpeggioThresholdMs) > 0.001);

    resetLayoutModeButton.setVisible (showDetails && audioProcessor.getLayoutMode() != VloomAudioProcessor::defaultLayoutMode);
    resetHistorySizeButton.setVisible (showDetails && audioProcessor.getMaxHistorySize() != VloomAudioProcessor::defaultMaxHistorySize);
    resetShowIntervalSurfacesButton.setVisible (showDetails && audioProcessor.getShowIntervalSurfaces() != VloomAudioProcessor::defaultShowIntervalSurfaces);
    resetShowVoiceLeadingButton.setVisible (showDetails && audioProcessor.getShowVoiceLeading() != VloomAudioProcessor::defaultShowVoiceLeading);
    resetShowPastChordsButton.setVisible (showDetails && audioProcessor.getShowPastChords() != VloomAudioProcessor::defaultShowPastChords);
    resetShowGuidesButton.setVisible (showDetails && audioProcessor.getShowGuides() != VloomAudioProcessor::defaultShowGuides);
    resetShowNoteNamesButton.setVisible (showDetails && audioProcessor.getShowNoteNames() != VloomAudioProcessor::defaultShowNoteNames);
    resetAutoExposureButton.setVisible (showDetails && audioProcessor.getEnableAutoExposure() != VloomAudioProcessor::defaultEnableAutoExposure);
    resetClearTriggerNumberButton.setVisible (audioProcessor.getClearMidiTriggerNumber() != VloomAudioProcessor::defaultClearMidiTriggerNumber);
}

void VloomAudioProcessorEditor::setSettingsModalOpen (bool shouldOpen)
{
    if (isSettingsModalOpen == shouldOpen)
        return;

    isSettingsModalOpen = shouldOpen;
    if (isSettingsModalOpen)
    {
        isClearButtonHovered = false;
        isGearButtonHovered = false;
        syncSettingsFromProcessor();
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
        refreshDebugLogStats();
#endif
    }

    updateSettingsModalLayout();
    repaint();
}

void VloomAudioProcessorEditor::updateSettingsModalLayout()
{
    const float w = static_cast<float> (getWidth());
    const float h = static_cast<float> (getHeight());

    // 右端からスライドインするサイドドロワー（左側の個別リセットアイコン列を含めてゆとりのある幅を確保）
    const float drawerW = juce::jlimit (240.0f, 290.0f, w * 0.52f);
    const float slideOffsetX = (1.0f - settingsModalAlpha) * drawerW;

    modalCardBounds = juce::Rectangle<float> (w - drawerW + slideOffsetX,
                                              0.0f,
                                              drawerW,
                                              h);

    modalCloseButtonBounds = juce::Rectangle<float> (modalCardBounds.getRight() - 36.0f,
                                                     12.0f,
                                                     24.0f,
                                                     24.0f);

    const bool showControls = (settingsModalAlpha > 0.05f);
    settingsViewport.setVisible (showControls);
    settingsViewport.setInterceptsMouseClicks (isSettingsModalOpen, isSettingsModalOpen);

    if (showControls)
    {
        settingsViewport.setAlpha (settingsModalAlpha);

        const int vpX = static_cast<int> (std::round (modalCardBounds.getX()));
        const int vpY = static_cast<int> (std::round (modalCardBounds.getY() + 45.0f));
        const int vpW = static_cast<int> (std::round (modalCardBounds.getWidth()));
        const int footerLineY = static_cast<int> (std::round (modalCardBounds.getBottom() - 44.0f));
        const int vpH = juce::jmax (0, footerLineY - 2 - vpY);
        settingsViewport.setBounds (vpX, vpY, vpW, vpH);

        const bool showDetails = settingsContent.isExpanded();
        themeComboBox.setVisible (true);
        layoutModeComboBox.setVisible (showDetails);
        historySizeSlider.setVisible (showDetails);
        showIntervalSurfacesToggle.setVisible (showDetails);
        showVoiceLeadingToggle.setVisible (showDetails);
        showPastChordsToggle.setVisible (showDetails);
        showGuidesToggle.setVisible (showDetails);
        showNoteNamesToggle.setVisible (showDetails);
        autoExposureToggle.setVisible (showDetails);
        updateResetButtonVisibilities();

        clearTriggerNumberEditor.setVisible (true);

        const bool showOpenReleaseBtn = (updateCheckResult.status == UpdateChecker::Status::UpdateAvailable);
        openReleaseButton.setVisible (showOpenReleaseBtn);

        const int midiClearSectionTop = settingsContent.getMidiClearSectionTop();
        const int midiClearRowY = midiClearSectionTop + kSettingsMidiClearHeaderTopGap
                                + kSettingsMidiClearHeaderH + kSettingsMidiClearCtrlTopGap;

        const int updatesSectionTop = settingsContent.getUpdatesSectionTop();
        const int updatesBtnY = updatesSectionTop + kSettingsUpdatesHeaderTopGap + kSettingsUpdatesHeaderH + kSettingsUpdatesBtnTopGap;
        const int updatesStatusY = updatesBtnY + kSettingsUpdatesBtnH + kSettingsUpdatesItemGap;
        const int openReleaseBtnY = updatesStatusY + kSettingsUpdatesStatusH + kSettingsUpdatesItemGap;
        const int updatesSectionBottom = showOpenReleaseBtn
            ? (openReleaseBtnY + kSettingsUpdatesOpenBtnH)
            : (updatesStatusY + kSettingsUpdatesStatusH);
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
        const int debugSectionTop = updatesSectionBottom + kSettingsDebugSectionGap;
        const int debugHeaderY = debugSectionTop + kSettingsDebugHeaderTopGap;
        const int debugBtnY = debugHeaderY + kSettingsDebugHeaderH + kSettingsDebugBtnTopGap;
        const int debugToggleY = debugBtnY + kSettingsDebugBtnH + kSettingsDebugToggleTopGap;
        const int debugStatusY = debugToggleY + kSettingsDebugToggleH + kSettingsDebugStatusTopGap;
        const int contentHeight = debugStatusY + kSettingsDebugStatusH + kSettingsContentBottomPad;
        settingsContent.setDebugSectionTop (debugSectionTop);
#else
        const int contentHeight = updatesSectionBottom + kSettingsContentBottomPad;
#endif
        const int innerW = juce::jmax (1, vpW - kSettingsScrollBarGutter);

        if (settingsContent.getWidth() != innerW || settingsContent.getHeight() != contentHeight)
        {
            settingsContent.setSize (innerW, contentHeight);

            const int contentX = kSettingsLeftPad;
            const int contentW = juce::jmax (1, innerW - kSettingsLeftPad - kSettingsRightPad);
            const int resetBtnX = contentX;
            const int controlX = contentX + kSettingsResetBtnW + kSettingsResetBtnGap;
            const int controlW = juce::jmax (1, contentW - kSettingsResetBtnW - kSettingsResetBtnGap);
            const int controlResetOffsetY = (22 - kSettingsResetBtnH) / 2;
            const int toggleResetOffsetY = (kSettingsToggleH - kSettingsResetBtnH) / 2;

            themeComboBox.setBounds (controlX, kSettingsContentTopPad + 16, controlW, 22);
            quantizeWindowSlider.setBounds (controlX, kSettingsContentTopPad + kSettingsSliderRowStep + 16, controlW, 22);
            arpeggioThresholdSlider.setBounds (controlX, kSettingsContentTopPad + kSettingsSliderRowStep * 2 + 16, controlW, 22);

            resetThemeButton.setBounds (resetBtnX, kSettingsContentTopPad + 16 + controlResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);
            resetQuantizeWindowButton.setBounds (resetBtnX, kSettingsContentTopPad + kSettingsSliderRowStep + 16 + controlResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);
            resetArpeggioThresholdButton.setBounds (resetBtnX, kSettingsContentTopPad + kSettingsSliderRowStep * 2 + 16 + controlResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);

            const int presetBtnW = juce::jmax (1, (contentW - kSettingsPresetGridColGap) / 2);
            const int presetRightBtnW = juce::jmax (1, contentW - presetBtnW - kSettingsPresetGridColGap);
            for (size_t i = 0; i < presetButtons.size(); ++i)
            {
                const int row = static_cast<int> (i / 2);
                const int col = static_cast<int> (i % 2);
                const int bx = contentX + (col == 0 ? 0 : presetBtnW + kSettingsPresetGridColGap);
                const int by = kSettingsPresetsGridTop + row * (kSettingsPresetButtonH + kSettingsPresetGridRowGap);
                const int bw = (col == 0) ? presetBtnW : presetRightBtnW;
                presetButtons[i].setBounds (bx, by, bw, kSettingsPresetButtonH);
            }

            if (showDetails)
            {
                layoutModeComboBox.setBounds (controlX, kSettingsDetailsLayoutTop + 16, controlW, 22);
                historySizeSlider.setBounds (controlX, kSettingsDetailsHistoryTop + 16, controlW, 22);

                resetLayoutModeButton.setBounds (resetBtnX, kSettingsDetailsLayoutTop + 16 + controlResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);
                resetHistorySizeButton.setBounds (resetBtnX, kSettingsDetailsHistoryTop + 16 + controlResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);

                auto placeToggleRow = [&] (juce::ToggleButton& toggle, ResetIconButton& resetBtn, int rowIdx)
                {
                    const int rowY = kSettingsToggleTop + kSettingsToggleStep * rowIdx;
                    resetBtn.setBounds (resetBtnX, rowY + toggleResetOffsetY, kSettingsResetBtnW, kSettingsResetBtnH);
                    toggle.setBounds (controlX, rowY, controlW, kSettingsToggleH);
                };

                placeToggleRow (showIntervalSurfacesToggle, resetShowIntervalSurfacesButton, 0);
                placeToggleRow (showVoiceLeadingToggle, resetShowVoiceLeadingButton, 1);
                placeToggleRow (showPastChordsToggle, resetShowPastChordsButton, 2);
                placeToggleRow (showGuidesToggle, resetShowGuidesButton, 3);
                placeToggleRow (showNoteNamesToggle, resetShowNoteNamesButton, 4);
                placeToggleRow (autoExposureToggle, resetAutoExposureButton, 5);
            }

            resetClearTriggerNumberButton.setBounds (resetBtnX, midiClearRowY + (kSettingsMidiClearRowH - kSettingsResetBtnH) / 2, kSettingsResetBtnW, kSettingsResetBtnH);
            const int ccBoxW = juce::jmin (kSettingsMidiClearCcBoxW, juce::jmax (1, controlW - kSettingsMidiClearCcLabelW));
            clearTriggerNumberEditor.setBounds (controlX + kSettingsMidiClearCcLabelW, midiClearRowY, ccBoxW, kSettingsMidiClearRowH);

            checkUpdatesButton.setBounds (contentX, updatesBtnY, contentW, kSettingsUpdatesBtnH);
            updateStatusLabel.setBounds (contentX, updatesStatusY, contentW, kSettingsUpdatesStatusH);
            if (showOpenReleaseBtn)
                openReleaseButton.setBounds (contentX, openReleaseBtnY, contentW, kSettingsUpdatesOpenBtnH);

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
            const int countLabelW = juce::jmax (1, contentW - 52);
            debugLogCountLabel.setBounds (contentX + 52, debugHeaderY, countLabelW, kSettingsDebugHeaderH);

            const int dbgBtnW = juce::jmax (1, (contentW - kSettingsDebugBtnGap * 2) / 3);
            const int dbgLastBtnW = juce::jmax (1, contentW - (dbgBtnW + kSettingsDebugBtnGap) * 2);
            debugCopyLogButton.setBounds (contentX, debugBtnY, dbgBtnW, kSettingsDebugBtnH);
            debugExportLogButton.setBounds (contentX + dbgBtnW + kSettingsDebugBtnGap, debugBtnY, dbgBtnW, kSettingsDebugBtnH);
            debugClearLogButton.setBounds (contentX + (dbgBtnW + kSettingsDebugBtnGap) * 2, debugBtnY, dbgLastBtnW, kSettingsDebugBtnH);

            debugConsoleToggle.setBounds (contentX, debugToggleY, contentW, kSettingsDebugToggleH);
            debugStatusLabel.setBounds (contentX, debugStatusY, contentW, kSettingsDebugStatusH);
#endif
        }
    }
}

void VloomAudioProcessorEditor::clearDisplay()
{
    chordHistory.clear();
    chordDetector.reset();
    latestTransitionGrowth = 1.0f;
    surfaceLineTints.clear();
    cachedForegroundNotes.clear();
    cachedForegroundChord = ChordEvent();
    voiceLeadingCache.chordNotesSnapshot.clear();
    voiceLeadingCache.connections.clear();
    noteAttackImpulse.fill (0.0f);
    prevSoundingState.fill (false);
    chordAttackImpulse = 0.0f;
    adaptedExposure = 0.0f;
    exposureBloomLevel = 0.0f;
    repaint();
}

void VloomAudioProcessorEditor::drawClearButton (juce::Graphics& g)
{
    const float visibilityAlpha = juce::jlimit (0.0f, 1.0f, 1.0f - settingsModalAlpha * 1.4f);
    if (visibilityAlpha <= 0.01f)
        return;

    const float bgAlpha = (isClearButtonHovered ? 0.18f : 0.08f) * visibilityAlpha;
    g.setColour (activeTheme.textPrimary.withAlpha (bgAlpha));
    g.fillRoundedRectangle (clearButtonBounds, 6.0f);

    if (isClearButtonHovered)
    {
        g.setColour (activeTheme.accent.withAlpha (0.35f * visibilityAlpha));
        g.drawRoundedRectangle (clearButtonBounds, 6.0f, 1.0f);
    }

    const juce::Colour iconColour = (isClearButtonHovered
        ? activeTheme.textPrimary
        : (activeTheme.isLight ? activeTheme.inactiveNote.darker (0.18f) : activeTheme.inactiveNote.brighter (0.25f))).withMultipliedAlpha (visibilityAlpha);
    g.setColour (iconColour);

    const juce::Point<float> c = clearButtonBounds.getCentre();
    const float s = clearButtonBounds.getWidth();
    const float strokeW = juce::jmax (1.35f, s * 0.056f);
    const juce::PathStrokeType stroke (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // 円環上から中心へ向かう 8 本の等間隔ライン（収束・消去アイコン）
    juce::Path clearIconPath;
    constexpr int numSpokes = 8;
    const float outerRadius = s * 0.305f;
    const float innerRadius = s * 0.17f;
    for (int i = 0; i < numSpokes; ++i)
    {
        const float angle = juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (numSpokes);
        const float cosA = std::cos (angle);
        const float sinA = std::sin (angle);
        clearIconPath.startNewSubPath (c.x + cosA * outerRadius, c.y + sinA * outerRadius);
        clearIconPath.lineTo (c.x + cosA * innerRadius, c.y + sinA * innerRadius);
    }

    g.strokePath (clearIconPath, stroke);

    // ホバー時にテーマ調和の軽量ツールチップを表示
    if (isClearButtonHovered && visibilityAlpha > 0.5f)
    {
        const juce::String tipText = "Clear";
        const juce::Font tipFont (juce::FontOptions (10.0f));
        const float tipW = juce::jmax (38.0f, juce::GlyphArrangement::getStringWidth (tipFont, tipText) + 14.0f);
        const float tipH = 18.0f;
        const float tipX = juce::jlimit (4.0f,
                                         static_cast<float> (getWidth()) - tipW - 4.0f,
                                         clearButtonBounds.getCentreX() - tipW * 0.5f);
        const float tipY = clearButtonBounds.getBottom() + 5.0f;
        const juce::Rectangle<float> tipBounds (tipX, tipY, tipW, tipH);

        g.setColour (activeTheme.drawerBackground.withAlpha (0.94f * visibilityAlpha));
        g.fillRoundedRectangle (tipBounds, 4.0f);
        g.setColour (activeTheme.drawerBorder.withAlpha (0.90f * visibilityAlpha));
        g.drawRoundedRectangle (tipBounds, 4.0f, 1.0f);
        g.setFont (tipFont);
        g.setColour (activeTheme.textPrimary.withAlpha (visibilityAlpha));
        g.drawText (tipText, tipBounds, juce::Justification::centred, false);
    }
}

void VloomAudioProcessorEditor::drawSettingsGearButton (juce::Graphics& g)
{
    // ドロワー展開時はヘッダー右上の閉じる（×）ボタンにスムーズにバトンタッチする
    const float visibilityAlpha = juce::jlimit (0.0f, 1.0f, 1.0f - settingsModalAlpha * 1.4f);
    if (visibilityAlpha <= 0.01f)
        return;

    const float bgAlpha = (isGearButtonHovered ? 0.18f : 0.08f) * visibilityAlpha;
    g.setColour (activeTheme.textPrimary.withAlpha (bgAlpha));
    g.fillRoundedRectangle (gearButtonBounds, 6.0f);

    if (isGearButtonHovered)
    {
        g.setColour (activeTheme.accent.withAlpha (0.35f * visibilityAlpha));
        g.drawRoundedRectangle (gearButtonBounds, 6.0f, 1.0f);
    }

    const juce::Point<float> c = gearButtonBounds.getCentre();
    const float outerR = gearButtonBounds.getWidth() * 0.30f;
    const float innerR = outerR * 0.72f;
    const float holeR  = outerR * 0.36f;
    constexpr int numTeeth = 8;

    juce::Path gearPath;
    const int totalSteps = numTeeth * 4;
    for (int i = 0; i < totalSteps; ++i)
    {
        const float angle = static_cast<float> (i) * juce::MathConstants<float>::twoPi / static_cast<float> (totalSteps);
        const bool isOuter = ((i % 4) == 0 || (i % 4) == 1);
        const float r = isOuter ? outerR : innerR;
        const float px = c.x + std::cos (angle) * r;
        const float py = c.y + std::sin (angle) * r;
        if (i == 0)
            gearPath.startNewSubPath (px, py);
        else
            gearPath.lineTo (px, py);
    }
    gearPath.closeSubPath();
    gearPath.addCentredArc (c.x, c.y, holeR, holeR, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
    gearPath.closeSubPath();
    gearPath.setUsingNonZeroWinding (false);

    const juce::Colour iconColour = (isGearButtonHovered
        ? activeTheme.textPrimary
        : (activeTheme.isLight ? activeTheme.inactiveNote.darker (0.18f) : activeTheme.inactiveNote.brighter (0.25f))).withMultipliedAlpha (visibilityAlpha);
    g.setColour (iconColour);
    g.fillPath (gearPath);

    // 新バージョン検知時は歯車ボタン右上に通知ドットバッジを表示
    if (updateCheckResult.status == UpdateChecker::Status::UpdateAvailable)
    {
        const float badgeDiameter = gearButtonBounds.getWidth() * 0.27f;
        const float badgeRadius = badgeDiameter * 0.5f;
        const float badgeCx = gearButtonBounds.getRight() - badgeRadius * 0.85f;
        const float badgeCy = gearButtonBounds.getY() + badgeRadius * 0.85f;
        const juce::Rectangle<float> badgeRect (badgeCx - badgeRadius,
                                                badgeCy - badgeRadius,
                                                badgeDiameter,
                                                badgeDiameter);

        const float ringThickness = juce::jmax (1.2f, gearButtonBounds.getWidth() * 0.055f);
        g.setColour (activeTheme.background.withMultipliedAlpha (visibilityAlpha));
        g.fillEllipse (badgeRect.expanded (ringThickness));

        g.setColour (activeTheme.intervalColours[6].withMultipliedAlpha (visibilityAlpha));
        g.fillEllipse (badgeRect);
    }
}

void VloomAudioProcessorEditor::drawSettingsModalOverlay (juce::Graphics& g)
{
    const float a = juce::jlimit (0.0f, 1.0f, settingsModalAlpha);

    const juce::Colour shadowColour  = activeTheme.isLight
        ? juce::Colour (0x36000000)
        : activeTheme.background.darker (0.65f);
    const juce::Colour dividerColour = Theme::getDividerColour (activeTheme);

    // 1. ドロワー左外側のソフトドロップシャドウ（全画面暗転バックドロップは廃止し、ライブプレビュー性を維持）
    const float shadowWidth = 24.0f;
    juce::ColourGradient shadowGrad (
        shadowColour.withAlpha (0.0f),      modalCardBounds.getX() - shadowWidth, 0.0f,
        shadowColour.withAlpha (0.48f * a), modalCardBounds.getX(), 0.0f,
        false);
    g.setGradientFill (shadowGrad);
    g.fillRect (modalCardBounds.getX() - shadowWidth,
                modalCardBounds.getY(),
                shadowWidth,
                modalCardBounds.getHeight());

    // 2. 右端サイドドロワー本体（テーマに応じた半透明ガラス調サーフェス）
    g.setColour (activeTheme.drawerBackground.withAlpha (0.86f * a));
    g.fillRect (modalCardBounds);

    // 左端の境界線（ボーダー）と微かなインナーハイライト
    g.setColour (activeTheme.drawerBorder.withAlpha (0.88f * a));
    g.drawLine (modalCardBounds.getX(), modalCardBounds.getY(),
                modalCardBounds.getX(), modalCardBounds.getBottom(), 1.2f);

    g.setColour (activeTheme.accent.withAlpha (0.14f * a));
    g.drawLine (modalCardBounds.getX() + 1.0f, modalCardBounds.getY(),
                modalCardBounds.getX() + 1.0f, modalCardBounds.getBottom(), 1.0f);

    // 3. ヘッダータイトルと閉じるボタン（×）
    const float contentX = modalCardBounds.getX() + 14.0f;
    const float contentW = modalCardBounds.getWidth() - 28.0f;

    const juce::Rectangle<float> headerArea (contentX,
                                             modalCardBounds.getY() + 11.0f,
                                             contentW - 28.0f,
                                             26.0f);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.setColour (activeTheme.textPrimary.withAlpha (a));
    g.drawText ("Settings", headerArea, juce::Justification::centredLeft, false);

    // ヘッダー区切り線
    const float headerLineY = modalCardBounds.getY() + 44.0f;
    g.setColour (dividerColour.withAlpha (a));
    g.drawHorizontalLine (static_cast<int> (headerLineY),
                          modalCardBounds.getX() + 12.0f,
                          modalCardBounds.getRight() - 12.0f);

    // 閉じる（×）ボタン
    if (isCloseButtonHovered)
    {
        g.setColour (activeTheme.textPrimary.withAlpha (0.14f * a));
        g.fillRoundedRectangle (modalCloseButtonBounds, 5.0f);
    }
    g.setColour ((isCloseButtonHovered ? activeTheme.textPrimary : activeTheme.textSecondary).withAlpha (a));
    const juce::Point<float> closeCenter = modalCloseButtonBounds.getCentre();
    const float crossHalf = 4.5f;
    g.drawLine (closeCenter.x - crossHalf, closeCenter.y - crossHalf,
                closeCenter.x + crossHalf, closeCenter.y + crossHalf, 1.6f);
    g.drawLine (closeCenter.x + crossHalf, closeCenter.y - crossHalf,
                closeCenter.x - crossHalf, closeCenter.y + crossHalf, 1.6f);

    // 4. フッター区切り線 ＆ About（バージョン・ビルド情報）表示
    // （各スライダー・トグル項目のラベルは settingsViewport 内の SettingsContentComponent::paint で描画）
    const float footerLineY = modalCardBounds.getBottom() - 44.0f;
    g.setColour (dividerColour.withAlpha (a));
    g.drawHorizontalLine (static_cast<int> (footerLineY),
                          modalCardBounds.getX() + 12.0f,
                          modalCardBounds.getRight() - 12.0f);

    const juce::Rectangle<float> aboutBounds (contentX,
                                              modalCardBounds.getBottom() - 36.0f,
                                              contentW,
                                              28.0f);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (activeTheme.textSecondary.withAlpha (a));
    const juce::String versionTitle = "VLOOM v" + juce::String (VloomVersion::kDisplayVersion);
    g.drawText (versionTitle, aboutBounds.withHeight (14.0f), juce::Justification::centredLeft, false);

    g.setFont (juce::FontOptions (9.5f));
    g.setColour (activeTheme.textSecondary.withAlpha (0.70f * a));
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    const juce::String buildInfo = "Debug Build (" + juce::String (__DATE__) + ")";
#else
    const juce::String buildInfo = "Release Build (" + juce::String (__DATE__) + ")";
#endif
    g.drawText (buildInfo, aboutBounds.withTrimmedTop (14.0f), juce::Justification::centredLeft, false);
}

void VloomAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    const juce::Point<float> pos = event.position;

    if (isSettingsModalOpen)
    {
        if (modalCloseButtonBounds.contains (pos) || gearButtonBounds.contains (pos) || !modalCardBounds.contains (pos))
        {
            setSettingsModalOpen (false);
            return;
        }
    }
    else if (gearButtonBounds.contains (pos))
    {
        setSettingsModalOpen (true);
        return;
    }
    else if (clearButtonBounds.contains (pos))
    {
        clearDisplay();
        return;
    }
}

void VloomAudioProcessorEditor::mouseMove (const juce::MouseEvent& event)
{
    const juce::Point<float> pos = event.position;
    const bool newGearHover = !isSettingsModalOpen && gearButtonBounds.contains (pos);
    const bool newClearHover = !isSettingsModalOpen && clearButtonBounds.contains (pos);
    const bool newCloseHover = isSettingsModalOpen && (modalCloseButtonBounds.contains (pos) || gearButtonBounds.contains (pos));

    if (newGearHover != isGearButtonHovered
        || newClearHover != isClearButtonHovered
        || newCloseHover != isCloseButtonHovered)
    {
        isGearButtonHovered = newGearHover;
        isClearButtonHovered = newClearHover;
        isCloseButtonHovered = newCloseHover;
        setMouseCursor ((isGearButtonHovered || isClearButtonHovered || isCloseButtonHovered)
                            ? juce::MouseCursor::PointingHandCursor
                            : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void VloomAudioProcessorEditor::mouseExit (const juce::MouseEvent& event)
{
    juce::ignoreUnused (event);
    if (isGearButtonHovered || isClearButtonHovered || isCloseButtonHovered)
    {
        isGearButtonHovered = false;
        isClearButtonHovered = false;
        isCloseButtonHovered = false;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }
}
