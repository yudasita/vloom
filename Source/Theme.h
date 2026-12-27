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
        MidnightBlue = 3
    };

    inline constexpr int themeCount = 4;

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
            case ThemeId::ClassicMonochrome: return "Classic Monochrome";
            case ThemeId::MidnightBlue:      return "Midnight Blue";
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
                // チャコールブラック背景 ＋ シルバー/アイボリーの階調 ＋ 控えめなローズアクセント（トライトーン）
                return {
                    juce::Colour (0xff121214), // background
                    juce::Colour (0xff2f2f34), // circle
                    juce::Colour (0x20f5f2eb), // guideGrid
                    juce::Colour (0xff68686f), // inactiveNote
                    juce::Colour (0xff29292e), // inactiveDot
                    juce::Colour (0xffe5c185), // pointRoot（ウォームアイボリーゴールド）
                    juce::Colour (0xfff2efe9), // pointNormal（ウォームアイボリー）
                    juce::Colour (0xffd8d5ce), // accent（ブラッシュドシルバー）
                    juce::Colour (0xffeae7e0), // pivotStart
                    juce::Colour (0xffb8b5ad), // pivotEnd
                    juce::Colour (0xff18181b), // drawerBackground
                    juce::Colour (0xff3a3a40), // drawerBorder
                    juce::Colour (0xfff2efe9), // textPrimary
                    juce::Colour (0xff9a9893), // textSecondary
                    {
                        juce::Colour (0xffd8d5ce), // 0: 完全1度/8度（アイボリーシルバー）
                        juce::Colour (0xffe6e2d8), // 1: 完全5度/4度（アラバスター）
                        juce::Colour (0xffb8b4aa), // 2: 長2度/短7度（ストーングレー）
                        juce::Colour (0xff9c9ca3), // 3: 短3度/長6度（クールシルバー）
                        juce::Colour (0xffc9c5bc), // 4: 長3度/短6度（シャンパンミスト）
                        juce::Colour (0xffd4a373), // 5: 短2度/長7度（ミュートアンバー）
                        juce::Colour (0xffc95c68)  // 6: トライトーン（ミュートローズ）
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
