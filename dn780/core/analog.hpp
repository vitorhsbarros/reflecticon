// dn780::Analog: the converter board's analogue side (BRD 2639/3, service manual Aug 1985), as far as
// the schematic shows it. JUCE-free, allocation-free after prepare().
//
// What the board has, input to output:
//   input amp (I/O board) -> C51/C52 coupling -> LEVEL SET P1 -> KTR009 input filter (IC20) ->
//   DG211 + TL071 sample-and-hold (IC15/IC16) -> SAR: AM25L03 x2 + PCM53JG-I + LM311 -> DSP
//   DSP -> one PCM53JP-V DAC shared by both channels -> DG211 track/hold per channel (IC17) +
//   TL072 (IC18) -> KTR009 output filters (IC21/IC22) -> NE5532 gain stage with R22/C40, R26/C41 ->
//   I/O board
//
// What is modelled, and where the numbers come from:
// - KTR009 filters (in, and one per output). The hybrids' response is not in the manual. Assumed: a
//   7th-order elliptic, 0.1 dB ripple, 65 dB stopband, passband edge 11.5 kHz, so -3 dB at 12 kHz and
//   the stopband from 15.9 kHz (aliases from there land above 13.4 kHz, outside the passband): what a
//   1985 filter for a 29.3 kHz rate would aim at. Run at the host rate by the bilinear transform,
//   pre-warped at the edge. The rate bridge's 12 kHz band-limit stays behind it.
// - Output hold. The single DAC is held per channel by a DG211 and a TL072 until the next sample: a
//   zero-order hold, so sin(x)/x droop (-0.4 dB at 5 kHz, -1.7 at 10, -2.5 at 12). Nothing on the board
//   corrects it. A 5-tap FIR at the unit's rate (fitted to within 0.2 dB to 12.5 kHz).
// - Coupling capacitors on the way in and out: one pole at 5 Hz each (values not legible; a guess).
// - Noise: analogue noise at the converter input and output, white at the unit's rate. -93 dBFS at
//   the ADC and -98 dBFS at the DAC are guesses for a TL07x/NE5532 board ahead of a 16-bit SAR;
//   the input noise is what the reverb then spreads into its tail.
// Not modelled: the ADC and DAC bit-weight errors (PCM53 grades, trimmed by P2 per manual 15.0x),
// the L/R skew of the shared DAC (IC10 PROM, unread), input transformers (optional on the unit).
// The clip point stays the ADC's full scale: manual 13.09 puts the output 2.5 dB below the internal
// clip at the 0 dB LED, and nothing analogue clips before the converter does.
#pragma once
#include <cmath>
#include <cstdint>

namespace dn780 {

class Analog {
public:
    // host rate in hertz. Below about 24 kHz the elliptic's edge is above Nyquist: filters off.
    void prepare(double host_rate) {
        host_ok_ = host_rate > 2.0 * kEdge * 1.02;
        if (host_ok_) {
            const double c = 1.0 / std::tan(M_PI * kEdge / host_rate);
            for (auto& ch : ell_) design(ch, c);
        }
        const double a = std::exp(-2.0 * M_PI * kCouple / host_rate);
        hp_a_ = a;
        reset();
    }
    void reset() {
        for (auto& ch : ell_)
            for (auto& s : ch.s) s.z1 = s.z2 = 0;
        for (auto& h : hp_) h.x1 = h.y1 = 0;
        for (auto& z : zoh_)
            for (auto& v : z) v = 0;
    }

    // host rate, input (channel 0) or outputs (1 = left, 2 = right)
    float filter(int ch, float x) {
        double y = x;
        // coupling high-pass: y[n] = a (y[n-1] + x[n] - x[n-1])
        auto& h = hp_[ch];
        double hp = hp_a_ * (h.y1 + y - h.x1);
        h.x1 = y;
        h.y1 = hp;
        y = hp;
        if (host_ok_) {
            for (auto& s : ell_[ch].s) {   // transposed direct form II
                double o = s.b0 * y + s.z1;
                s.z1 = s.b1 * y - s.a1 * o + s.z2;
                s.z2 = s.b2 * y - s.a2 * o;
                y = o;
            }
        }
        return float(y);
    }

    // unit's rate: the noise ahead of the ADC, in 16-bit units
    double adc_noise() { return kAdcNoise * gauss(); }
    // unit's rate: the DAC's held output for channel 0/1, in 16-bit units, plus the output noise
    double dac(int ch, double x) {
        double* z = zoh_[ch];
        z[4] = z[3], z[3] = z[2], z[2] = z[1], z[1] = z[0], z[0] = x;
        return kZoh[0] * z[2] + kZoh[1] * (z[1] + z[3]) + kZoh[2] * (z[0] + z[4]) + kDacNoise * gauss();
    }
    // the FIR's delay at the unit's rate, in samples (the real hold's is half a sample)
    static constexpr int kZohDelay = 2;

private:
    static constexpr double kEdge = 11500.0, kCouple = 5.0;
    static constexpr double kAdcNoise = 32768.0 * 2.2387211e-5;   // -93 dBFS rms
    static constexpr double kDacNoise = 32768.0 * 1.2589254e-5;   // -98 dBFS rms
    static constexpr double kZoh[3] = {0.87926208, 0.06918093, -0.0106891};

    // 7th-order elliptic (0.1 dB, 65 dB), normalized to a 1 rad/s edge (scipy.signal.ellip, analog):
    // three biquads {pole w, pole Q, zero w} and one real pole
    static constexpr double kSec[3][3] = {{0.671712932, 0.924047883, 1.404654228},
                                          {0.918773299, 2.436645001, 1.654678251},
                                          {1.031728811, 9.521695488, 2.762537757}};
    static constexpr double kReal = 0.462765924080891;

    struct Sos {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    };
    struct Chain {
        Sos s[4];
    };
    struct Hp {
        double x1 = 0, y1 = 0;
    };

    // s = c (1 - z^-1) / (1 + z^-1); each section unity at DC
    static void design(Chain& ch, double c) {
        for (int k = 0; k < 3; k++) {
            const double wp = kSec[k][0], q = kSec[k][1], wz = kSec[k][2];
            const double g = (wp * wp) / (wz * wz);
            const double B2 = g, B0 = g * wz * wz, A1 = wp / q, A0 = wp * wp;
            const double c2 = c * c, d = c2 + A1 * c + A0;
            Sos& s = ch.s[k];
            s.b0 = (B2 * c2 + B0) / d;
            s.b1 = 2.0 * (B0 - B2 * c2) / d;
            s.b2 = s.b0;
            s.a1 = 2.0 * (A0 - c2) / d;
            s.a2 = (c2 - A1 * c + A0) / d;
        }
        Sos& s = ch.s[3];
        const double d = c + kReal;
        s.b0 = kReal / d;
        s.b1 = kReal / d;
        s.b2 = 0;
        s.a1 = (kReal - c) / d;
        s.a2 = 0;
    }

    // xorshift32 -> sum of four uniforms (close enough to Gaussian for a noise floor), unit variance
    double gauss() {
        double acc = 0;
        for (int i = 0; i < 4; i++) {
            rng_ ^= rng_ << 13;
            rng_ ^= rng_ >> 17;
            rng_ ^= rng_ << 5;
            acc += double(rng_) * (1.0 / 4294967296.0) - 0.5;
        }
        return acc * 1.7320508;   // var of 4 U(-.5,.5) = 1/3
    }

    Chain ell_[3];
    Hp hp_[3];
    double hp_a_ = 1;
    bool host_ok_ = false;
    double zoh_[2][5] = {};
    uint32_t rng_ = 0x2639u;
};

}  // namespace dn780
