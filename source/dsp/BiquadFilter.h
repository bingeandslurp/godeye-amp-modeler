#pragma once

#include <algorithm>
#include <cmath>
#include <complex>

namespace godeye
{

/**
 * Allocation-free 2nd-order biquad filter (Direct Form II Transposed) for real-time audio.
 * Coefficient recalculation uses pure stack math (no heap-allocated JUCE Coefficients objects).
 */
struct BiquadFilter
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void reset() noexcept
    {
        z1 = 0.0;
        z2 = 0.0;
    }

    float processSample(float x) noexcept
    {
        const double xd = static_cast<double>(x);
        const double yd = b0 * xd + z1;
        z1              = b1 * xd - a1 * yd + z2;
        z2              = b2 * xd - a2 * yd;

        if (! std::isfinite(yd) || ! std::isfinite(z1) || ! std::isfinite(z2))
        {
            reset();
            return 0.0f;
        }
        return static_cast<float>(yd);
    }

    double getMagnitudeAtFrequency(double freqHz, double sampleRate) const noexcept
    {
        const double sr    = std::max(1000.0, sampleRate);
        const double omega = 2.0 * 3.14159265358979323846 * std::clamp(freqHz, 1.0, 0.495 * sr) / sr;
        const std::complex<double> zInv1 = std::polar(1.0, -omega);
        const std::complex<double> zInv2 = zInv1 * zInv1;
        const std::complex<double> num   = b0 + b1 * zInv1 + b2 * zInv2;
        const std::complex<double> den   = 1.0 + a1 * zInv1 + a2 * zInv2;
        return std::abs(num / den);
    }

    void setBypass() noexcept
    {
        b0 = 1.0;
        b1 = 0.0;
        b2 = 0.0;
        a1 = 0.0;
        a2 = 0.0;
    }

    void setLowPass(double sampleRate, double freqHz, double q = 0.70710678) noexcept
    {
        const double sr = std::max(1000.0, sampleRate);
        const double f  = std::clamp(freqHz, 10.0, 0.48 * sr);
        const double w0 = 2.0 * 3.14159265358979323846 * f / sr;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha);

        b0 = ((1.0 - c) * 0.5) * invA0;
        b1 = (1.0 - c) * invA0;
        b2 = b0;
        a1 = (-2.0 * c) * invA0;
        a2 = (1.0 - alpha) * invA0;
    }

    void setHighPass(double sampleRate, double freqHz, double q = 0.70710678) noexcept
    {
        const double sr = std::max(1000.0, sampleRate);
        const double f  = std::clamp(freqHz, 10.0, 0.48 * sr);
        const double w0 = 2.0 * 3.14159265358979323846 * f / sr;
        const double c  = std::cos(w0);
        const double s  = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha);

        b0 = ((1.0 + c) * 0.5) * invA0;
        b1 = -(1.0 + c) * invA0;
        b2 = b0;
        a1 = (-2.0 * c) * invA0;
        a2 = (1.0 - alpha) * invA0;
    }

    void setPeak(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (std::abs(gainDb) < 1e-4)
        {
            setBypass();
            return;
        }
        const double sr    = std::max(1000.0, sampleRate);
        const double f     = std::clamp(freqHz, 10.0, 0.48 * sr);
        const double A     = std::pow(10.0, gainDb / 40.0);
        const double w0    = 2.0 * 3.14159265358979323846 * f / sr;
        const double c     = std::cos(w0);
        const double s     = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha / A);

        b0 = (1.0 + alpha * A) * invA0;
        b1 = (-2.0 * c) * invA0;
        b2 = (1.0 - alpha * A) * invA0;
        a1 = b1;
        a2 = (1.0 - alpha / A) * invA0;
    }

    void setLowShelf(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (std::abs(gainDb) < 1e-4)
        {
            setBypass();
            return;
        }
        const double sr    = std::max(1000.0, sampleRate);
        const double f     = std::clamp(freqHz, 10.0, 0.48 * sr);
        const double A     = std::pow(10.0, gainDb / 40.0);
        const double w0    = 2.0 * 3.14159265358979323846 * f / sr;
        const double c     = std::cos(w0);
        const double s     = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

        const double a0    = (A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha;
        const double invA0 = 1.0 / a0;

        b0 = (A * ((A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha)) * invA0;
        b1 = (2.0 * A * ((A - 1.0) - (A + 1.0) * c)) * invA0;
        b2 = (A * ((A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha)) * invA0;
        a1 = (-2.0 * ((A - 1.0) + (A + 1.0) * c)) * invA0;
        a2 = ((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha) * invA0;
    }

    void setHighShelf(double sampleRate, double freqHz, double q, double gainDb) noexcept
    {
        if (std::abs(gainDb) < 1e-4)
        {
            setBypass();
            return;
        }
        const double sr    = std::max(1000.0, sampleRate);
        const double f     = std::clamp(freqHz, 10.0, 0.48 * sr);
        const double A     = std::pow(10.0, gainDb / 40.0);
        const double w0    = 2.0 * 3.14159265358979323846 * f / sr;
        const double c     = std::cos(w0);
        const double s     = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

        const double a0    = (A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha;
        const double invA0 = 1.0 / a0;

        b0 = (A * ((A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha)) * invA0;
        b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * c)) * invA0;
        b2 = (A * ((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha)) * invA0;
        a1 = (2.0 * ((A - 1.0) - (A + 1.0) * c)) * invA0;
        a2 = ((A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha) * invA0;
    }
};

} // namespace godeye
