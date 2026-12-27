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
        WarmGraphite = 1,
        ClassicMonochrome = 2,
        MinimalBlack = 3,
        MinimalWhite = 4,
        PastelKawaii = 5
    };

    inline constexpr int themeCount = 6;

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
        bool isLight { false };
        bool enableGlow { true };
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
            case ThemeId::WarmGraphite:      return "Warm Graphite";
            case ThemeId::ClassicMonochrome: return "Pure Monochrome";
            case ThemeId::MinimalBlack:      return "Minimal Black";
            case ThemeId::MinimalWhite:      return "Minimal White";
            case ThemeId::PastelKawaii:      return "Pastel Kawaii";
        }

        return "Dark Slate";
    }

    /** 指定テーマのカラーパレットを返す */
    inline Palette getTheme (ThemeId id)
    {
        switch (id)
        {
            case ThemeId::WarmGraphite:
                // マットなニュートラルチャコール × ウォームオレンジ＆ターコイズ（セッション系DAWに馴染む配色）
                return {
                    juce::Colour (0xff222225), // background（マットチャコール）
                    juce::Colour (0xff404047), // circle（ニュートラルグラファイトリング）
                    juce::Colour (0x22ffffff), // guideGrid（繊細なマットガイド）
                    juce::Colour (0xff7e7e87), // inactiveNote（ニュートラルグレー）
                    juce::Colour (0xff2f2f34), // inactiveDot
                    juce::Colour (0xffff764d), // pointRoot（ウォームオレンジ）
                    juce::Colour (0xfff2f2f4), // pointNormal（クリーンオフホワイト）
                    juce::Colour (0xffff764d), // accent（ウォームオレンジ）
                    juce::Colour (0xff36d9c3), // pivotStart（ターコイズ）
                    juce::Colour (0xffff764d), // pivotEnd（ウォームオレンジ）
                    juce::Colour (0xff2a2a2e), // drawerBackground（マットパネル）
                    juce::Colour (0xff45454c), // drawerBorder
                    juce::Colour (0xfff4f4f6), // textPrimary
                    juce::Colour (0xff9d9da6), // textSecondary
                    {
                        juce::Colour (0xff36d9c3), // 0: 完全1度/8度（ターコイズ）
                        juce::Colour (0xff52b7ff), // 1: 完全5度/4度（セッションスカイブルー）
                        juce::Colour (0xffffbe3d), // 2: 長2度/短7度（マスタードアンバー）
                        juce::Colour (0xffa88cff), // 3: 短3度/長6度（ソフトライラック）
                        juce::Colour (0xff6be082), // 4: 長3度/短6度（ミントグリーン）
                        juce::Colour (0xffff8552), // 5: 短2度/長7度（タンジェリンオレンジ）
                        juce::Colour (0xffff4d6d)  // 6: トライトーン（コーラルレッド）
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
                // ピンク＆白メイン ＋ 水色アクセント（ライト背景のゆめかわパステル）
                return {
                    juce::Colour (0xfffff6fa), // background（ミルキー桜ホワイト）
                    juce::Colour (0xfff4bfd7), // circle（ふんわりパステルピンク）
                    juce::Colour (0x40e078a8), // guideGrid（繊細なチェリーピンクガイド）
                    juce::Colour (0xffb58da3), // inactiveNote（ソフトローズモーブ）
                    juce::Colour (0xfff6dce8), // inactiveDot（淡いベビーピンク）
                    juce::Colour (0xffff3d8b), // pointRoot（ストロベリーピンク）
                    juce::Colour (0xfff472b6), // pointNormal（キャンディピンク）
                    juce::Colour (0xff38bdf8), // accent（爽やかな水色アクセント）
                    juce::Colour (0xff38bdf8), // pivotStart（水色）
                    juce::Colour (0xffff6fb5), // pivotEnd（ピンク）
                    juce::Colour (0xffffeff6), // drawerBackground（いちごミルクホワイト）
                    juce::Colour (0xfff4b4d2), // drawerBorder（パステルピンクボーダー）
                    juce::Colour (0xff4f243b), // textPrimary（ベリーチョコレート）
                    juce::Colour (0xff9a6580), // textSecondary（ローズモーブ）
                    {
                        juce::Colour (0xffff66ac), // 0: 完全1度/8度（ストロベリーピンク）
                        juce::Colour (0xff38bdf8), // 1: 完全5度/4度（水色アクセント）
                        juce::Colour (0xffff96c5), // 2: 長2度/短7度（チェリーブロッサム）
                        juce::Colour (0xff56ccf2), // 3: 短3度/長6度（ラムネブルー）
                        juce::Colour (0xffd580f0), // 4: 長3度/短6度（コットンライラック）
                        juce::Colour (0xffff85a2), // 5: 短2度/長7度（ピーチピンク）
                        juce::Colour (0xfff43f8e)  // 6: トライトーン（ビビッドベリーピンク）
                    },
                    true
                };

            case ThemeId::MinimalWhite:
                // 純白背景 × 漆黒インクの超シンプル・ギャラリーミニマルモノクローム（非発光）
                return {
                    juce::Colour (0xfffafafa), // background（ギャラリーホワイト）
                    juce::Colour (0xffd4d4d8), // circle（ミニマルライトグレーリング）
                    juce::Colour (0x2818181b), // guideGrid（繊細な黒ガイド）
                    juce::Colour (0xffa1a1aa), // inactiveNote（ニュートラルグレー）
                    juce::Colour (0xffe4e4e7), // inactiveDot（ソフトライトグレー）
                    juce::Colour (0xff09090b), // pointRoot（漆黒インク）
                    juce::Colour (0xff3f3f46), // pointNormal（ダークグラファイト）
                    juce::Colour (0xff18181b), // accent（モノクロインク）
                    juce::Colour (0xff18181b), // pivotStart
                    juce::Colour (0xff71717a), // pivotEnd
                    juce::Colour (0xfff4f4f5), // drawerBackground（オフホワイトパネル）
                    juce::Colour (0xffd4d4d8), // drawerBorder（クリーンボーダー）
                    juce::Colour (0xff09090b), // textPrimary（漆黒テキスト）
                    juce::Colour (0xff71717a), // textSecondary（ミディアムグレー）
                    {
                        juce::Colour (0xff18181b), // 0: 完全1度/8度（漆黒インク）
                        juce::Colour (0xff27272a), // 1: 完全5度/4度（チャコールブラック）
                        juce::Colour (0xff52525b), // 2: 長2度/短7度（スレートグレー）
                        juce::Colour (0xff3f3f46), // 3: 短3度/長6度（グラファイト）
                        juce::Colour (0xff64646e), // 4: 長3度/短6度（ミディアムグレー）
                        juce::Colour (0xff71717a), // 5: 短2度/長7度（アッシュグレー）
                        juce::Colour (0xff09090b)  // 6: トライトーン（ディープブラック）
                    },
                    true,
                    false
                };

            case ThemeId::MinimalBlack:
                // 漆黒背景 × 純白ラインのフラット・ミニマルモノクローム（非発光・Minimal White と対になるペア）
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
                    },
                    false,
                    false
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
