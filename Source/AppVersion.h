/*
  ==============================================================================

    AppVersion.h
    VLOOM - 表示用バージョン文字列の単一定義

    macOS Info.plist の CFBundleShortVersionString など OS / プラグイン規格側は
    数値ドット区切り（例: 1.0.0）を要求するため、VLOOM.jucer の version には
    ベース SemVer を設定し、プレリリース識別子（例: -beta.1）を含む表示用
    バージョン文字列はこのファイルで一元管理する。

  ==============================================================================
*/

#pragma once

namespace VloomVersion
{
    inline constexpr const char* kDisplayVersion = "1.0.0-beta.1";
}
