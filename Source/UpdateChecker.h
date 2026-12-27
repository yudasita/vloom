/*
  ==============================================================================

    UpdateChecker.h
    VLOOM - GitHub Releases 連携による非同期アップデート検知

    バックグラウンドスレッドで GitHub Releases API を参照し、
    オーディオ処理スレッドおよび UI スレッドを一切ブロックせずに
    最新バージョンを確認する。UI 側からは revision をポーリングして
    スレッドセーフに結果のスナップショットを取得する。

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>

class UpdateChecker : private juce::Thread
{
public:
    enum class Status
    {
        Idle,
        Checking,
        UpToDate,
        UpdateAvailable,
        Error
    };

    struct Result
    {
        Status status { Status::Idle };
        juce::String latestVersion;
        juce::String releaseUrl;
    };

    explicit UpdateChecker (juce::String currentVersionIn,
                            juce::String repoSlugIn = "yudasita/vloom")
        : juce::Thread ("VloomUpdateChecker"),
          currentVersion (stripLeadingV (currentVersionIn)),
          repoSlug (repoSlugIn.trim())
    {
    }

    ~UpdateChecker() override
    {
        signalThreadShouldExit();
        stopThread (2500);
    }

    /**
     * バックグラウンドでのアップデート確認を開始する。
     * 既に実行中の場合は重複起動しない。
     */
    void startCheck (bool isManual = false)
    {
        if (isThreadRunning())
            return;

        lastCheckManual.store (isManual, std::memory_order_release);

        {
            const juce::ScopedLock sl (resultLock);
            result.status = Status::Checking;
            result.latestVersion.clear();
            result.releaseUrl.clear();
        }
        revision.fetch_add (1, std::memory_order_release);

        if (! startThread())
            setFinalResult (Status::Error, {}, {});
    }

    /** 最新の確認結果のスナップショットをスレッドセーフに返す。 */
    Result getResult() const
    {
        const juce::ScopedLock sl (resultLock);
        return result;
    }

    /** 結果状態が更新されるたびに増加するリビジョン番号を返す。 */
    uint32_t getRevision() const noexcept
    {
        return revision.load (std::memory_order_acquire);
    }

    /** 直近の確認がユーザーの手動操作によるものかを返す。 */
    bool isLastCheckManual() const noexcept
    {
        return lastCheckManual.load (std::memory_order_acquire);
    }

    const juce::String& getCurrentVersion() const noexcept { return currentVersion; }
    const juce::String& getRepoSlug() const noexcept { return repoSlug; }

    /**
     * セマンティックバージョン（major.minor.patch）を比較する純粋関数。
     * 先頭の 'v'/'V' およびプレリリース・ビルドメタデータ（'-' / '+' 以降）は無視する。
     * @return a > b なら正の値、等しければ 0、a < b なら負の値
     */
    static int compareSemVer (const juce::String& a, const juce::String& b)
    {
        const std::array<int, 3> va = parseSemVerComponents (a);
        const std::array<int, 3> vb = parseSemVerComponents (b);

        for (size_t i = 0; i < 3; ++i)
        {
            if (va[i] != vb[i])
                return (va[i] > vb[i]) ? 1 : -1;
        }
        return 0;
    }

private:
    static juce::String stripLeadingV (const juce::String& version)
    {
        juce::String s = version.trim();
        if (s.startsWithChar ('v') || s.startsWithChar ('V'))
            s = s.substring (1);
        return s.trim();
    }

    static std::array<int, 3> parseSemVerComponents (const juce::String& version)
    {
        juce::String core = stripLeadingV (version);

        // プレリリース識別子 ('-') やビルドメタデータ ('+') を切り捨てる
        const int dashIdx = core.indexOfChar ('-');
        if (dashIdx >= 0)
            core = core.substring (0, dashIdx);

        const int plusIdx = core.indexOfChar ('+');
        if (plusIdx >= 0)
            core = core.substring (0, plusIdx);

        std::array<int, 3> parts { 0, 0, 0 };
        const juce::StringArray tokens = juce::StringArray::fromTokens (core, ".", "");

        for (int i = 0; i < 3 && i < tokens.size(); ++i)
        {
            const juce::String token = tokens[i].trim();
            int value = 0;
            for (int c = 0; c < token.length(); ++c)
            {
                const juce::juce_wchar ch = token[c];
                if (! juce::CharacterFunctions::isDigit (ch))
                    break;
                const int digit = static_cast<int> (ch - '0');
                if (value > (std::numeric_limits<int>::max() - digit) / 10)
                {
                    value = std::numeric_limits<int>::max();
                    break;
                }
                value = value * 10 + digit;
            }
            parts[static_cast<size_t> (i)] = value;
        }

        return parts;
    }

    void setFinalResult (Status status,
                         const juce::String& latestVersion,
                         const juce::String& releaseUrl)
    {
        {
            const juce::ScopedLock sl (resultLock);
            result.status = status;
            result.latestVersion = latestVersion;
            result.releaseUrl = releaseUrl;
        }
        revision.fetch_add (1, std::memory_order_release);
    }

    void run() override
    {
        if (threadShouldExit())
            return;

        if (repoSlug.isEmpty())
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const juce::URL apiUrl ("https://api.github.com/repos/" + repoSlug + "/releases/latest");
        const auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                 .withConnectionTimeoutMs (3000)
                                 .withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: VLOOM");

        std::unique_ptr<juce::InputStream> stream (apiUrl.createInputStream (options));

        if (threadShouldExit())
            return;

        if (stream == nullptr)
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const juce::String responseBody = stream->readEntireStreamAsString();

        if (threadShouldExit())
            return;

        if (responseBody.isEmpty())
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const juce::var parsed = juce::JSON::parse (responseBody);
        const auto* obj = parsed.getDynamicObject();
        if (obj == nullptr)
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const juce::var tagVar = obj->getProperty ("tag_name");
        const juce::var urlVar = obj->getProperty ("html_url");
        if (! tagVar.isString() || ! urlVar.isString())
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const juce::String normalizedTag = stripLeadingV (tagVar.toString());
        const juce::String htmlUrl = urlVar.toString().trim();
        const juce::String expectedUrlPrefix = "https://github.com/" + repoSlug + "/";

        // 不正なタグ名や想定外ドメインの URL は信頼しない
        if (normalizedTag.isEmpty()
            || ! juce::CharacterFunctions::isDigit (normalizedTag[0])
            || ! htmlUrl.startsWith (expectedUrlPrefix))
        {
            setFinalResult (Status::Error, {}, {});
            return;
        }

        const bool hasUpdate = compareSemVer (normalizedTag, currentVersion) > 0;
        setFinalResult (hasUpdate ? Status::UpdateAvailable : Status::UpToDate,
                        normalizedTag,
                        htmlUrl);
    }

    const juce::String currentVersion;
    const juce::String repoSlug;

    mutable juce::CriticalSection resultLock;
    Result result;
    std::atomic<uint32_t> revision { 0 };
    std::atomic<bool> lastCheckManual { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};
