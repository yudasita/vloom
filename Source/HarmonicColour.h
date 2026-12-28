/*
  ==============================================================================

    HarmonicColour.h
    VLOOM - 知覚均等色空間（OKLCH / OKLab）によるカラー補間

    音程パレットや声部線などの 2 色間を、OKLCH / OKLab 色空間で
    知覚的に滑らかかつ濁りなく補間する。
    UI（Graphics / 座標）には依存しない純粋な色計算のみを持つ。

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>

namespace HarmonicColour
{
    //==========================================================================
    // OKLab / OKLCH 変換

    struct OkLab
    {
        float L;
        float a;
        float b;
    };

    struct OkLch
    {
        float L;
        float C;
        float H; // 色相 [0, 360) 度
    };

    namespace detail
    {
        // 線形補間（浮動小数点の結果を維持するため from + (to - from) * u の演算順序を固定）
        inline float lerp (float from, float to, float u) noexcept
        {
            return from + (to - from) * u;
        }

        inline float toLinear (float v) noexcept
        {
            return (v <= 0.04045f) ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f);
        }

        inline float toGamma (float v) noexcept
        {
            v = juce::jlimit (0.0f, 1.0f, v);
            return (v <= 0.0031308f) ? v * 12.92f : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f;
        }

        struct LinearRgb
        {
            float r;
            float g;
            float b;
        };

        inline LinearRgb okLabToLinearRgb (OkLab c) noexcept
        {
            const float l_ = c.L + 0.3963377774f * c.a + 0.2158037573f * c.b;
            const float m_ = c.L - 0.1055613458f * c.a - 0.0638541728f * c.b;
            const float s_ = c.L - 0.0894841775f * c.a - 1.2914855480f * c.b;
            const float l = l_ * l_ * l_;
            const float m = m_ * m_ * m_;
            const float s = s_ * s_ * s_;

            return {
                 4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s,
                -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s,
                -0.0041960863f * l - 0.7034186168f * m + 1.7076147010f * s
            };
        }

        inline bool isInSrgbGamut (LinearRgb rgb) noexcept
        {
            constexpr float eps = 1.0e-5f;
            return rgb.r >= -eps && rgb.r <= 1.0f + eps
                && rgb.g >= -eps && rgb.g <= 1.0f + eps
                && rgb.b >= -eps && rgb.b <= 1.0f + eps;
        }
    }

    inline OkLab toOkLab (juce::Colour c) noexcept
    {
        const float r  = detail::toLinear (c.getFloatRed());
        const float gr = detail::toLinear (c.getFloatGreen());
        const float b  = detail::toLinear (c.getFloatBlue());

        const float l = std::cbrt (0.4122214708f * r + 0.5363325363f * gr + 0.0514459929f * b);
        const float m = std::cbrt (0.2119034982f * r + 0.6806995451f * gr + 0.1073969566f * b);
        const float s = std::cbrt (0.0883024619f * r + 0.2817188376f * gr + 0.6299787005f * b);

        return {
            0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
            1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
            0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s
        };
    }

    inline juce::Colour fromOkLab (OkLab c, float alpha = 1.0f) noexcept
    {
        const float clampedL = juce::jlimit (0.0f, 1.0f, c.L);
        detail::LinearRgb rgb = detail::okLabToLinearRgb ({ clampedL, c.a, c.b });

        // sRGB 色域外に出た場合でも、RGB 個別クリップによる色相ズレを防ぐため
        // 明度 L と色相角を保ったまま彩度スケールだけを二分探索して色域境界へ収める
        if (! detail::isInSrgbGamut (rgb))
        {
            float lo = 0.0f;
            float hi = 1.0f;
            for (int iter = 0; iter < 12; ++iter)
            {
                const float mid = 0.5f * (lo + hi);
                const detail::LinearRgb test = detail::okLabToLinearRgb ({ clampedL, c.a * mid, c.b * mid });
                if (detail::isInSrgbGamut (test))
                    lo = mid;
                else
                    hi = mid;
            }
            rgb = detail::okLabToLinearRgb ({ clampedL, c.a * lo, c.b * lo });
        }

        return juce::Colour::fromFloatRGBA (detail::toGamma (rgb.r),
                                            detail::toGamma (rgb.g),
                                            detail::toGamma (rgb.b),
                                            juce::jlimit (0.0f, 1.0f, alpha));
    }

    inline OkLch toOkLch (juce::Colour c) noexcept
    {
        const OkLab lab = toOkLab (c);
        float H = juce::radiansToDegrees (std::atan2 (lab.b, lab.a));
        if (H < 0.0f)
            H += 360.0f;
        return { lab.L, std::sqrt (lab.a * lab.a + lab.b * lab.b), H };
    }

    inline juce::Colour fromOkLch (OkLch c, float alpha = 1.0f) noexcept
    {
        const float hRad = juce::degreesToRadians (c.H);
        return fromOkLab ({ c.L, c.C * std::cos (hRad), c.C * std::sin (hRad) }, alpha);
    }

    //==========================================================================
    /**
     * OKLCH 最短弧による2色補間（t: 0〜1）
     * 無彩色（彩度 0 付近）が片側にある場合は、有彩色側の色相をそのまま引き継ぐ
     */
    inline juce::Colour interpolate (juce::Colour colA, juce::Colour colB, float t) noexcept
    {
        const float u = juce::jlimit (0.0f, 1.0f, t);
        const OkLch a = toOkLch (colA);
        const OkLch b = toOkLch (colB);

        constexpr float kAchromaticEps = 1.0e-4f;
        const bool aNeutral = (a.C < kAchromaticEps);
        const bool bNeutral = (b.C < kAchromaticEps);

        float hue = 0.0f;
        if (aNeutral && ! bNeutral)
        {
            hue = b.H;
        }
        else if (! aNeutral && bNeutral)
        {
            hue = a.H;
        }
        else if (! aNeutral && ! bNeutral)
        {
            float dH = b.H - a.H;
            if (dH > 180.0f)
                dH -= 360.0f;
            else if (dH < -180.0f)
                dH += 360.0f;

            hue = std::fmod (a.H + dH * u + 360.0f, 360.0f);
        }

        const float L     = detail::lerp (a.L, b.L, u);
        const float C     = detail::lerp (a.C, b.C, u);
        const float alpha = detail::lerp (colA.getFloatAlpha(), colB.getFloatAlpha(), u);
        return fromOkLch ({ L, C, hue }, alpha);
    }

    /**
     * OKLab 直線補間（白ハイライト混色や背景フォグなど、色相を回さず自然に馴染ませたい用途向け）
     */
    inline juce::Colour interpolateLab (juce::Colour colA, juce::Colour colB, float t) noexcept
    {
        const float u = juce::jlimit (0.0f, 1.0f, t);
        const OkLab a = toOkLab (colA);
        const OkLab b = toOkLab (colB);
        const float alpha = detail::lerp (colA.getFloatAlpha(), colB.getFloatAlpha(), u);

        return fromOkLab ({ detail::lerp (a.L, b.L, u),
                            detail::lerp (a.a, b.a, u),
                            detail::lerp (a.b, b.b, u) },
                          alpha);
    }
}
