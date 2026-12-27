/*
  ==============================================================================

    Theme.h
    VLOOM - カラーテーマ（プリセットパレット）定義

    五度圏リング・声部線・インターバルリボン・設定ドロワーで使用する色を
    テーマ単位で一元管理するヘッダーオンリー定義。

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>

namespace Theme
{
    /** 利用可能なカラーテーマ ID */
    enum class ThemeId : int
    {
        DarkSlate = 0,
        CyberpunkNeon = 1,
        ClassicMonochrome = 2,
        MidnightBlue = 3,
        PastelKawaii = 4
    };

    inline constexpr int themeCount = 5;

    /** 1 テーマ分の完全カラーパレット */
    struct Palette
    {
        juce::Colour background;
        juce::Colour circle;
        juce::Colour guideGrid;
        juce::Colour inactiveNote;
        juce::Colour inactiveDot;
        juce::Colour pointRoot;
        juce::Colour pointNormal;
        juce::Colour accent;
        juce::Colour pivotStart;
        juce::Colour pivotEnd;
        juce::Colour drawerBackground;
        juce::Colour drawerBorder;
        juce::Colour textPrimary;
        juce::Colour textSecondary;
        std::array<juce::Colour, 7> intervalColours;
    };

    /** 整数のテーマ ID を有効範囲（0 .. themeCount - 1）へ丸める */
    inline int clampThemeId (int raw) noexcept
    {
        return juce::jlimit (0, themeCount - 1, raw);
    }

    /** テーマ ID に対応する UI 表示名を返す */
    inline juce::String getThemeName (ThemeId id)
    {
        switch (id)
        {
            case ThemeId::DarkSlate:         return "Dark Slate";
            case ThemeId::CyberpunkNeon:     return "Cyberpunk Neon";
            case ThemeId::ClassicMonochrome: return "Pure Monochrome";
            case ThemeId::MidnightBlue:      return "Midnight Blue";
            case ThemeId::PastelKawaii:      return "Pastel Kawaii";
        }

        return "Dark Slate";
    }

    /** 指定テーマのカラーパレットを返す */
    inline Palette getTheme (ThemeId id)
    {
        switch (id)
        {
            case ThemeId::CyberpunkNeon:
                // ディープ・オブシディアンバイオレット背景 ＋ マゼンタ/シアン/エレクトリックライム
                return {
                    juce::Colour (0xff0b0916), // background
                    juce::Colour (0xff281b44), // circle
                    juce::Colour (0x2a05d9e8), // guideGrid
                    juce::Colour (0xff6e5a8f), // inactiveNote
                    juce::Colour (0xff23163b), // inactiveDot
                    juce::Colour (0xffff2a6d), // pointRoot
                    juce::Colour (0xfff8f4ff), // pointNormal
                    juce::Colour (0xff05d9e8), // accent
                    juce::Colour (0xff72f5ff), // pivotStart
                    juce::Colour (0xff05d9e8), // pivotEnd
                    juce::Colour (0xff110c21), // drawerBackground
                    juce::Colour (0xff4b2678), // drawerBorder
                    juce::Colour (0xfff8f4ff), // textPrimary
                    juce::Colour (0xffa78bfa), // textSecondary
                    {
                        juce::Colour (0xff05d9e8), // 0: 完全1度/8度（ネオンシアン）
                        juce::Colour (0xff00f0ff), // 1: 完全5度/4度（エレクトリックアクア）
                        juce::Colour (0xfffee440), // 2: 長2度/短7度（アシッドイエロー）
                        juce::Colour (0xffb565ff), // 3: 短3度/長6度（エレクトリックバイオレット）
                        juce::Colour (0xff39ff14), // 4: 長3度/短6度（エレクトリックライム）
                        juce::Colour (0xffff6d00), // 5: 短2度/長7度（ネオンタンジェリン）
                        juce::Colour (0xffff2a6d)  // 6: トライトーン（ネオンクリムゾン）
                    }
                };

            case ThemeId::ClassicMonochrome:
                // 純粋な漆黒 × 純白の超シンプル・ミニマルモノクローム（無彩色階調のみ）
                return {
                    juce::Colour (0xff09090b), // background（漆黒）
                    juce::Colour (0xff27272a), // circle（ミニマルリング）
                    juce::Colour (0x1effffff), // guideGrid（繊細な白ガイド）
                    juce::Colour (0xff52525b), // inactiveNote（ニュートラルグレー）
                    juce::Colour (0xff1f1f23), // inactiveDot
                    juce::Colour (0xffffffff), // pointRoot（純白）
                    juce::Colour (0xffd4d4d8), // pointNormal（ライトシルバー）
                    juce::Colour (0xfff4f4f5), // accent（クリスプホワイト）
                    juce::Colour (0xffffffff), // pivotStart
                    juce::Colour (0xffa1a1aa), // pivotEnd
                    juce::Colour (0xff0f0f12), // drawerBackground
                    juce::Colour (0xff2e2e33), // drawerBorder
                    juce::Colour (0xfffafafa), // textPrimary
                    juce::Colour (0xff8e8e98), // textSecondary
                    {
                        juce::Colour (0xffffffff), // 0: 完全1度/8度（純白）
                        juce::Colour (0xffe4e4e7), // 1: 完全5度/4度（ブライトシルバー）
                        juce::Colour (0xffa1a1aa), // 2: 長2度/短7度（ミディアムグレー）
                        juce::Colour (0xffd4d4d8), // 3: 短3度/長6度（クールシルバー）
                        juce::Colour (0xffc4c4cc), // 4: 長3度/短6度（ソフトシルバー）
                        juce::Colour (0xff8c8c96), // 5: 短2度/長7度（スレートグレー）
                        juce::Colour (0xfff4f4f5)  // 6: トライトーン（高コントラストホワイト）
                    }
                };

            case ThemeId::PastelKawaii:
                // ゆめかわナイト × マカロンパステル（ストロベリーピンク・ミント・ベビーブルー・ラベンダー）
                return {
                    juce::Colour (0xff191324), // background（深いベリープラム）
                    juce::Colour (0xff3a2c52), // circle（ふんわりバイオレットリング）
                    juce::Colour (0x24ffd6ec), // guideGrid（ソフトシュガーピンク）
                    juce::Colour (0xff866fa3), // inactiveNote（ダスティラベンダー）
                    juce::Colour (0xff2c2040), // inactiveDot
                    juce::Colour (0xffff85c0), // pointRoot（ストロベリーミルクピンク）
                    juce::Colour (0xfffff5fa), // pointNormal（マシュマロホワイト）
                    juce::Colour (0xff8ce6ff), // accent（ベビーラムネブルー）
                    juce::Colour (0xffffb8df), // pivotStart（コットンキャンディピンク）
                    juce::Colour (0xff9befff), // pivotEnd（パステルスカイ）
                    juce::Colour (0xff211830), // drawerBackground（スイートプラム）
                    juce::Colour (0xff564075), // drawerBorder（ラベンダーグレーズ）
                    juce::Colour (0xfffff5fa), // textPrimary（クリームホワイト）
                    juce::Colour (0xffcfaee8), // textSecondary（パステルライラック）
                    {
                        juce::Colour (0xffff9ed2), // 0: 完全1度/8度（ピーチブロッサムピンク）
                        juce::Colour (0xff8ce6ff), // 1: 完全5度/4度（ベビーラムネブルー）
                        juce::Colour (0xffffea94), // 2: 長2度/短7度（レモンクリーム）
                        juce::Colour (0xffc9a8ff), // 3: 短3度/長6度（ゆめかわラベンダー）
                        juce::Colour (0xff8af2d4), // 4: 長3度/短6度（パステルミント）
                        juce::Colour (0xffffb3a7), // 5: 短2度/長7度（アプリコットピーチ）
                        juce::Colour (0xffff70b8)  // 6: トライトーン（キャンディベリーピンク）
                    }
                };

            case ThemeId::MidnightBlue:
                // ディープサファイア背景 ＋ クールアイス/アンバー/コーラルの調和パレット
                return {
                    juce::Colour (0xff0b132b), // background
                    juce::Colour (0xff1f305e), // circle
                    juce::Colour (0x24b8d8f8), // guideGrid
                    juce::Colour (0xff5c7399), // inactiveNote
                    juce::Colour (0xff1c294a), // inactiveDot
                    juce::Colour (0xffff7a6b), // pointRoot（ウォームコーラル）
                    juce::Colour (0xffedf6ff), // pointNormal（スターライトホワイト）
                    juce::Colour (0xff5fd1e6), // accent（アークティックシアン）
                    juce::Colour (0xffa8e6f7), // pivotStart
                    juce::Colour (0xff5fd1e6), // pivotEnd
                    juce::Colour (0xff101b38), // drawerBackground
                    juce::Colour (0xff2b4372), // drawerBorder
                    juce::Colour (0xffedf6ff), // textPrimary
                    juce::Colour (0xff8ea8cc), // textSecondary
                    {
                        juce::Colour (0xff5fd1e6), // 0: 完全1度/8度（アークティックシアン）
                        juce::Colour (0xff64b5f6), // 1: 完全5度/4度（サファイアスカイ）
                        juce::Colour (0xfff6bd60), // 2: 長2度/短7度（ムーンライトアンバー）
                        juce::Colour (0xff4dd0b6), // 3: 短3度/長6度（グレイシャルシーフォーム）
                        juce::Colour (0xff9be7c4), // 4: 長3度/短6度（オーロラミント）
                        juce::Colour (0xfff4845f), // 5: 短2度/長7度（サンセットアンバー）
                        juce::Colour (0xffff5e78)  // 6: トライトーン（コーラルクリムゾン）
                    }
                };

            case ThemeId::DarkSlate:
            default:
                // 既存の Studio Professional / Dark Slate パレット（デフォルト・回帰ゼロ）
                return {
                    juce::Colour (0xff141720), // background（深みのあるスレートチャコール）
                    juce::Colour (0xff2a3142), // circle（五度圏メインリング）
                    juce::Colour (0x24ffffff), // guideGrid（中心クロスヘア・ガイド目盛）
                    juce::Colour (0xff5a6378), // inactiveNote（未発音の音名テキスト）
                    juce::Colour (0xff252b38), // inactiveDot（未発音の12音ガイドドット）
                    juce::Colour (0xffb05cff), // pointRoot（ルート音: 視認性の高いビビッド・ラベンダー）
                    juce::Colour (0xfff1f5f9), // pointNormal（通常の構成音: クリーンオフホワイト）
                    juce::Colour (0xff38bdf8), // accent（UI・発光アクセント）
                    juce::Colour (0xff7dd3fc), // pivotStart（共通音保持ライン始点）
                    juce::Colour (0xff38bdf8), // pivotEnd（共通音保持ライン終点）
                    juce::Colour (0xff161b28), // drawerBackground（設定ドロワー背景）
                    juce::Colour (0xff334155), // drawerBorder（設定ドロワー境界線）
                    juce::Colour (0xfff1f5f9), // textPrimary（主要テキスト）
                    juce::Colour (0xff94a3b8), // textSecondary（補助テキスト）
                    {
                        juce::Colour (0xff38bdf8), // 0: 完全1度/8度（スカイブルー）
                        juce::Colour (0xff38bdf8), // 1: 完全5度/4度（クールシアン）
                        juce::Colour (0xfffbbf24), // 2: 長2度/短7度（ウォームアンバー）
                        juce::Colour (0xff34d399), // 3: 短3度/長6度（セージグリーン）
                        juce::Colour (0xffa3e635), // 4: 長3度/短6度（ミントライム）
                        juce::Colour (0xfff97316), // 5: 短2度/長7度（ビビッドタンジェリン）
                        juce::Colour (0xfff43f5e)  // 6: トライトーン（クリムゾンローズ）
                    }
                };
        }
    }
}
