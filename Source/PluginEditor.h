/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ChordBoundaryDetector.h"
#include "ChordEvent.h"
#include "AppVersion.h"
#include "ChordHistoryQueue.h"
#include "HarmonicColour.h"
#include "IntervalSurface.h"
#include "PerspectiveProjection.h"
#include "SplitResolution.h"
#include "Theme.h"
#include "UpdateChecker.h"
#include "VoiceLeadingSolver.h"
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
#include "DebugMidiLogger.h"
#include <memory>
#endif
#include <array>
#include <vector>
#include <map>
#include <cmath>

//==============================================================================
/**
*/
class VloomAudioProcessorEditor  : public juce::AudioProcessorEditor, public juce::Timer
{
public:
    VloomAudioProcessorEditor (VloomAudioProcessor&);
    ~VloomAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;
    
    void timerCallback() override;

    ChordBoundaryDetector& getChordDetector() noexcept { return chordDetector; }
    ChordHistoryQueue& getChordHistory() noexcept { return chordHistory; }
    const ChordHistoryQueue& getChordHistory() const noexcept { return chordHistory; }
    PerspectiveProjection& getProjection() noexcept { return projection; }
    const PerspectiveProjection& getProjection() const noexcept { return projection; }

    /**
     * 五度圏上の距離（1〜6）に応じたインターバルカラーを取得
     * @param dist 五度圏上の距離（1〜6）
     * @param depthAlpha 深度フェードやアクティブ状態に応じたアルファ倍率（0.0f〜1.0f）
     */
    juce::Colour getIntervalColour (int dist, float depthAlpha = 1.0f) const
    {
        const int clampedDist = juce::jlimit (0, 6, dist);
        const juce::Colour baseColour = activeTheme.intervalColours[static_cast<size_t> (clampedDist)];
        return baseColour.withMultipliedAlpha (juce::jlimit (0.0f, 1.0f, depthAlpha));
    }

    /** 指定したカラーテーマをエディタ全体および設定ドロワーUIへ即時反映する */
    void applyTheme (Theme::ThemeId id);

    /**
     * 深度 Z に応じた空気遠近法（Aerial Perspective）のフォグブレンド率（0.0f〜0.88f）を計算
     * @param z          深度（0.0f = 最前面、正の値 = 奥）
     * @param resistance 減衰耐性（0.0f = 標準減衰、0.5f〜0.65f = トライトーン等の緊張音程・骨格）
     */
    float getAerialFogFactor (float z, float resistance = 0.0f) const noexcept
    {
        if (z <= 0.0f)
            return 0.0f;

        const float normalizedZ = getNormalizedDepthZ (z);

        // 距離に応じた滑らかな大気減衰カーブ（手前はクリア、中〜奥でスレート背景へ溶け込む）
        const float baseFog = 1.0f - std::exp (-2.2f * normalizedZ);
        const float clampedResistance = juce::jlimit (0.0f, 0.85f, resistance);

        return juce::jlimit (0.0f, 0.88f, baseFog * (1.0f - clampedResistance));
    }

    /**
     * 深度 Z に応じた被写界深度（Depth of Field）のボケ率（0.0f = ピント合焦、1.0f = 最大ボケ）を計算
     */
    float getDepthOfFieldBlurFactor (float z) const noexcept
    {
        if (z <= 0.0f)
            return 0.0f;

        const float normalizedZ = getNormalizedDepthZ (z);

        // 1世代奥から緩やかにボケ始め、中〜奥で滑らかにピントが外れる光学レンズ特性を近似
        return juce::jlimit (0.0f, 1.0f, 1.0f - std::exp (-2.6f * normalizedZ));
    }

    /**
     * 空気遠近法（OKLab での彩度低下 ＋ 背景スレートチャコールへの OKLab ブレンド ＋ アルファ減衰）を適用した色を返す
     * @param baseColour 元の描画色
     * @param z          深度（0.0f = 最前面）
     * @param alpha      不透明度（0.0f〜1.0f）
     * @param resistance 空気遠近に対する耐性（トライトーンやベースラインは奥でも色味・発光を残す）
     */
    juce::Colour applyAerialPerspective (juce::Colour baseColour,
                                         float z,
                                         float alpha,
                                         float resistance = 0.0f) const noexcept
    {
        const float clampedAlpha = juce::jlimit (0.0f, 1.0f, alpha);
        if (z <= 0.001f)
            return baseColour.withMultipliedAlpha (clampedAlpha);

        const float fog = getAerialFogFactor (z, resistance);

        // 1. 奥へ行くほど知覚上の彩度（OKLab a, b）を落として大気の霞み感を出す
        const float chromaMultiplier = juce::jlimit (0.20f, 1.0f, 1.0f - fog * 0.58f);

        // 2. 背景色（スレートチャコール）へ OKLab で補間してコントラストを減衰させる
        const float bgBlendRatio = juce::jlimit (0.0f, 0.78f, fog * 0.72f);

        const HarmonicColour::OkLab baseLab = HarmonicColour::toOkLab (baseColour);

        const float scaledA = baseLab.a * chromaMultiplier;
        const float scaledB = baseLab.b * chromaMultiplier;
        const HarmonicColour::OkLab foggedLab {
            baseLab.L + (cachedBgLab.L - baseLab.L) * bgBlendRatio,
            scaledA   + (cachedBgLab.a - scaledA)   * bgBlendRatio,
            scaledB   + (cachedBgLab.b - scaledB)   * bgBlendRatio
        };

        return HarmonicColour::fromOkLab (foggedLab, clampedAlpha * baseColour.getFloatAlpha());
    }

    /**
     * 背景色の知覚明度 (OKLab L) とテーマ設定に応じた、発光・ボケ・オーラ要素の可視係数 (0.0〜1.0) を返す。
     * 加算光は背景が明るいほどコントラストを失って背景へ溶けるため、白背景では自然に非表示となる。
     */
    float getBackgroundGlowFactor() const noexcept
    {
        return cachedGlowFactor;
    }

private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    VloomAudioProcessor& audioProcessor;
    
    ChordBoundaryDetector chordDetector;
    ChordHistoryQueue chordHistory { 8, 1.0f };
    PerspectiveProjection projection;

    // 最新コード遷移の声部線・リボンが奥から手前へ伸びるアニメーション進捗（線形 0.0〜1.0）
    static constexpr float kTransitionGrowthDurationSec = 0.65f;
    float latestTransitionGrowth { 1.0f };

    /**
     * 深度 Z を履歴の最大深度に対して 0.0f〜1.0f に正規化して返す
     */
    float getNormalizedDepthZ (float z) const noexcept
    {
        const float maxZ = std::max (1.0f, static_cast<float> (chordHistory.getMaxHistorySize()) * chordHistory.getZSpacing());
        return juce::jlimit (0.0f, 1.0f, z / maxZ);
    }

    // Zソート（ペインターズアルゴリズム）描画用ヘルパー
    void drawBackgroundGuides (juce::Graphics& g);
    void drawPastChordLayers (juce::Graphics& g);
    void drawVoiceLeadingConnections (juce::Graphics& g);
    void drawIntervalSurfaces (juce::Graphics& g, const std::vector<VoiceLeadingConnection>& connections);

    // インターバル・サーフェス（光膜リボン）：世代遷移 → リボン候補 → 1枚の形状別描画 → グラデーション塗り
    void drawTransitionSurfaces (juce::Graphics& g,
                                 const ChordEvent& fromChord,
                                 const ChordEvent& toChord,
                                 int fromIdx,
                                 int toIdx,
                                 std::vector<VoiceLeadingConnection>& rawGroup,
                                 const std::vector<SplitResolution::Resolution>& splitResolutions);
    void drawSplitResolutionSurfaces (juce::Graphics& g,
                                      const std::deque<ChordEvent>& chords,
                                      const std::vector<SplitResolution::Resolution>& splitResolutions);
    std::vector<std::pair<int, int>> drawPairSurfaces (juce::Graphics& g,
                                                       const IntervalSurface::TransitionContext& ctx,
                                                       const ChordEvent& fromChord,
                                                       const ChordEvent& toChord,
                                                       std::vector<VoiceLeadingConnection>& rawGroup,
                                                       bool tritoneOnly);
    void drawConvergenceSurfaces (juce::Graphics& g,
                                  const IntervalSurface::TransitionContext& ctx,
                                  const ChordEvent& fromChord,
                                  const ChordEvent& toChord,
                                  const std::vector<VoiceLeadingConnection>& rawGroup,
                                  const std::vector<SplitResolution::Resolution>& splitResolutions,
                                  const std::vector<std::pair<int, int>>& claimedPairs);
    void drawIntervalSurface (juce::Graphics& g,
                              const IntervalSurface::Style& style,
                              const IntervalSurface::Quad& quad);
    void fillCrossedVoiceSurface (juce::Graphics& g,
                                  const IntervalSurface::Style& style,
                                  const IntervalSurface::Quad& quad,
                                  juce::Point<float> crossPt,
                                  float ta,
                                  float tb);
    void fillCrossedChordEdgeSurface (juce::Graphics& g,
                                      const IntervalSurface::Style& style,
                                      const IntervalSurface::Quad& quad,
                                      juce::Point<float> crossPt);
    void fillConvexSurface (juce::Graphics& g,
                            const IntervalSurface::Style& style,
                            const IntervalSurface::Quad& quad);
    void fillSurfaceWithAurora (juce::Graphics& g,
                                const IntervalSurface::Style& style,
                                const juce::Path& shapePath,
                                const IntervalSurface::AuroraFill& fill);
    juce::Colour getSurfaceColour (const IntervalSurface::Style& style, float tNorm, float alpha) const;

    // リボンの縁になった声部線へ、リボンの色をわずかに混ぜるための記録（毎フレーム、リボン描画時に更新し、線の描画時に参照）
    void recordSurfaceLineTint (const VoiceLeadingConnection& conn, const IntervalSurface::Style& style);
    std::map<IntervalSurface::ThreadKey, IntervalSurface::LineTint> surfaceLineTints;
    void drawSingleVoiceLeadingThread (juce::Graphics& g,
                                       const VoiceLeadingConnection& conn,
                                       float fromZ,
                                       float toZ,
                                       float fromAlpha,
                                       float toAlpha,
                                       bool isLatestTransition,
                                       float growthProgress = 1.0f,
                                       float retractProgress = 0.0f);
    void drawForegroundChordLayer (juce::Graphics& g);
    void drawChordRingAndPolygon (juce::Graphics& g, const ChordEvent& chord, float effectiveAlpha, bool isForeground);
    juce::String getNoteNameForCircleIndex (int circleIdx) const;

    /**
     * 発光インパルス（0.0f〜1.0f）に応じて OKLab 明度上昇と微かな白混色を適用した色を返す
     */
    juce::Colour applyGlowImpulse (juce::Colour base, float impulse) const noexcept;

    /** シーン総光量に応じたカメラ明順応（自動露出遅延）のブルーム・ハレーションオーバーレイを描画する */
    void drawAutoExposureOverlay (juce::Graphics& g);

    // 表示クリア＆設定パネル（右上クリア／歯車アイコン＆右端半透明サイドドロワー）描画・制御ヘルパー
    void clearDisplay();
    void drawClearButton (juce::Graphics& g);
    void drawSettingsGearButton (juce::Graphics& g);
    void drawSettingsModalOverlay (juce::Graphics& g);
    void updateSettingsModalLayout();
    void syncSettingsFromProcessor();
    void refreshUpdateCheckerState();
    void updateUpdateStatusAppearance();
    void updatePresetSelectionUI();
    void updateResetButtonVisibilities();
    void setSettingsModalOpen (bool shouldOpen);
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    void refreshDebugLogStats();
#endif

    bool isSettingsModalOpen { false };
    bool isGearButtonHovered { false };
    bool isClearButtonHovered { false };
    bool isCloseButtonHovered { false };
    float settingsModalAlpha { 0.0f };
    uint32_t lastSyncedSettingsRevision { 0 };
    uint32_t lastHandledClearTriggerCount { 0 };

    // GitHub Releases 連携による非同期アップデート確認
    UpdateChecker updateChecker { VloomVersion::kDisplayVersion };
    uint32_t lastUpdateCheckerRevision { 0 };
    UpdateChecker::Result updateCheckResult;

    juce::Rectangle<float> clearButtonBounds;
    juce::Rectangle<float> gearButtonBounds;
    juce::Rectangle<float> modalCardBounds;
    juce::Rectangle<float> modalCloseButtonBounds;

    class SettingsContentComponent : public juce::Component
    {
    public:
        void paint (juce::Graphics& g) override;
        void mouseMove (const juce::MouseEvent& event) override;
        void mouseExit (const juce::MouseEvent& event) override;
        void mouseDown (const juce::MouseEvent& event) override;

        void setExpanded (bool shouldExpand);
        bool isExpanded() const noexcept { return expanded; }
        void setPalette (const Theme::Palette& newPalette);
        int getMidiClearSectionTop() const noexcept;
        int getUpdatesSectionTop() const noexcept;
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
        void setDebugSectionTop (int y) noexcept;
#endif

        void setCurrentPresetName (const juce::String& name);

        std::function<void()> onToggleDisplayLayers;

    private:
        juce::Rectangle<float> getLayersHeaderBounds() const noexcept;

        Theme::Palette palette { Theme::getTheme (Theme::ThemeId::DarkSlate) };
        bool expanded { false };
        bool isLayersHeaderHovered { false };
        juce::String currentPresetName { "Standard" };
#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
        int debugSectionTop { 0 };
#endif
    };

    juce::ComboBox themeComboBox;
    juce::Slider historySizeSlider;
    juce::Slider quantizeWindowSlider;
    juce::Slider arpeggioThresholdSlider;
    juce::ComboBox layoutModeComboBox;

    std::array<juce::TextButton, 4> presetButtons;

    juce::ToggleButton showIntervalSurfacesToggle { "Interval Ribbons" };
    juce::ToggleButton showVoiceLeadingToggle { "Voice Leading Lines" };
    juce::ToggleButton showPastChordsToggle { "Past Chord Tunnel" };
    juce::ToggleButton showGuidesToggle { "Background Guides" };
    juce::ToggleButton showNoteNamesToggle { "Note Name Labels" };
    juce::ToggleButton autoExposureToggle { "Auto Exposure" };

    juce::TextEditor clearTriggerNumberEditor;

    juce::TextButton checkUpdatesButton { "Check for Updates" };
    juce::Label updateStatusLabel;
    juce::TextButton openReleaseButton { "Open Release Page" };

#if JUCE_DEBUG || defined(_DEBUG) || defined(DEBUG)
    DebugMidiLogger debugMidiLogger;
    uint64_t lastDebugLogRevision { static_cast<uint64_t> (-1) };
    double lastDebugFeedbackTimeMs { 0.0 };
    juce::String debugFeedbackMessage;
    std::unique_ptr<juce::FileChooser> debugLogFileChooser;

    juce::Label debugLogCountLabel;
    juce::TextButton debugCopyLogButton { "Copy" };
    juce::TextButton debugExportLogButton { "Export" };
    juce::TextButton debugClearLogButton { "Clear" };
    juce::ToggleButton debugConsoleToggle { "Console DBG" };
    juce::Label debugStatusLabel;
#endif

    SettingsContentComponent settingsContent;
    juce::Viewport settingsViewport;

    class ResetIconButton : public juce::Button
    {
    public:
        explicit ResetIconButton (const juce::String& name);
        void setPalette (const Theme::Palette& newPalette);

    protected:
        void paintButton (juce::Graphics& g,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    private:
        Theme::Palette palette { Theme::getTheme (Theme::ThemeId::DarkSlate) };
    };

    ResetIconButton resetThemeButton { "Reset Theme" };
    ResetIconButton resetQuantizeWindowButton { "Reset Quantize Window" };
    ResetIconButton resetArpeggioThresholdButton { "Reset Arpeggio Window" };
    ResetIconButton resetLayoutModeButton { "Reset Layout Mode" };
    ResetIconButton resetHistorySizeButton { "Reset History Generations" };
    ResetIconButton resetShowIntervalSurfacesButton { "Reset Interval Ribbons" };
    ResetIconButton resetShowVoiceLeadingButton { "Reset Voice Leading Lines" };
    ResetIconButton resetShowPastChordsButton { "Reset Past Chord Tunnel" };
    ResetIconButton resetShowGuidesButton { "Reset Background Guides" };
    ResetIconButton resetShowNoteNamesButton { "Reset Note Name Labels" };
    ResetIconButton resetAutoExposureButton { "Reset Auto Exposure" };
    ResetIconButton resetClearTriggerNumberButton { "Reset Clear Trigger CC" };

    juce::Rectangle<float> drawingArea;
    juce::Point<float> circleCenter;
    float circleRadius { 0.0f };
    float circleDiameter { 0.0f };
    float circleThickness { 0.0f };

    float labelCircle_size { 0.0f };
    float labelCircle_fontsize { 0.0f };

    float pitchLine_thickness { 0.0f };
    float pitchPoint_radius { 0.0f };
    float pitchPoint_diameter { 0.0f };
    
    // 五度圏順（Cから時計回り）の音名
    const juce::StringArray circleNoteNames
        { "C", "G", "D", "A", "E", "B", "Gb", "Db", "Ab", "Eb", "Bb", "F" };

    // 半音環順（ピッチクラス 0=C から時計回り）の音名
    const std::array<juce::String, 12> chromaticNoteNames
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    
    // 現在適用中のカラーテーマパレット（デフォルトは Dark Slate）および派生キャッシュ
    Theme::Palette activeTheme { Theme::getTheme (Theme::ThemeId::DarkSlate) };
    HarmonicColour::OkLab cachedBgLab {};
    float cachedGlowFactor { 1.0f };
    void updateThemeDerivedCache() noexcept
    {
        cachedBgLab = HarmonicColour::toOkLab (activeTheme.background);
        if (!activeTheme.enableGlow)
        {
            cachedGlowFactor = 0.0f;
            return;
        }

        if (cachedBgLab.L <= 0.25f)
            cachedGlowFactor = 1.0f;
        else if (cachedBgLab.L >= 0.72f)
            cachedGlowFactor = 0.0f;
        else
        {
            const float t = (cachedBgLab.L - 0.25f) / (0.72f - 0.25f);
            cachedGlowFactor = (1.0f - t) * (1.0f - t);
        }
    }
    juce::LookAndFeel_V4 themeLookAndFeel;

    // 60Hz描画ループ高速化・ゼロアロケーション用キャッシュ
    std::vector<int> cachedForegroundNotes;
    ChordEvent cachedForegroundChord;

    struct MultiGenVoiceLeadingCache
    {
        std::vector<std::vector<int>> chordNotesSnapshot;
        std::vector<VoiceLeadingConnection> connections;
    };
    MultiGenVoiceLeadingCache voiceLeadingCache;

    // 打鍵・コード確定時の発光インパルス＆指数減衰エンベロープ（60Hz timerCallback で更新）
    std::array<float, 12> noteAttackImpulse {};
    std::array<bool, 12> prevSoundingState {};
    float chordAttackImpulse { 0.0f };
    double lastTimerTimeMs { 0.0 };

    // カメラ明順応（自動露出遅延）状態（60Hz timerCallback で更新、UIレイヤーより下のみに適用）
    float adaptedExposure { 0.0f };
    float exposureBloomLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VloomAudioProcessorEditor)
};
