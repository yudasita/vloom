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
        MineralSlate = 2,
        CarbonEmber = 3,
        DeepCobalt = 4,
        AnalogRack = 5,
        ClassicMonochrome = 6,
        MinimalBlack = 7,
        MinimalWhite = 8,
        PastelKawaii = 9
    };

    inline constexpr int themeCount = 10;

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

    /** パレットから設定ドロワー内の標準コントロールラベル色を導出する */
    inline juce::Colour getControlTextColour (const Palette& p) noexcept
    {
        return p.textPrimary.interpolatedWith (p.textSecondary, 0.30f);
    }

    /** パレットから設定ドロワー内のセクション区切り線色を導出する */
    inline juce::Colour getDividerColour (const Palette& p) noexcept
    {
        return p.drawerBorder.interpolatedWith (p.drawerBackground, 0.30f);
    }

    /** テーマ ID に対応する UI 表示名を返す */
    inline juce::String getThemeName (ThemeId id)
    {
        switch (id)
        {
            case ThemeId::DarkSlate:         return "Dark Slate";
            case ThemeId::WarmGraphite:      return "Warm Graphite";
            case ThemeId::MineralSlate:      return "Mineral Slate";
            case ThemeId::CarbonEmber:       return "Carbon Ember";
            case ThemeId::DeepCobalt:        return "Deep Cobalt";
            case ThemeId::AnalogRack:        return "Analog Rack";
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

            case ThemeId::MineralSlate:
                // 青緑がかった鋼色スレート × マンダリンオレンジ＆エメラルドミント（パターン系DAWに馴染む配色）
                return {
                    juce::Colour (0xff232d33), // background（ミネラルブルーグレー）
                    juce::Colour (0xff3d4d57), // circle（スレートスチールリング）
                    juce::Colour (0x24b8d8e0), // guideGrid（繊細なシーフォームガイド）
                    juce::Colour (0xff788e99), // inactiveNote（クールスレートグレー）
                    juce::Colour (0xff2d3940), // inactiveDot
                    juce::Colour (0xffff9636), // pointRoot（マンダリンオレンジ）
                    juce::Colour (0xfff0f5f7), // pointNormal（クリアスノー）
                    juce::Colour (0xff62e39a), // accent（エメラルドミント）
                    juce::Colour (0xff62e39a), // pivotStart（エメラルドミント）
                    juce::Colour (0xffff9636), // pivotEnd（マンダリンオレンジ）
                    juce::Colour (0xff29343b), // drawerBackground（ピアノロールスレート）
                    juce::Colour (0xff435560), // drawerBorder
                    juce::Colour (0xfff2f6f8), // textPrimary
                    juce::Colour (0xff96abb6), // textSecondary
                    {
                        juce::Colour (0xff62e39a), // 0: 完全1度/8度（エメラルドミント）
                        juce::Colour (0xff63b8ff), // 1: 完全5度/4度（スティールブルー）
                        juce::Colour (0xfff7d060), // 2: 長2度/短7度（ステップイエロー）
                        juce::Colour (0xffb89cff), // 3: 短3度/長6度（パステルバイオレット）
                        juce::Colour (0xff4de0cf), // 4: 長3度/短6度（アクアミント）
                        juce::Colour (0xffff9636), // 5: 短2度/長7度（マンダリンオレンジ）
                        juce::Colour (0xffff5c7c)  // 6: トライトーン（ビビッドコーラル）
                    }
                };

            case ThemeId::CarbonEmber:
                // ディープカーボンブラック × 鮮烈エンバーオレンジ＆モジュレーションライム（モジュラー系DAWに馴染む配色）
                return {
                    juce::Colour (0xff171719), // background（ディープカーボン）
                    juce::Colour (0xff35353a), // circle（ダークカーボンリング）
                    juce::Colour (0x22ff9a52), // guideGrid（微かなアンバーガイド）
                    juce::Colour (0xff76767e), // inactiveNote（カーボングレー）
                    juce::Colour (0xff242428), // inactiveDot
                    juce::Colour (0xffff5c00), // pointRoot（エンバーオレンジ）
                    juce::Colour (0xfff5f5f7), // pointNormal（ブライトホワイト）
                    juce::Colour (0xffff5c00), // accent（エンバーオレンジ）
                    juce::Colour (0xff1fd6ff), // pivotStart（エレクトリックシアン）
                    juce::Colour (0xffff5c00), // pivotEnd（エンバーオレンジ）
                    juce::Colour (0xff1f1f22), // drawerBackground（カーボンパネル）
                    juce::Colour (0xff3e3e44), // drawerBorder
                    juce::Colour (0xfff7f7f8), // textPrimary
                    juce::Colour (0xff9a9aa3), // textSecondary
                    {
                        juce::Colour (0xff1fd6ff), // 0: 完全1度/8度（エレクトリックシアン）
                        juce::Colour (0xff52a8ff), // 1: 完全5度/4度（モジュレーションブルー）
                        juce::Colour (0xffffd426), // 2: 長2度/短7度（シグナルイエロー）
                        juce::Colour (0xffc07aff), // 3: 短3度/長6度（ビビッドパープル）
                        juce::Colour (0xff7ee000), // 4: 長3度/短6度（モジュレーションライム）
                        juce::Colour (0xffff7b1c), // 5: 短2度/長7度（ファイアーオレンジ）
                        juce::Colour (0xffff3864)  // 6: トライトーン（ピーククリムゾン）
                    }
                };

            case ThemeId::DeepCobalt:
                // 重厚なディープネイビーグレー × アイスブルー＆ゴールドアンバー（王道ワークステーション系DAWに馴染む配色）
                return {
                    juce::Colour (0xff171b24), // background（ディープコバルトネイビー）
                    juce::Colour (0xff313c52), // circle（スチールネイビーリング）
                    juce::Colour (0x248fb8ff), // guideGrid（繊細なアイスブルーガイド）
                    juce::Colour (0xff6e7f9e), // inactiveNote（クールスレートブルー）
                    juce::Colour (0xff232a38), // inactiveDot
                    juce::Colour (0xfff5b942), // pointRoot（スタジオゴールドアンバー）
                    juce::Colour (0xffe8eef7), // pointNormal（クールプラチナホワイト）
                    juce::Colour (0xff60a5fa), // accent（アイスブルー）
                    juce::Colour (0xff7dd3fc), // pivotStart（クリアスカイ）
                    juce::Colour (0xfff5b942), // pivotEnd（ゴールドアンバー）
                    juce::Colour (0xff1d2330), // drawerBackground（コバルトパネル）
                    juce::Colour (0xff384661), // drawerBorder
                    juce::Colour (0xffeff4fb), // textPrimary
                    juce::Colour (0xff8fa3c4), // textSecondary
                    {
                        juce::Colour (0xff60a5fa), // 0: 完全1度/8度（アイスブルー）
                        juce::Colour (0xff93c5fd), // 1: 完全5度/4度（ブライトシルバーブルー）
                        juce::Colour (0xfff5b942), // 2: 長2度/短7度（ゴールドアンバー）
                        juce::Colour (0xff818cf8), // 3: 短3度/長6度（コバルトインディゴ）
                        juce::Colour (0xff34d399), // 4: 長3度/短6度（クリーンエメラルド）
                        juce::Colour (0xfff97316), // 5: 短2度/長7度（ウォームアンバー）
                        juce::Colour (0xffef4444)  // 6: トライトーン（クリムゾンレッド）
                    }
                };

            case ThemeId::AnalogRack:
                // ハードウェアラック調のダークエスプレッソブラウン × クリーム＆ヴィンテージLEDアンバー（ラック系DAWに馴染む配色）
                return {
                    juce::Colour (0xff211c19), // background（ウォームラックブラウン）
                    juce::Colour (0xff453a33), // circle（ブラッシュドブロンズリング）
                    juce::Colour (0x24e8d3b9), // guideGrid（繊細なヴィンテージクリームガイド）
                    juce::Colour (0xff8c7b6e), // inactiveNote（ウォームトープ）
                    juce::Colour (0xff2e2723), // inactiveDot
                    juce::Colour (0xffe05a47), // pointRoot（レトロレッドLED）
                    juce::Colour (0xffefe5d8), // pointNormal（ヴィンテージアイボリー）
                    juce::Colour (0xfff0a030), // accent（ヴィンテージアンバーLED）
                    juce::Colour (0xff88c964), // pivotStart（オリーブLEDグリーン）
                    juce::Colour (0xfff0a030), // pivotEnd（ヴィンテージアンバー）
                    juce::Colour (0xff29231f), // drawerBackground（ラックシャーシ）
                    juce::Colour (0xff4f4239), // drawerBorder
                    juce::Colour (0xfff5ece0), // textPrimary（ウォームクリーム）
                    juce::Colour (0xffab9888), // textSecondary（サンドグレー）
                    {
                        juce::Colour (0xfff0a030), // 0: 完全1度/8度（アンバーLED）
                        juce::Colour (0xff4aa3ba), // 1: 完全5度/4度（ダスティティール）
                        juce::Colour (0xffe8c55a), // 2: 長2度/短7度（ウォームブラス）
                        juce::Colour (0xffb5838d), // 3: 短3度/長6度（ヴィンテージモーヴ）
                        juce::Colour (0xff88c964), // 4: 長3度/短6度（オリーブグリーン）
                        juce::Colour (0xffea7b3c), // 5: 短2度/長7度（カッパーオレンジ）
                        juce::Colour (0xffe05a47)  // 6: トライトーン（レトロクリムゾン）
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
