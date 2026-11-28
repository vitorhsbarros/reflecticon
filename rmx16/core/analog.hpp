// rmx16::Analog: the RMX16's analog stages around the converters, JUCE-free.
//
// The RMX16 is built from the DMX family's cards: its converter is the DMX's stereo sampler and
// ADC3 (engine.hpp) and its DSP runs at the same 40 kHz frame rate. The input card (DMX 1.3) and
// the output card DAC3 (DMX 77.4) are taken to be the DMX 15-80's as well (the RMX16 project keeps
// them with the DMX's as shared cards). The values are the DMX 15-80 core's
// (../../dmx1580/core/emu/core/audio_core.hpp, filters_init(), from those netlists), so this is an
// inference for the RMX16, not a trace of its own sheets.
//
//   input card DMX 1.3: three unity-gain Sallen-Key low-passes (10.07 kHz Q 0.58, 15.44 kHz
//     Q 1.33, 19.68 kHz Q 4.63; NE5534-class followers, ~5 MHz), the C14/R29 coupling (0.72 Hz),
//     IC8's treble shelf (P5 = 18K: +0.9 dB at 10 kHz, +2.1 dB at 18 kHz), the sampler's C2/C3
//     coupling (5.30 Hz) and its summer pole (72.3 kHz);
//   DAC3 DMX 77.4: the track/hold (a zero-order hold at 40 kHz: sinc droop and half a sample of
//     delay), three Sallen-Keys (9.33 kHz Q 0.60, 15.03 kHz Q 1.33, 19.53 kHz Q 4.67; LM310
//     followers), the R13/R14 + C7 pole (54.4 kHz), the balanced driver's Sallen-Key (34.1 kHz
//     Q 0.71, NE5532) and the 23.5 uF output coupling into 20K (0.34 Hz).
//
// Each card's audio-band part (the low-passes, the shelf, the hold) is one FIR at the host rate,
// designed from the exact analog response by frequency sampling, so it is right up to the host's
// Nyquist at any rate (per-stage bilinear biquads are not, at 44.1 kHz, near 20 kHz). The FIRs
// keep the analog phase, with a quarter of their length as bulk delay each (reported as latency). The
// couplings are first-order high-passes. Together, in to out: flat within 0.5 dB to 15 kHz,
// -0.9 dB at 17 kHz, -2.8 at 19, -7.9 at 20, -24 at 22.
//
// Also modelled (with the stages on): the output driver's clipping, a soft knee from 11 V to a
// 13 V swing (plugin 1.0 = 10 V), anti-aliased to first order (ADAA); and the op-amps' noise,
// white, about 5 uV rms at the input card and 10 uV at the output (datasheet-class estimates,
// about -126 and -120 dBFS: under the converter's own floor). The input's clipping is not: the
// converter's comparators clip at 10 V first.
//
// Not modelled: the hold's images above 20 kHz (the plugin's rate bridge band-limits there).
#pragma once
#include <cmath>
#include <algorithm>
#include <complex>
#include <cstdint>
#include <vector>

namespace rmx16 {

class Analog {
public:
    using C = std::complex<double>;
    // per card at the host rate: 96 taps at 48 kHz (2 ms), scaled with the rate; a quarter of
    // them is bulk delay

    // Allocates.
    void prepare(double fs, double dsp_fs) {
        fs_ = fs, dsp_fs_ = dsp_fs;
        taps_ = std::max(32, int(std::ceil(96.0 * fs / 48000.0)));
        delay_ = taps_ / 4;
        in_fir_.assign(size_t(taps_), 0.0);
        out_fir_.assign(size_t(taps_), 0.0);
        for (auto& hl : hist_) hl.assign(size_t(taps_), 0.0);
        design(in_fir_.data(), [this](double f) { return input_card(f); });
        design(out_fir_.data(), [this](double f) { return output_card(f); });
        hp_in_[0] = hp1(1 / (2 * M_PI * 2.2e-6 * 100e3), fs);
        hp_in_[1] = hp1(1 / (2 * M_PI * 3.3e-6 * (1 / (1 / 10e3 + 1 / 100e3))), fs);
        hp_out_ = hp1(1 / (2 * M_PI * 23.5e-6 * 20e3), fs);
        reset();
    }
    void reset() {
        for (auto& c : hist_) std::fill(c.begin(), c.end(), 0.0);
        for (auto& a : at_) a = 0;
        for (auto& h : hpz_) h = HpRun{};
        for (auto& c : clip_x_) c = 0;
    }

    // host rate: x through the input card (before the converter). Off: the same delay alone.
    double input(double x, bool on) {
        if (!on) return delayed(0, x);
        for (int k = 0; k < 2; k++) x = run(hp_in_[k], hpz_[k], x);
        return fir(in_fir_.data(), 0, x + kInNoise * gauss(0));
    }
    // host rate: channel ch (0, 1) through the DAC's hold and the output card. Off: the delay.
    double output(int ch, double x, bool on) {
        if (!on) return delayed(1 + ch, x);
        x = fir(out_fir_.data(), 1 + ch, x);
        x = run(hp_out_, hpz_[2 + ch], x) + kOutNoise * gauss(1 + ch);
        return clip(ch, x);
    }
    // the output driver's static curve (tests)
    static double clip_curve(double x) {
        const double u = std::fabs(x);
        if (u <= kKnee) return x;
        return std::copysign(kKnee + kW * std::tanh((u - kKnee) / kW), x);
    }
    long latency() const { return 2 * delay_; }   // host samples

    // the exact analog responses (tests, and the design)
    C input_card(double f) const {
        C h = sk(f, 5840, 21400, 2e-9, 1e-9, 5e6) * sk(f, 17830, 59560, 1e-9, 100e-12, 5e6) * sk(f, 5450, 12000, 10e-9, 100e-12, 5e6);
        const double r30 = 1e3, r31 = 1e3, p5 = 18e3, t = r30 * 10e-9;
        const C s(0, 2 * M_PI * f);
        h *= ((r31 + r30 + p5) + s * t * (r31 + p5)) / ((r31 + r30) + s * t * r31) * ((r31 + r30) / (r31 + r30 + p5));
        return h * lp1(f, 1 / (2 * M_PI * 10e3 * 220e-12));
    }
    C output_card(double f) const {
        const double x = M_PI * f / dsp_fs_;
        const C hold = (x > 0 ? std::sin(x) / x : 1.0) * std::exp(C(0, -x));   // a full-period hold
        return hold * sk(f, 6620, 22000, 2e-9, 1e-9, 20e6) * sk(f, 18320, 61210, 1e-9, 100e-12, 20e6) *
               sk(f, 5620, 11820, 10e-9, 100e-12, 20e6) * lp1(f, 1 / (2 * M_PI * 1950.0 * 1.5e-9)) *
               sk(f, 3300, 3300, 2e-9, 1e-9, 10e6);
    }
    // the FIR's own response, for tests
    C fir_response(bool out, double f) const {
        const double* h = out ? out_fir_.data() : in_fir_.data();
        C r = 0;
        for (int n = 0; n < taps_; n++) r += h[n] * std::exp(C(0, -2 * M_PI * f / fs_ * (n - delay_)));
        return r;
    }

private:
    struct Hp {
        double b0 = 1, b1 = 0, a1 = 0;
    };
    double fs_ = 48000, dsp_fs_ = 40000;
    int taps_ = 96, delay_ = 24;
    std::vector<double> in_fir_, out_fir_, hist_[3];
    int at_[3] = {};   // each line's newest sample
    Hp hp_in_[2], hp_out_;
    struct HpRun {
        double z = 0;
    };
    HpRun hpz_[4];   // the two input couplings, the output coupling per channel
    static constexpr double kKnee = 1.1, kW = 0.2;              // 11 V knee, 13 V swing
    static constexpr double kInNoise = 5e-7, kOutNoise = 1e-6;  // 5 uV, 10 uV rms (1.0 = 10 V)
    double clip_x_[2] = {};
    uint32_t rng_[3] = {0x9e3779b9u, 0x85ebca6bu, 0xc2b2ae35u};   // per line, so block sizes don't matter

    // the clip's antiderivative
    static double clip_F(double x) {
        const double u = std::fabs(x);
        if (u <= kKnee) return 0.5 * x * x;
        const double t = (u - kKnee) / kW;
        // ln cosh t, stable for large t
        const double lc = t + std::log1p(std::exp(-2 * t)) - std::log(2.0);
        return 0.5 * kKnee * kKnee + kKnee * (u - kKnee) + kW * kW * lc;
    }
    double clip(int ch, double x) {
        double& x1 = clip_x_[ch];
        const double d = x - x1;
        double y;
        if (std::fabs(x) <= kKnee && std::fabs(x1) <= kKnee) y = x;   // the linear region: exact
        else if (std::fabs(d) < 1e-6) y = clip_curve(0.5 * (x + x1));
        else y = (clip_F(x) - clip_F(x1)) / d;
        x1 = x;
        return y;
    }
    // unit-variance Gaussian, sum of four uniforms (xorshift32)
    double gauss(int line) {
        uint32_t& r = rng_[line];
        double s = 0;
        for (int i = 0; i < 4; i++) {
            r ^= r << 13, r ^= r >> 17, r ^= r << 5;
            s += double(r) * (1.0 / 4294967296.0) - 0.5;
        }
        return s * std::sqrt(3.0);
    }

    double fir(const double* h, int line, double x) {
        double* d = hist_[line].data();
        int& at = at_[line];
        at = at + 1 == taps_ ? 0 : at + 1;
        d[at] = x;
        double y = 0;
        int j = at;
        for (int n = 0; n < taps_; n++) {
            y += h[n] * d[j];
            j = j == 0 ? taps_ - 1 : j - 1;
        }
        return y;
    }
    double delayed(int line, double x) {
        double* d = hist_[line].data();
        int& at = at_[line];
        at = at + 1 == taps_ ? 0 : at + 1;
        d[at] = x;
        const int j = at - delay_;
        return d[j < 0 ? j + taps_ : j];
    }
    static double run(const Hp& q, HpRun& s, double x) {
        const double y = q.b0 * x + s.z;
        s.z = q.b1 * x - q.a1 * y;
        return y;
    }
    static Hp hp1(double fc, double fs) {
        const double k = std::tan(M_PI * fc / fs);
        Hp q;
        q.b0 = 1 / (1 + k), q.b1 = -q.b0, q.a1 = (k - 1) / (1 + k);
        return q;
    }
    template <class F>
    void design(double* h, F&& H) {
        // frequency sampling on M points (0 .. fs), the response delayed by delay_ samples, then a
        // half-Hann taper over the tail; DC gain normalised to exactly 1
        const int M = 2048;
        std::vector<C> Hk(size_t(M / 2 + 1));
        for (int k = 0; k <= M / 2; k++) {
            const double f = fs_ * k / M;
            Hk[size_t(k)] = H(f) * std::exp(C(0, -2 * M_PI * f / fs_ * delay_));
        }
        for (int n = 0; n < taps_; n++) {
            double s = Hk[0].real() + (Hk[size_t(M / 2)] * std::exp(C(0, M_PI * n))).real();
            for (int k = 1; k < M / 2; k++) s += 2 * (Hk[size_t(k)] * std::exp(C(0, 2 * M_PI * k * n / M))).real();
            h[n] = s / M;
        }
        for (int n = delay_; n < taps_; n++) {   // the tail: taper to zero
            const double t = double(n - delay_) / double(taps_ - delay_);
            h[n] *= 0.5 * (1 + std::cos(M_PI * t));
        }
        for (int n = 0; n < delay_; n++) {       // the lead-in: taper from zero
            const double t = double(delay_ - n) / double(delay_ + 1);
            h[n] *= 0.5 * (1 + std::cos(M_PI * t));
        }
        double g = 0;
        for (int n = 0; n < taps_; n++) g += h[n];
        for (int n = 0; n < taps_; n++) h[n] /= g;
    }
    static C sk(double f, double r1, double r2, double cf, double cg, double gbw) {
        const C s(0, 2 * M_PI * f), k = 1.0 / (1.0 + s / (2 * M_PI * gbw));
        return k / (1.0 + s * (cg * (r1 + r2) + r1 * cf * (1.0 - k)) + s * s * r1 * r2 * cf * cg);
    }
    static C lp1(double f, double fc) { return 1.0 / C(1, f / fc); }
};

}  // namespace rmx16
