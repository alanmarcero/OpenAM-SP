/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// Measures the unit's calibration recording against the plugin's render of the same MIDI file, preset by preset
// (docs/hardware/CHECKLIST.md, Part 3). The exit code is 0 when every measure passes.
//   OpenAmSpCompare <calibration.mid> <unit.wav> [plugin-out.wav]
//   OpenAmSpCompare --self-test [calibration.mid]
#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <cstring>
#include <functional>
#include <map>
#include <numeric>

namespace
{
using int64 = juce::int64;

constexpr double SR = 48000.0;
constexpr int MS = (int) SR / 1000;                  // samples in 1 ms
constexpr int BLOCK = 512;
constexpr int64 TAIL = 3 * (int64) SR;               // the render continues 3 s after the last event
constexpr int FFT_ORDER = 10, FFT_SIZE = 1 << FFT_ORDER;
constexpr size_t BINS = FFT_SIZE / 2 + 1;
constexpr double BIN_HZ = SR / FFT_SIZE;
constexpr double TWO_PI = juce::MathConstants<double>::twoPi;

// The targets of CHECKLIST.md, Part 3. Two times within TIME_RESOLUTION also pass: about one envelope frame plus
// the MIDI jitter of the unit.
constexpr double PITCH_CENTS = 3.0;
constexpr double TIME_RATIO = 0.15;
constexpr double TIME_RESOLUTION = 0.005;
constexpr double CENTROID_OCTAVES = 1.0 / 3.0;
constexpr double RATE_RATIO = 0.05;

// A measured value, or the reason why a take has none.
struct Value {
    double v = 0;
    const char *none = nullptr;
};

// The offset (-0.5..0.5) of the vertex of the parabola through three points one step apart.
double vertex(double left, double centre, double right)
{
    const double curve = left - 2 * centre + right;
    if (juce::exactlyEqual(curve, 0.0))
        return 0;
    return juce::jlimit(-0.5, 0.5, 0.5 * (left - right) / curve);
}

// The median, or NaN for no values.
double median(std::vector<double> values)
{
    if (values.empty())
        return NAN;
    const auto middle = values.begin() + (std::ptrdiff_t) values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

// The RMS of `count` frames of `window` samples, centred every `hop` samples from `from`.
// Samples outside x count as silence.
std::vector<double> rms(const std::vector<float> &x, int64 from, int count, int window, int hop)
{
    const int64 size = (int64) x.size();
    std::vector<double> frames((size_t) juce::jmax(count, 0));
    for (size_t k = 0; k < frames.size(); k++) {
        const int64 start = from + (int64) k * hop - window / 2;
        const int64 end = juce::jlimit<int64>(0, size, start + window);
        double sum = 0;
        for (int64 i = juce::jlimit<int64>(0, size, start); i < end; i++)
            sum += (double) x[(size_t) i] * x[(size_t) i];
        frames[k] = std::sqrt(sum / window);
    }
    return frames;
}

struct Period {
    double samples = 0;
    double aperiodicity = 1;                         // 0 is periodic, 1 is noise
};

// YIN (de Cheveigne and Kawahara, 2002) on x[0, 2 tauMax): the period between tauMin and tauMax samples.
// An FFT cross-correlation of the first tauMax samples with the frame gives the difference function.
Period yin(const float *x, int tauMin, int tauMax)
{
    constexpr double MARGIN = 0.05;
    const int order = (int) std::ceil(std::log2(2.0 * tauMax + 1));
    // Keep each FFT: making one costs more than using it.
    static std::map<int, std::unique_ptr<juce::dsp::FFT>> ffts;
    auto &fft = ffts[order];
    if (fft == nullptr)
        fft = std::make_unique<juce::dsp::FFT>(order);
    const size_t size = (size_t) 1 << order;

    std::vector<float> head(2 * size), frame(2 * size);
    std::copy(x, x + tauMax, head.begin());
    std::copy(x, x + 2 * tauMax, frame.begin());
    fft->performRealOnlyForwardTransform(head.data(), true);
    fft->performRealOnlyForwardTransform(frame.data(), true);
    for (size_t bin = 0; bin <= size / 2; bin++) {
        const std::complex<float> product = std::conj(std::complex<float>(head[2 * bin], head[2 * bin + 1]))
                                            * std::complex<float>(frame[2 * bin], frame[2 * bin + 1]);
        frame[2 * bin] = product.real();
        frame[2 * bin + 1] = product.imag();
    }
    fft->performRealOnlyInverseTransform(frame.data());

    // d(tau) = e(0) + e(tau) - 2 r(tau), divided by the mean of d up to tau
    std::vector<double> d((size_t) tauMax + 1, 1.0);
    const double energy = std::inner_product(x, x + tauMax, x, 0.0);
    double shifted = energy, sum = 0;
    for (int tau = 1; tau <= tauMax; tau++) {
        shifted += (double) x[tau + tauMax - 1] * x[tau + tauMax - 1] - (double) x[tau - 1] * x[tau - 1];
        const double difference = std::max(energy + shifted - 2.0 * frame[(size_t) tau], 0.0);
        sum += difference;
        if (sum > 0)
            d[(size_t) tau] = difference * tau / sum;
    }

    // The first dip within MARGIN of the lowest. YIN's fixed threshold can pick the octave above a weak fundamental.
    const auto first = d.begin() + tauMin, last = d.begin() + tauMax;
    const double lowest = *std::min_element(first, last);
    auto dip = std::find_if(first, last, [lowest](double v) { return v <= lowest + MARGIN; });
    while (dip + 1 != last && dip[1] < dip[0])
        ++dip;
    const size_t tau = (size_t) (dip - d.begin());
    return {(double) tau + vertex(d[tau - 1], d[tau], d[tau + 1]), d[tau]};
}

// The pitch (cents from 440 Hz) of `count` frames centred every `hop` samples from `from`, between loHz and hiHz.
// A frame without a clear period gives NaN.
std::vector<double> pitchTrack(const std::vector<float> &x, int64 from, int count, int hop, double loHz, double hiHz)
{
    const int tauMin = juce::jmax(2, (int) (SR / hiHz)), tauMax = (int) std::ceil(SR / loHz);
    std::vector<double> cents((size_t) juce::jmax(count, 0), NAN);
    for (size_t k = 0; k < cents.size(); k++) {
        const int64 start = from + (int64) k * hop - tauMax;
        if (start < 0 || start + 2 * tauMax > (int64) x.size())
            continue;
        const Period period = yin(x.data() + start, tauMin, tauMax);
        if (period.aperiodicity < 0.5)
            cents[k] = 1200 * std::log2(SR / period.samples / 440);
    }
    return cents;
}

// The period (samples) near t0 of a steady note at x[centre], from the difference function at the k periods that
// span about 2048 samples: the error of the parabola divides by k. Returns t0 when the frame leaves [from, to) or
// the pitch moves too much for the search.
double refine(const std::vector<float> &x, int64 from, int64 to, int64 centre, double t0)
{
    constexpr int SPAN = 2048, WINDOW = 2048;
    const int periods = juce::jmax(1, (int) (SPAN / t0));
    const int lag = (int) std::lround(periods * t0);
    const int reach = juce::jlimit(2, juce::jmax(2, (int) (t0 / 2)), (periods + 3) / 4);
    const int64 start = centre - (WINDOW + lag) / 2;
    if (start < from || start + WINDOW + lag + reach > to)
        return t0;
    std::vector<double> d((size_t) (2 * reach + 1));
    for (size_t i = 0; i < d.size(); i++) {
        const int64 shift = lag - reach + (int64) i;
        double sum = 0;
        for (int64 j = start; j < start + WINDOW; j++) {
            const double step = (double) x[(size_t) j] - x[(size_t) (j + shift)];
            sum += step * step;
        }
        d[i] = sum;
    }
    const size_t best = (size_t) (std::min_element(d.begin(), d.end()) - d.begin());
    if (best == 0 || best + 1 == d.size())
        return t0;
    return ((double) (lag - reach) + (double) best + vertex(d[best - 1], d[best], d[best + 1])) / periods;
}

// The pitch (Hz) of a steady note between from and to: the median of 20 ms YIN frames, each refined.
// The search spans expectedHz / 5 to expectedHz * 5: the octave switches move the pitch, and oscillators a fifth
// apart repeat an octave under the lower one.
Value heldPitch(const std::vector<float> &x, int64 from, int64 to, double expectedHz)
{
    const int64 reach = (int64) std::ceil(5 * SR / expectedHz);
    const int count = (int) ((to - from - 2 * reach) / (20 * MS)) + 1;
    const std::vector<double> cents = pitchTrack(x, from + reach, count, 20 * MS, expectedHz / 5, expectedHz * 5);
    std::vector<double> voiced;
    for (int k = 0; k < count; k++) {
        if (std::isnan(cents[(size_t) k]))
            continue;
        const double t0 = SR / (440 * std::pow(2.0, cents[(size_t) k] / 1200));
        const double period = refine(x, from, to, from + reach + (int64) k * 20 * MS, t0);
        voiced.push_back(1200 * std::log2(SR / period / 440));
    }
    if (voiced.size() < 5 || voiced.size() * 2 < cents.size())
        return {0, "no steady pitch"};
    return {440 * std::pow(2.0, median(voiced) / 1200)};
}

struct Frame {
    std::vector<float> magnitude;                    // bins 0 to FFT_SIZE / 2
    double level = 0;                                // RMS
};

// The magnitude spectrum (Hann window) and the RMS of the 20 ms from `start`. Samples outside x count as silence.
Frame analyseFrame(const std::vector<float> &x, int64 start)
{
    constexpr int LENGTH = 20 * MS;
    static const juce::dsp::FFT fft(FFT_ORDER);
    std::vector<float> data(2 * FFT_SIZE);
    double energy = 0;
    for (int i = 0; i < LENGTH; i++) {
        const int64 at = start + i;
        if (at < 0 || at >= (int64) x.size())
            continue;
        const float sample = x[(size_t) at];
        energy += (double) sample * sample;
        data[(size_t) i] = sample * (float) (0.5 - 0.5 * std::cos(TWO_PI * i / LENGTH));
    }
    fft.performFrequencyOnlyForwardTransform(data.data(), true);
    data.resize(BINS);
    return {data, std::sqrt(energy / LENGTH)};
}

// The spectral centroid (Hz): the magnitude-weighted mean frequency from 20 Hz to 20 kHz, over the bins above
// `gate`. Noise adds magnitude to all 426 bins, so 30 dB down it can move a dark tone's centroid an octave.
// 0: no bin is over the gate. GATE (12 dB over the mean noise magnitude) passes about 3 noise bins in a million.
constexpr float GATE = 4.0f;
double centroid(const Frame &frame, const std::vector<float> &gate)
{
    double weighted = 0, total = 0;
    for (size_t bin = 1; (double) bin * BIN_HZ <= 20000; bin++) {
        if (frame.magnitude[bin] <= gate[bin])
            continue;
        weighted += (double) bin * BIN_HZ * frame.magnitude[bin];
        total += frame.magnitude[bin];
    }
    if (total <= 0)
        return 0;
    return weighted / total;
}

// The first time (in frames, interpolated) in [from, to) where a track reaches `level`.
// The track goes up to the level when `rising`, else down. The result is -1 when the track does not reach it.
double crossing(const std::vector<double> &track, int from, int to, double level, bool rising)
{
    const auto begin = track.begin() + from, end = track.begin() + to;
    const auto reached = std::find_if(begin, end, [=](double v) { return rising ? v >= level : v <= level; });
    if (reached == end)
        return -1;
    const int at = (int) (reached - track.begin());
    const double before = at > from ? track[(size_t) at - 1] : NAN;
    if (std::isnan(before))
        return at;
    return at - 1 + (level - before) / (track[(size_t) at] - before);
}

// The energy of a track (mean and slope 0) that a wave of `cycles` per frame explains: a sine and its second and
// third harmonics, so a triangle LFO or a bent response does not pull the rate. Each sine loses its own mean and
// slope, which makes this a joint fit with an offset and a slope.
double waveFit(const std::vector<double> &track, double cycles)
{
    constexpr size_t N = 6;                          // the sine and cosine of each harmonic
    const size_t n = track.size();
    const double centre = 0.5 * (double) (n - 1);
    std::vector<std::array<double, N>> x(n);
    std::array<double, N> mean{}, slope{};
    double spread = 0;
    for (size_t i = 0; i < n; i++) {
        const double t = (double) i - centre;
        for (size_t k = 0; k < N / 2; k++) {
            const double phase = TWO_PI * cycles * (double) (k + 1) * (double) i;
            x[i][2 * k] = std::sin(phase);
            x[i][2 * k + 1] = std::cos(phase);
        }
        for (size_t j = 0; j < N; j++) {
            mean[j] += x[i][j] / (double) n;
            slope[j] += x[i][j] * t;
        }
        spread += t * t;
    }
    std::array<std::array<double, N>, N> a{};
    std::array<double, N> b{};
    for (size_t i = 0; i < n; i++) {
        const double t = (double) i - centre;
        for (size_t j = 0; j < N; j++)
            x[i][j] -= mean[j] + slope[j] / spread * t;
        for (size_t r = 0; r < N; r++) {
            b[r] += x[i][r] * track[i];
            for (size_t c = 0; c <= r; c++)
                a[r][c] += x[i][r] * x[i][c];
        }
    }
    // The explained energy b' inverse(a) b is |inverse(L) b|^2, where a = L L' (Cholesky).
    std::array<std::array<double, N>, N> l{};
    std::array<double, N> z{};
    double energy = 0;
    for (size_t r = 0; r < N; r++) {
        for (size_t c = 0; c < r; c++) {
            double sum = a[r][c];
            for (size_t k = 0; k < c; k++)
                sum -= l[r][k] * l[c][k];
            l[r][c] = sum / l[c][c];
        }
        double diagonal = a[r][r], sum = b[r];
        for (size_t k = 0; k < r; k++) {
            diagonal -= l[r][k] * l[r][k];
            sum -= l[r][k] * z[k];
        }
        if (diagonal <= 1e-9 * a[r][r])
            return 0;
        l[r][r] = std::sqrt(diagonal);
        z[r] = sum / l[r][r];
        energy += z[r] * z[r];
    }
    return energy;
}

struct Periodicity {
    double period = 0;                               // frames
    double strength = 0;                             // the part of the track's energy that the wave explains, 0..1
};

// The track without its straight line. A NaN frame takes the value before it. Empty when all frames are NaN.
std::vector<double> detrend(std::vector<double> track)
{
    const auto known = std::find_if(track.begin(), track.end(), [](double v) { return !std::isnan(v); });
    if (known == track.end())
        return {};
    double held = *known;
    for (auto &v : track) {
        if (std::isnan(v))
            v = held;
        held = v;
    }
    const double n = (double) track.size(), centre = (n - 1) / 2;
    const double mean = std::accumulate(track.begin(), track.end(), 0.0) / n;
    double covariance = 0, spread = 0;
    for (size_t i = 0; i < track.size(); i++) {
        covariance += ((double) i - centre) * (track[i] - mean);
        spread += ((double) i - centre) * ((double) i - centre);
    }
    const double slope = spread > 0 ? covariance / spread : 0;
    for (size_t i = 0; i < track.size(); i++)
        track[i] -= mean + slope * ((double) i - centre);
    return track;
}

// The standard deviation of a detrended track, 0 when it is empty
double deviation(const std::vector<double> &track)
{
    if (track.empty())
        return 0;
    return std::sqrt(std::inner_product(track.begin(), track.end(), track.begin(), 0.0) / (double) track.size());
}

// How a detrended track repeats. The highest autocorrelation peak after the first zero finds the period. With under
// three periods, that peak moves a few percent with the phase, so the best wave fit within 20% sets the period.
Periodicity periodicity(const std::vector<double> &track)
{
    const double n = (double) track.size(), sd = deviation(track), power = sd * sd;
    if (power <= 0)
        return {};

    // The biased autocorrelation gets smaller as the lag increases, so it selects one period, not two.
    std::vector<double> r(track.size() * 2 / 3 + 1);
    for (size_t lag = 0; lag < r.size(); lag++)
        r[lag] = std::inner_product(track.begin() + (std::ptrdiff_t) lag, track.end(), track.begin(), 0.0)
                 / (n * power);
    const auto zero = std::find_if(r.begin(), r.end(), [](double v) { return v < 0; });
    if (zero == r.end())
        return {};
    const size_t lag = (size_t) (std::max_element(zero, r.end()) - r.begin());
    if (lag + 1 >= r.size())
        return {};
    double period = (double) lag, best = 0;
    for (int step = -200; step <= 200; step++) {
        const double candidate = (double) lag * (1 + step / 1000.0);
        const double fit = waveFit(track, 1 / candidate);
        if (fit > best) {
            best = fit;
            period = candidate;
        }
    }
    return {period, best / (n * power)};
}

struct Modulation {
    Value rate;                                      // Hz
    const char *track = "";                          // the track that repeats most
};

// The LFO rate on a note of hz, from `duringFrom` (250 ms after the wheel goes up) to `to`: the most periodic of the
// pitch, level and centroid tracks, every 5 ms. A track counts only when the wheel moves it: at least 3 cents,
// 0.25 dB or 0.03 octave (standard deviation), and 2.5x as much as from `base` to `up` (detrending a sub-cycle slow
// beat in the shorter pre-wheel window halves its residual SD, so an unmodulated slow beat sits near 2x).
Modulation lfo(const std::vector<float> &x, int64 base, int64 up, int64 duringFrom, int64 to, double hz)
{
    constexpr int HOP = 5 * MS;
    const auto tracksOf = [&](int64 from, int64 end) {
        const int count = juce::jmax(0, (int) ((end - from) / HOP));
        // The level: the RMS over four periods, so a periodic tone has no ripple.
        std::vector<double> level = rms(x, from, count, (int) std::lround(4 * SR / hz), HOP);
        for (auto &v : level)
            v = 20 * std::log10(std::max(v, 1e-9));
        // A steady noise floor does not move with the LFO, so the centroid here has no gate.
        const std::vector<float> noGate(BINS);
        std::vector<double> brightness((size_t) count);
        for (size_t k = 0; k < brightness.size(); k++) {
            const double hzAt = centroid(analyseFrame(x, from + (int64) k * HOP - 10 * MS), noGate);
            brightness[k] = std::log2(std::max(hzAt, 1.0));
        }
        // An octave error is not vibrato, so each pitch frame moves to the octave nearest the median.
        std::vector<double> cents = pitchTrack(x, from, count, HOP, hz / 2, hz * 2), voiced;
        std::copy_if(cents.begin(), cents.end(), std::back_inserter(voiced), [](double c) { return !std::isnan(c); });
        const double middle = median(voiced);
        for (auto &c : cents)
            c -= 1200 * std::round((c - middle) / 1200);
        return std::array<std::vector<double>, 3>{detrend(cents), detrend(level), detrend(brightness)};
    };
    const auto before = tracksOf(base, up), during = tracksOf(duringFrom, to);
    const char *const names[] = {"pitch", "level", "centroid"};
    const double depths[] = {3.0, 0.25, 0.03};
    Modulation found{{0, "no modulation"}};
    double strongest = 0.25;
    for (size_t i = 0; i < 3; i++) {
        const double moved = deviation(during[i]);
        if (moved < depths[i] || moved < 2.5 * deviation(before[i]))
            continue;
        const Periodicity track = periodicity(during[i]);
        if (track.strength < strongest)
            continue;
        strongest = track.strength;
        found = {{SR / (track.period * HOP)}, names[i]};
    }
    return found;
}

// The glide time (s): the pitch goes from 10% to 90% of the way from its level in the 100 ms before `from` to its
// level in the last fifth of the note. The track gives both levels, so an offset of the tracker cancels: a second
// oscillator moves the dip of YIN by tens of cents. A 5-frame median without NaN frames stops one octave error or
// gap from crossing a threshold.
Value glideTime(const std::vector<float> &x, int64 from, int64 to, double fromHz, double toHz)
{
    constexpr int HOP = 2 * MS, LEAD = 50;
    const int count = LEAD + (int) ((to - from) / HOP);
    const double lowest = std::min(fromHz, toHz) / 1.1;
    const std::vector<double> track =
        pitchTrack(x, from - LEAD * HOP, count, HOP, lowest, std::max(fromHz, toHz) * 1.1);
    // The median of the frames [a, b) that have a pitch
    const auto medianOf = [](const std::vector<double> &frames, int a, int b) {
        std::vector<double> pitched;
        std::copy_if(frames.begin() + a, frames.begin() + b, std::back_inserter(pitched),
                     [](double c) { return !std::isnan(c); });
        return median(pitched);
    };
    std::vector<double> smooth((size_t) juce::jmax(count, 0));
    for (int k = 0; k < count; k++)
        smooth[(size_t) k] = medianOf(track, juce::jmax(0, k - 2), juce::jmin(count, k + 3));
    const double start = medianOf(smooth, 0, LEAD), interval = medianOf(smooth, count - count / 5, count) - start;
    if (std::isnan(interval))
        return {0, "no pitch"};
    // An interval more than 10% off the interval of the held pitches: the glide still moves, or the track is wrong.
    const double nominal = 1200 * std::log2(toHz / fromHz);
    if (std::abs(interval - nominal) > 0.1 * std::abs(nominal))
        return {0, "no steady end"};
    // The glide starts at `from`. The frames before it see it only through their window.
    const double at10 = crossing(smooth, LEAD, count, start + 0.1 * interval, interval > 0);
    if (at10 < 0)
        return {0, "no glide"};
    const double at90 = crossing(smooth, (int) at10, count, start + 0.9 * interval, interval > 0);
    if (at90 < 0)
        return {0, "under 90% at note-off"};
    const double seconds = (at90 - at10) * HOP / SR;
    // Each frame spans 2 periods of `lowest`. Under 2.5 frames, the smear moves the time by more than 10%.
    if (seconds < 5 / lowest)
        return {0, "too fast to track"};
    return {seconds};
}

// One test of the MIDI file, in render samples
struct Segment {
    int preset = 0;
    juce::String kind;                               // held, wheel, glide or velocity
    int key = 0, velocity = 0;
    int64 on = 0, off = 0;
    int key2 = 0;                                    // the second note of a glide
    int64 on2 = 0, off2 = 0;
    int64 up = 0, down = 0;                          // the wheel: CC 1 goes to 127, then back to 0
    int64 next = 0;                                  // the next note-on; the release measure stops there
};

struct Preset {
    int number = 0;
    int64 start = 0, end = 0;
};

struct Timeline {
    std::vector<std::pair<int64, juce::MidiMessage>> events;   // what the plugin plays, in time order
    std::vector<Preset> presets;
    std::vector<Segment> segments;
    int64 length = 0;                                // the render: the last event and the tail, in whole blocks
};

// The events and the tests of a MIDI file from tools/make_calibration.py.
// Its markers are "preset NN", then "preset NN held K", "wheel", "glide" and "velocity V".
// "staccato" has no measure.
Timeline readTimeline(const juce::File &file)
{
    juce::FileInputStream in(file);
    juce::MidiFile midi;
    if (!in.openedOk() || !midi.readFrom(in))
        throw std::runtime_error("cannot read the MIDI file " + file.getFullPathName().toStdString());
    midi.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence all;
    for (int track = 0; track < midi.getNumTracks(); track++)
        all.addSequence(*midi.getTrack(track), 0.0);

    Timeline timeline;
    std::vector<std::pair<int64, juce::String>> markers;
    for (const auto *holder : all) {
        const juce::MidiMessage &m = holder->message;
        const int64 at = (int64) std::llround(m.getTimeStamp() * SR);
        if (m.isTextMetaEvent() && m.getMetaEventType() == 6)
            markers.emplace_back(at, m.getTextFromTextMetaEvent());
        if (!m.isMetaEvent())
            timeline.events.emplace_back(at, m);
    }
    if (timeline.events.empty())
        throw std::runtime_error("no events in " + file.getFullPathName().toStdString());
    timeline.length = (timeline.events.back().first + TAIL) / BLOCK * BLOCK + BLOCK;

    const auto &events = timeline.events;
    const auto find = [&events](int64 from, const std::function<bool(const juce::MidiMessage &)> &matches) {
        return std::find_if(events.begin(), events.end(),
                            [&](const auto &event) { return event.first >= from && matches(event.second); });
    };
    const auto timeOf = [&](auto event) {
        if (event == events.end())
            return timeline.length;
        return event->first;
    };
    const auto isNoteOn = [](const juce::MidiMessage &m) { return m.isNoteOn(); };
    const auto offOf = [&](int64 from, int key) {
        return timeOf(find(from, [key](const juce::MidiMessage &m) {
            return m.isNoteOff() && m.getNoteNumber() == key;
        }));
    };
    for (const auto &[at, text] : markers) {
        const juce::StringArray words = juce::StringArray::fromTokens(text, false);
        if (words[0] != "preset" || words[2] == "staccato")
            continue;
        if (words.size() == 2) {
            timeline.presets.push_back({words[1].getIntValue(), at, timeline.length});
            continue;
        }
        const auto note = find(at, isNoteOn);
        if (note == events.end())
            continue;
        Segment s{words[1].getIntValue(), words[2], note->second.getNoteNumber(), note->second.getVelocity(),
                  note->first};
        s.off = offOf(s.on, s.key);
        s.next = timeOf(find(s.off, isNoteOn));
        const auto second = find(s.on + 1, isNoteOn);
        if (s.kind == "glide" && second != events.end()) {
            s.key2 = second->second.getNoteNumber();
            s.on2 = second->first;
            s.off2 = offOf(s.on2, s.key2);
        }
        if (s.kind == "wheel") {
            s.up = timeOf(find(s.on, [](const juce::MidiMessage &m) {
                return m.isControllerOfType(1) && m.getControllerValue() > 0;
            }));
            s.down = timeOf(find(s.up + 1, [](const juce::MidiMessage &m) {
                return m.isControllerOfType(1) && m.getControllerValue() == 0;
            }));
        }
        timeline.segments.push_back(s);
    }
    if (timeline.presets.empty())
        throw std::runtime_error("no \"preset NN\" markers in " + file.getFullPathName().toStdString());
    for (size_t i = 0; i + 1 < timeline.presets.size(); i++)
        timeline.presets[i].end = timeline.presets[i + 1].start;
    return timeline;
}

// The left channel of the plugin's render at 48 kHz: 512-sample blocks, each event at its sample, as a host plays it.
// The message loop does not run, so the host's program does not follow a program change. The engine keeps the
// preset meanwhile (SpProcessor::sendParams).
std::vector<float> renderPlugin(const Timeline &timeline, SpProcessor &proc)
{
    proc.setValue(sp::P_VOICES, 0);
    proc.setPlayConfigDetails(0, 2, SR, BLOCK);
    proc.prepareToPlay(SR, BLOCK);
    std::vector<float> out((size_t) timeline.length);
    juce::AudioBuffer<float> buffer(2, BLOCK);
    auto event = timeline.events.begin();
    for (int64 at = 0; at < timeline.length; at += BLOCK) {
        juce::MidiBuffer midi;
        for (; event != timeline.events.end() && event->first < at + BLOCK; ++event)
            midi.addEvent(event->second, (int) (event->first - at));
        buffer.clear();
        proc.processBlock(buffer, midi);
        std::copy_n(buffer.getReadPointer(0), BLOCK, out.begin() + at);
    }
    return out;
}

// The position of a render sample in the unit's recording: offset + (1 + drift) * sample.
struct TimeMap {
    double offset = 0, drift = 0;
    double residual = 0;                             // the largest distance of a preset from that line (samples)
};

// The lag (frames) of b against a, in [lo, hi], with the best correlation over a[from, from + count).
// Frame i of a goes with frame i * stretch + lag of b. Parabolic interpolation gives a fraction of a frame.
// Frames outside b take the lowest value of b.
double bestLag(const std::vector<double> &a, const std::vector<double> &b, int from, int count, int lo, int hi,
               double stretch)
{
    const double outside = *std::min_element(b.begin(), b.end());
    const int64 sizeB = (int64) b.size();
    const double meanA = std::accumulate(a.begin() + from, a.begin() + from + count, 0.0) / count;
    std::vector<double> score((size_t) (hi - lo + 1));
    for (int lag = lo; lag <= hi; lag++) {
        double sumB = 0, sumBB = 0, sumAB = 0;
        for (int i = from; i < from + count; i++) {
            const int64 j = (int64) std::llround(i * stretch) + lag;
            const double vb = j >= 0 && j < sizeB ? b[(size_t) j] : outside;
            sumB += vb;
            sumBB += vb * vb;
            sumAB += (a[(size_t) i] - meanA) * vb;
        }
        score[(size_t) (lag - lo)] = sumAB / std::sqrt(std::max(sumBB - sumB * sumB / count, 1e-12));
    }
    const size_t best = (size_t) (std::max_element(score.begin(), score.end()) - score.begin());
    if (best == 0 || best + 1 == score.size())
        return lo + (double) best;
    return lo + (double) best + vertex(score[best - 1], score[best], score[best + 1]);
}

// Finds the render in the unit's recording. The envelopes are in dB and 60 dB deep, so noise counts as silence.
// The first minute can be anywhere; then each preset is within 1 s of the one before (10 ms, then 1 ms frames).
// A Theil-Sen line through the presets gives the drift and ignores a bad preset. The second pass stretches the
// render by the drift of the first, so the drift does not blur a preset.
TimeMap align(const std::vector<float> &unit, const std::vector<float> &plugin, const std::vector<Preset> &presets)
{
    const auto envelopes = [](const std::vector<float> &x) {
        std::vector<double> fine = rms(x, 0, (int) (x.size() / MS), 10 * MS, MS);
        const double low = std::max(*std::max_element(fine.begin(), fine.end()), 1e-9) / 1000;
        for (auto &v : fine)
            v = 20 * std::log10(std::max(v, low));
        std::vector<double> coarse;
        for (size_t i = 0; i < fine.size(); i += 10)
            coarse.push_back(fine[i]);
        return std::make_pair(coarse, fine);
    };
    const auto [coarseUnit, fineUnit] = envelopes(unit);
    const auto [coarsePlugin, finePlugin] = envelopes(plugin);

    const int minute = juce::jmin(6000, (int) coarsePlugin.size());
    const int latest = juce::jmax(-100, (int) coarseUnit.size() - minute);
    TimeMap map{bestLag(coarsePlugin, coarseUnit, 0, minute, -100, latest, 1.0) * 10 * MS};
    for (int pass = 0; pass < 2; pass++) {
        const double stretch = 1 + map.drift;
        double lag = map.offset / (10 * MS);
        std::vector<std::pair<double, double>> offsets;  // the middle of a preset (render sample), its offset (samples)
        for (const auto &preset : presets) {
            const int from = (int) (preset.start / (10 * MS));
            const int count = juce::jmin((int) (preset.end / (10 * MS)), (int) coarsePlugin.size()) - from;
            if (count < 100)
                continue;
            const int near = (int) std::lround(lag);
            lag = bestLag(coarsePlugin, coarseUnit, from, count, near - 100, near + 100, stretch);
            const int guess = (int) std::lround(lag * 10);
            const int fineCount = juce::jmin(count * 10, (int) finePlugin.size() - from * 10);
            const double fine = bestLag(finePlugin, fineUnit, from * 10, fineCount, guess - 15, guess + 15, stretch);
            const double middle = 0.5 * (double) (preset.start + preset.end);
            offsets.emplace_back(middle, fine * MS + map.drift * middle);
        }

        std::vector<double> slopes;
        for (size_t i = 0; i < offsets.size(); i++)
            for (size_t j = i + 1; j < offsets.size(); j++)
                slopes.push_back((offsets[j].second - offsets[i].second) / (offsets[j].first - offsets[i].first));
        // One preset gives no drift.
        if (slopes.empty())
            slopes.push_back(0.0);
        const double drift = median(slopes);
        std::vector<double> intercepts;
        for (const auto &[at, offset] : offsets)
            intercepts.push_back(offset - drift * at);
        const double offset = median(intercepts);
        double residual = 0;
        for (const auto &[at, presetOffset] : offsets)
            residual = std::max(residual, std::abs(presetOffset - offset - drift * at));
        map = {offset, drift, residual};
    }
    return map;
}

struct Noise {
    double floor = 1e-7;                             // RMS
    std::vector<float> spectrum = std::vector<float>(BINS);   // the mean magnitude in each bin
};

// The noise of a recording, from the quietest 5% of its 20 ms frames.
// The floor is their 5th-percentile RMS, at least -140 dBFS. The spectrum is their mean magnitude.
Noise noiseOf(const std::vector<float> &x)
{
    const std::vector<double> levels = rms(x, 10 * MS, (int) (x.size() / (20 * MS)), 20 * MS, 20 * MS);
    if (levels.empty())
        return {};
    std::vector<double> sorted = levels;
    const auto fifth = sorted.begin() + (std::ptrdiff_t) sorted.size() / 20;
    std::nth_element(sorted.begin(), fifth, sorted.end());
    Noise noise{std::max(*fifth, 1e-7)};
    int quiet = 0;
    for (size_t k = 0; k < levels.size(); k++) {
        if (levels[k] > *fifth)
            continue;
        const Frame frame = analyseFrame(x, (int64) k * 20 * MS);
        for (size_t bin = 0; bin < BINS; bin++)
            noise.spectrum[bin] += frame.magnitude[bin];
        quiet++;
    }
    for (auto &magnitude : noise.spectrum)
        magnitude /= (float) quiet;
    return noise;
}

// One recording: its samples, the position of each render sample in it, and its noise.
struct Take {
    const std::vector<float> &x;
    TimeMap map;
    Noise noise;

    int64 at(int64 renderSample) const
    {
        return (int64) std::llround(map.offset + (1 + map.drift) * (double) renderSample);
    }
};

enum Kind { PITCH, ATTACK, DECAY, RELEASE, CENTROID, LFO, GLIDE, VELOCITY };
const char *const KIND_NAMES[] = {"pitch", "attack", "decay", "release", "centroid", "lfo rate", "glide", "velocity"};
enum Result { PASS, FAIL, SKIP, INFO };
const char *const RESULT_NAMES[] = {"PASS", "FAIL", "SKIP", "INFO"};

// One line of a table. The difference is the plugin against the unit. The miss is |difference| / target.
struct Row {
    int preset = 0;
    Kind kind = PITCH;
    juce::String label;
    Value unit, plugin;
    double difference = 0;
    double miss = 0;
    Result result = SKIP;
    juce::String note = {};
};

// SKIP when neither take has the measure, FAIL when one lacks it, else PASS or FAIL against the target.
// The centroid's difference (octaves) comes from its frames; the others' from the two values.
Row judge(int preset, Kind kind, const juce::String &label, const Value &unit, const Value &plugin, double octaves = 0)
{
    Row row{preset, kind, label, unit, plugin};
    if (unit.none != nullptr && plugin.none != nullptr) {
        row.note = unit.none;
        if (std::strcmp(unit.none, plugin.none) != 0)
            row.note = juce::String("unit: ") + unit.none + ", plugin: " + plugin.none;
        return row;
    }
    if (unit.none != nullptr || plugin.none != nullptr) {
        const bool unitHasNone = unit.none != nullptr;
        row.note = juce::String(unitHasNone ? "unit: " : "plugin: ") + (unitHasNone ? unit.none : plugin.none);
        row.miss = INFINITY;
        row.result = FAIL;
        return row;
    }
    // Two times of zero give 0, not NaN.
    const bool same = juce::exactlyEqual(plugin.v, unit.v);
    const double ratio = same ? 0 : plugin.v / unit.v - 1;
    row.difference = ratio;
    switch (kind) {
    case PITCH: {
        row.difference = 1200 * std::log2(plugin.v / unit.v);
        row.miss = std::abs(row.difference) / PITCH_CENTS;
        // Oscillators a fifth apart repeat an octave under the lower one, so other oscillator levels can move the
        // period by an octave. The note then gives the rest of the difference.
        const double whole = std::round(row.difference / 1200), rest = row.difference - 1200 * whole;
        if (std::abs(whole) >= 1 && std::abs(rest) < 50)
            row.note = juce::String::formatted("%+.0f octave and %+.1f c", whole, rest);
        break;
    }
    case CENTROID:
        row.difference = octaves;
        row.miss = octaves / CENTROID_OCTAVES;
        break;
    case LFO:
        row.miss = std::abs(ratio) / RATE_RATIO;
        break;
    case VELOCITY:
        row.difference = plugin.v - unit.v;
        row.result = INFO;
        return row;
    case ATTACK:
    case DECAY:
    case RELEASE:
    case GLIDE:
        row.miss = std::abs(ratio) / TIME_RATIO;
        if (std::abs(plugin.v - unit.v) <= TIME_RESOLUTION)
            row.miss = 0;
        break;
    }
    row.result = row.miss <= 1 ? PASS : FAIL;
    return row;
}

// The pitch, envelope and centroid rows of one held note. hzUnit and hzPlugin are its pitch in each take.
std::vector<Row> compareHeld(int preset, const Segment &s, const Take &unit, const Take &plugin, const Value &hzUnit,
                             const Value &hzPlugin)
{
    const juce::String note = juce::MidiMessage::getMidiNoteName(s.key, true, true, 4);
    std::vector<Row> rows{judge(preset, PITCH, "pitch " + note, hzUnit, hzPlugin)};

    // The level every 1 ms from note-on to the next note-on: the RMS over the longer period of the two takes, so a
    // periodic tone has no ripple and the two takes get the same smoothing. Without a pitch, the RMS is over 20 ms.
    struct Shape {
        std::vector<double> level;
        int held = 0;                                // frames to note-off
        double atOff = 0;                            // the level in the 20 ms before note-off
        double floor = 0;
    };
    const int window = [&] {
        double lowest = INFINITY;
        for (const Value *hz : {&hzUnit, &hzPlugin})
            if (hz->none == nullptr)
                lowest = std::min(lowest, hz->v);
        if (std::isinf(lowest))
            return 20 * MS;
        return (int) std::lround(SR / lowest);
    }();
    const auto shapeOf = [&s, window](const Take &take) {
        const int64 on = take.at(s.on);
        const int held = (int) ((take.at(s.off) - on) / MS);
        const std::vector<double> level = rms(take.x, on, (int) ((take.at(s.next) - on) / MS), window, MS);
        const double atOff =
            median(std::vector<double>(level.begin() + juce::jmax(0, held - 20), level.begin() + held));
        return Shape{level, held, atOff, take.noise.floor};
    };
    const Shape unitShape = shapeOf(unit), pluginShape = shapeOf(plugin);

    // The two takes use the same release drop under the level at note-off: 20 dB, or less so that the end stays
    // 6 dB over the noise floor of each.
    const double headroom = std::min(unitShape.atOff / unitShape.floor, pluginShape.atOff / pluginShape.floor);
    const double drop = std::min(20.0, 20 * std::log10(headroom) - 6);
    struct Times {
        Value attack, decay, release;
        double depth = INFINITY;                     // dB from the peak down to the sustain
    };
    const auto timesOf = [drop](const Shape &shape) {
        const std::vector<double> &level = shape.level;
        const auto heldEnd = level.begin() + shape.held;
        const double maxLevel = *std::max_element(level.begin(), heldEnd);
        const Value silent{0, "silent"};
        if (maxLevel < 4 * shape.floor)
            return Times{silent, silent, silent};
        // Pick the first crest within 5% of the maximum so two equal beat crests do not trade places.
        const auto nearTop = std::find_if(level.begin(), heldEnd, [maxLevel](double v) { return v >= 0.95 * maxLevel; });
        const auto crestEnd = std::adjacent_find(nearTop, heldEnd, [](double a, double b) { return b <= a; });
        const auto top = crestEnd == heldEnd ? heldEnd - 1 : crestEnd;
        const int peakAt = (int) (top - level.begin());
        const double peak = *top;

        const Value attack{crossing(level, 0, peakAt + 1, 0.9 * peak, true) / 1000};

        // The sustain level is the median of the last fifth of the note. The decay ends 90% of the way down to it.
        const double sustain =
            median(std::vector<double>(level.begin() + shape.held * 4 / 5, level.begin() + shape.held));
        const double decayEnd = crossing(level, peakAt, shape.held, sustain + 0.1 * (peak - sustain), false);
        const Value decay = [&] {
            if (sustain >= 0.9 * peak || decayEnd < 0)
                return Value{0, "no decay"};
            return Value{(decayEnd - peakAt) / 1000};
        }();

        const Value release = [&] {
            if (drop < 6)
                return Value{0, "near the noise floor at note-off"};
            const double target = shape.atOff * std::pow(10.0, -drop / 20);
            const double end = crossing(level, shape.held, (int) level.size(), target, false);
            if (end < 0)
                return Value{0, "longer than the gap"};
            return Value{(end - shape.held) / 1000};
        }();
        return Times{attack, decay, release, 20 * std::log10(peak / std::max(sustain, 1e-12))};
    };
    const Times unitTimes = timesOf(unitShape), pluginTimes = timesOf(pluginShape);
    rows.push_back(judge(preset, ATTACK, "attack " + note, unitTimes.attack, pluginTimes.attack));
    Row decay = judge(preset, DECAY, "decay " + note, unitTimes.decay, pluginTimes.decay);
    // Under 6 dB, the decay ends where the level hardly moves, so a small change moves its end a lot.
    if (decay.result != SKIP && unitTimes.depth < 6 && pluginTimes.depth < 6) {
        decay.result = INFO;
        decay.note = juce::String::formatted("%.1f and %.1f dB deep", unitTimes.depth, pluginTimes.depth);
    }
    rows.push_back(decay);
    rows.push_back(judge(preset, RELEASE, "release " + note, unitTimes.release, pluginTimes.release));

    // The centroid every 20 ms of the held note, in the frames 30 dB over the noise floor of both takes.
    // The two takes use the same gate: 12 dB over the mean noise magnitude of the noisier take in each bin.
    std::vector<float> gate(BINS);
    for (size_t bin = 0; bin < BINS; bin++)
        gate[bin] = GATE * std::max(unit.noise.spectrum[bin], plugin.noise.spectrum[bin]);
    std::vector<double> unitHz, pluginHz, octaves;
    for (int64 at = s.on; at + 20 * MS <= s.off; at += 20 * MS) {
        const Frame u = analyseFrame(unit.x, unit.at(at)), p = analyseFrame(plugin.x, plugin.at(at));
        if (u.level < 31.6 * unit.noise.floor || p.level < 31.6 * plugin.noise.floor)
            continue;
        const double hzU = centroid(u, gate), hzP = centroid(p, gate);
        if (hzU <= 0 || hzP <= 0)
            continue;
        unitHz.push_back(hzU);
        pluginHz.push_back(hzP);
        octaves.push_back(std::abs(std::log2(hzP / hzU)));
    }
    if (octaves.empty()) {
        const Value quiet{0, "near the noise floor"};
        rows.push_back(judge(preset, CENTROID, "centroid " + note, quiet, quiet));
        return rows;
    }
    rows.push_back(judge(preset, CENTROID, "centroid " + note, {median(unitHz)}, {median(pluginHz)}, median(octaves)));
    return rows;
}

// All the rows, preset by preset in the order of the file
std::vector<Row> compare(const Timeline &timeline, const Take &unit, const Take &plugin)
{
    std::vector<Row> rows;
    for (const auto &preset : timeline.presets) {
        std::vector<Segment> tests;
        std::copy_if(timeline.segments.begin(), timeline.segments.end(), std::back_inserter(tests),
                     [&](const Segment &s) { return s.on >= preset.start && s.on < preset.end; });

        // The pitch of each held note over its middle half. The glide and wheel tests also use it.
        std::map<int, Value> unitHz, pluginHz;
        for (const auto &s : tests) {
            if (s.kind != "held")
                continue;
            const int64 quarter = (s.off - s.on) / 4;
            const double expected = juce::MidiMessage::getMidiNoteInHertz(s.key);
            unitHz[s.key] = heldPitch(unit.x, unit.at(s.on + quarter), unit.at(s.off - quarter), expected);
            pluginHz[s.key] = heldPitch(plugin.x, plugin.at(s.on + quarter), plugin.at(s.off - quarter), expected);
        }
        const auto pitchOf = [](const std::map<int, Value> &hz, int key) {
            const auto found = hz.find(key);
            if (found == hz.end())
                return Value{0, "no held note"};
            return found->second;
        };

        std::vector<std::array<double, 3>> velocities;   // velocity, unit dB, plugin dB
        for (const auto &s : tests) {
            if (s.kind == "held") {
                const auto held =
                    compareHeld(preset.number, s, unit, plugin, pitchOf(unitHz, s.key), pitchOf(pluginHz, s.key));
                rows.insert(rows.end(), held.begin(), held.end());
            }
            if (s.kind == "glide") {
                const auto glideOf = [&](const Take &take, const std::map<int, Value> &hz) {
                    const Value from = pitchOf(hz, s.key), to = pitchOf(hz, s.key2);
                    if (from.none != nullptr || to.none != nullptr)
                        return Value{0, "no pitch"};
                    return glideTime(take.x, take.at(s.on2), take.at(s.off2), from.v, to.v);
                };
                rows.push_back(judge(preset.number, GLIDE, "glide", glideOf(unit, unitHz), glideOf(plugin, pluginHz)));
            }
            if (s.kind == "wheel") {
                // Before the wheel: from 250 ms after note-on, after the attack
                const auto lfoOf = [&](const Take &take, const std::map<int, Value> &hz) {
                    const Value note = pitchOf(hz, s.key);
                    if (note.none != nullptr)
                        return Modulation{{0, "no pitch"}};
                    return lfo(take.x, take.at(s.on + 250 * MS), take.at(s.up), take.at(s.up + 250 * MS),
                               take.at(s.down), note.v);
                };
                const Modulation u = lfoOf(unit, unitHz), p = lfoOf(plugin, pluginHz);
                Row row = judge(preset.number, LFO, "lfo rate", u.rate, p.rate);
                if (row.note.isEmpty())
                    row.note = juce::String("in ") + u.track + " / " + p.track;
                rows.push_back(row);
            }
            if (s.kind == "velocity") {
                const auto levelOf = [&s](const Take &take) {
                    const int64 on = take.at(s.on), off = take.at(s.off);
                    return 20 * std::log10(std::max(rms(take.x, (on + off) / 2, 1, (int) (off - on), 1)[0], 1e-9));
                };
                velocities.push_back({(double) s.velocity, levelOf(unit), levelOf(plugin)});
            }
        }

        // The level of each velocity against the level of the highest velocity, for information
        const auto highest = std::max_element(velocities.begin(), velocities.end());
        for (const auto &v : velocities)
            if (&v != &*highest)
                rows.push_back(judge(preset.number, VELOCITY, "velocity " + juce::String((int) v[0]),
                                     {v[1] - (*highest)[1]}, {v[2] - (*highest)[2]}));
    }
    return rows;
}

// A value as the table shows it
juce::String show(Kind kind, const Value &value)
{
    if (value.none != nullptr)
        return "-";
    if (kind == PITCH || kind == LFO)
        return juce::String(value.v, 2) + " Hz";
    if (kind == CENTROID)
        return juce::String::formatted("%.0f Hz", value.v);
    if (kind == VELOCITY)
        return juce::String::formatted("%+.1f dB", value.v);
    return juce::String(value.v * 1000, 1) + " ms";
}

// The difference of a row as the table shows it
juce::String showDifference(const Row &row)
{
    if (row.unit.none != nullptr || row.plugin.none != nullptr)
        return "-";
    if (row.kind == PITCH)
        return juce::String::formatted("%+.1f c", row.difference);
    if (row.kind == CENTROID)
        return juce::String::formatted("%.2f oct", row.difference);
    if (row.kind == VELOCITY)
        return juce::String::formatted("%+.1f dB", row.difference);
    return juce::String::formatted("%+.1f%%", 100 * row.difference);
}

// One table for each preset, one row for each measure
void printTables(const std::vector<Row> &rows, const std::map<int, juce::String> &names)
{
    for (size_t i = 0; i < rows.size(); i++) {
        const Row &row = rows[i];
        if (i == 0 || rows[i - 1].preset != row.preset)
            std::printf("\n%s\n  %-16s %12s %12s %11s  %s\n", names.at(row.preset).toRawUTF8(), "measure", "unit",
                        "plugin", "difference", "result");
        std::printf("  %-16s %12s %12s %11s  %s  %s\n", row.label.toRawUTF8(), show(row.kind, row.unit).toRawUTF8(),
                    show(row.kind, row.plugin).toRawUTF8(), showDifference(row).toRawUTF8(), RESULT_NAMES[row.result],
                    row.note.toRawUTF8());
    }
}

// The counts, the worst row of each measure, and the tuning offset
void printSummary(const std::vector<Row> &rows)
{
    std::array<int, 4> counts{};
    for (const auto &row : rows)
        counts[(size_t) row.result]++;
    std::printf("%d PASS, %d FAIL, %d SKIP, %d INFO\n", counts[PASS], counts[FAIL], counts[SKIP], counts[INFO]);
    for (int kind = PITCH; kind < VELOCITY; kind++) {
        const Row *worst = nullptr;
        for (const auto &row : rows)
            if (row.kind == kind && (row.result == PASS || row.result == FAIL)
                && (worst == nullptr || row.miss > worst->miss))
                worst = &row;
        if (worst == nullptr) {
            std::printf("  worst %-9s none measured\n", KIND_NAMES[kind]);
            continue;
        }
        std::printf("  worst %-9s %11s  preset %02d %-14s %s  %s\n", KIND_NAMES[kind],
                    showDifference(*worst).toRawUTF8(), worst->preset, worst->label.toRawUTF8(),
                    RESULT_NAMES[worst->result], worst->note.toRawUTF8());
    }
    std::vector<double> cents;
    for (const auto &row : rows)
        if (row.kind == PITCH && row.unit.none == nullptr && row.plugin.none == nullptr)
            cents.push_back(row.difference);
    if (!cents.empty())
        std::printf("  tuning: the unit is %+.1f c from the plugin (the median of %d held notes)\n", -median(cents),
                    (int) cents.size());
}

// The left channel of a 48 kHz audio file
std::vector<float> readWav(const juce::File &file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        throw std::runtime_error("cannot read the audio file " + file.getFullPathName().toStdString());
    if (!juce::exactlyEqual(reader->sampleRate, SR))
        throw std::runtime_error(file.getFileName().toStdString() + " is " + std::to_string((int) reader->sampleRate)
                                 + " Hz; the tool needs 48000 Hz");
    juce::AudioBuffer<float> buffer(1, (int) reader->lengthInSamples);
    reader->read(&buffer, 0, buffer.getNumSamples(), 0, true, false);
    return {buffer.getReadPointer(0), buffer.getReadPointer(0) + buffer.getNumSamples()};
}

// A mono WAV of 32-bit floats at 48 kHz. Floats keep the peaks of a render over full scale.
void writeWav(const juce::File &file, const std::vector<float> &x)
{
    file.deleteFile();
    auto output = std::make_unique<juce::FileOutputStream>(file);
    if (!output->openedOk())
        throw std::runtime_error("cannot write " + file.getFullPathName().toStdString());
    std::unique_ptr<juce::OutputStream> stream = std::move(output);
    const auto options = juce::AudioFormatWriterOptions{}
                             .withSampleRate(SR)
                             .withNumChannels(1)
                             .withBitsPerSample(32)
                             .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    const auto writer = juce::WavAudioFormat().createWriterFor(stream, options);
    const float *channels[] = {x.data()};
    if (writer == nullptr || !writer->writeFromFloatArrays(channels, 1, (int) x.size()))
        throw std::runtime_error("cannot write " + file.getFullPathName().toStdString());
}

// A test tone: the first `harmonics` partials of a sawtooth under 20 kHz at hz(t), times gain(t). t is in seconds.
std::vector<float> synth(double seconds, const std::function<double(double)> &hz,
                         const std::function<double(double)> &gain, int harmonics)
{
    std::vector<float> out((size_t) (seconds * SR));
    double phase = 0;
    for (size_t i = 0; i < out.size(); i++) {
        const double t = (double) i / SR, f = hz(t);
        double sum = 0;
        for (int k = 1; k <= harmonics && k * f < 20000; k++)
            sum += std::sin(k * phase) / k;
        out[i] = (float) (0.5 * gain(t) * sum);
        phase = std::fmod(phase + TWO_PI * f / SR, TWO_PI);
    }
    return out;
}

// Known signals through each measure. With the MIDI file, also the plugin's render against changed copies of it.
int selfTest(const juce::String &midiPath)
{
    int failures = 0;
    const auto check = [&failures](bool ok, const juce::String &what) {
        std::printf("  [%s] %s\n", ok ? " ok " : "FAIL", what.toRawUTF8());
        failures += ok ? 0 : 1;
    };
    const auto constant = [](double value) { return [value](double) { return value; }; };

    std::printf("pitch: the median of 20 ms YIN frames, each refined over k periods\n");
    for (const double hz : {65.406, 220.0, 523.25, 1046.5, 2093.0}) {
        const auto saw = synth(1.0, constant(hz), constant(1.0), 1000);
        const Value found = heldPitch(saw, 0, (int64) saw.size(), hz);
        const double cents = 1200 * std::log2(found.v / hz);
        check(found.none == nullptr && std::abs(cents) < 0.1,
              juce::String::formatted("saw %.2f Hz: %+.3f c", hz, cents));
    }
    {
        const auto sine = synth(1.0, constant(440.0), constant(1.0), 1);
        const double sineCents = 1200 * std::log2(heldPitch(sine, 0, (int64) sine.size(), 440.0).v / 440);
        check(std::abs(sineCents) < 0.1, juce::String::formatted("sine 440 Hz: %+.3f c", sineCents));
        const auto high = synth(1.0, constant(1046.5), constant(1.0), 1000);
        const double highCents = 1200 * std::log2(heldPitch(high, 0, (int64) high.size(), 523.25).v / 1046.5);
        check(std::abs(highCents) < 0.1,
              juce::String::formatted("saw 1046.5 Hz on key C5 (osc at 4'): %+.3f c", highCents));
        auto noisy = synth(1.0, constant(261.63), constant(1.0), 1000);
        juce::Random random(1);
        for (auto &v : noisy)
            v += 0.005f * (2 * random.nextFloat() - 1);
        const double noisyCents = 1200 * std::log2(heldPitch(noisy, 0, (int64) noisy.size(), 261.63).v / 261.63);
        check(std::abs(noisyCents) < 0.1,
              juce::String::formatted("saw 261.63 Hz, noise 40 dB under it: %+.3f c", noisyCents));
    }

    std::printf("centroid: 20 ms Hann frames, the magnitudes over the noise gate\n");
    {
        const std::vector<float> noGate(BINS);
        const double sine = centroid(analyseFrame(synth(0.05, constant(1000.0), constant(1.0), 1), 0), noGate);
        check(std::abs(std::log2(sine / 1000)) < 0.01, juce::String::formatted("sine 1000 Hz: %.1f Hz", sine));
        // A 200 Hz sawtooth has partials k = 1..99 at magnitude 1/k, so its centroid is 200 * 99 / H(99).
        double harmonic = 0;
        for (int k = 1; k <= 99; k++)
            harmonic += 1.0 / k;
        const double expected = 200.0 * 99 / harmonic;
        const std::vector<float> saw = synth(0.05, constant(200.0), constant(1.0), 1000);
        const double clean = centroid(analyseFrame(saw, 0), noGate);
        check(std::abs(std::log2(clean / expected)) < 0.03,
              juce::String::formatted("saw 200 Hz: %.1f Hz, %.1f Hz expected", clean, expected));
        // The same sawtooth with white noise 30 dB under it. The gate comes from 20 s of the noise alone.
        std::vector<float> noise((size_t) (20 * SR));
        juce::Random random(1);
        for (auto &v : noise)
            v = 0.0248f * (2 * random.nextFloat() - 1);
        std::vector<float> noisy = saw;
        for (size_t i = 0; i < noisy.size(); i++)
            noisy[i] += noise[i];
        std::vector<float> gate = noiseOf(noise).spectrum;
        for (auto &magnitude : gate)
            magnitude *= GATE;
        const double gated = centroid(analyseFrame(noisy, 0), gate), reference = centroid(analyseFrame(saw, 0), gate);
        const double ungated = centroid(analyseFrame(noisy, 0), noGate);
        check(std::abs(std::log2(gated / reference)) < 0.03,
              juce::String::formatted("saw 200 Hz, noise 30 dB under it: %.1f Hz, %.1f Hz expected "
                                      "(%.1f Hz without the gate)",
                                      gated, reference, ungated));
    }

    std::printf("lfo rate: the most periodic track that the wheel moves (up at 1 s, measured from 1.25 s to 4 s)\n");
    {
        const double c4 = 261.63;
        const auto lfoOf = [c4](const std::vector<float> &x) {
            return lfo(x, (int64) (0.25 * SR), (int64) SR, (int64) (1.25 * SR), (int64) x.size(), c4);
        };
        const auto checkRate = [&](const std::vector<float> &x, double hz, const juce::String &what) {
            const Modulation found = lfoOf(x);
            check(std::abs(found.rate.v / hz - 1) < 0.01,
                  juce::String::formatted("%s: %.3f Hz in %s", what.toRawUTF8(), found.rate.v, found.track));
        };
        // A sine at hz from when the wheel goes up, 0 before
        const auto wheel = [](double t, double hz, double phase) {
            if (t < 1)
                return 0.0;
            return std::sin(TWO_PI * hz * (t - 1) + phase);
        };
        const auto tremolo = [&](double hz, double phase) {
            return synth(4.0, constant(c4), [=](double t) { return std::pow(10.0, 3 * wheel(t, hz, phase) / 20); },
                         1000);
        };
        const auto vibrato = [=](double t) { return c4 * std::pow(2.0, 50 * wheel(t, 5.3, 0) / 1200); };
        checkRate(synth(4.0, vibrato, constant(1.0), 1000), 5.3, "vibrato 5.3 Hz, 50 c");
        // The unit's LFO is a triangle, and the wheel presets run it near 0.6 Hz.
        const auto triangle = [=](double t) {
            return c4 * std::pow(2.0, 30 * std::asin(wheel(t, 0.6, 0)) / juce::MathConstants<double>::halfPi / 1200);
        };
        checkRate(synth(4.0, triangle, constant(1.0), 1000), 0.6, "triangle vibrato 0.6 Hz, 30 c");
        checkRate(tremolo(3.7, 0), 3.7, "tremolo 3.7 Hz, 3 dB");
        // A slow LFO over the 2.75 s that a wheel test measures, from two start phases
        for (const double phase : {0.0, 2.0})
            checkRate(tremolo(0.7, phase), 0.7, juce::String::formatted("tremolo 0.7 Hz, phase %.0f rad", phase));
        // The wheel moves the tone between sines and sawtooths at hz. A second oscillator 17 c up, at `beat` times
        // the level, beats with the first at 2.6 Hz before the wheel and after it.
        const auto sweep = [&](double hz, double beat) {
            const auto pair = [&](int harmonics) {
                std::vector<float> a = synth(4.0, constant(c4), constant(1.0), harmonics);
                const std::vector<float> b =
                    synth(4.0, constant(c4 * std::pow(2.0, 17 / 1200.0)), constant(beat), harmonics);
                for (size_t i = 0; i < a.size(); i++)
                    a[i] += b[i];
                return a;
            };
            const std::vector<float> sines = pair(1), saws = pair(1000);
            std::vector<float> out(saws.size());
            for (size_t i = 0; i < out.size(); i++) {
                const double mix = 0.5 + 0.5 * wheel((double) i / SR, hz, 0);
                out[i] = (float) (mix * saws[i] + (1 - mix) * sines[i]);
            }
            return out;
        };
        checkRate(sweep(2.2, 0), 2.2, "sine to saw at 2.2 Hz");
        checkRate(sweep(0.7, 0.7), 0.7, "sine to saw at 0.7 Hz, two oscillators beating at 2.6 Hz");
        const Modulation beat = lfoOf(sweep(0, 0.7));
        juce::String beatFound = juce::String(beat.rate.v, 3) + " Hz in " + beat.track;
        if (beat.rate.none != nullptr)
            beatFound = beat.rate.none;
        check(beat.rate.none != nullptr, "the 2.6 Hz beat without the wheel: " + beatFound);
    }

    std::printf("envelope: a 220 Hz note, note-on at 0.5 s, note-off at 2.5 s, next note at 4.5 s\n");
    {
        // A linear attack to 1, an exponential decay to `sustain`, then an exponential release.
        const auto adsr = [](double attack, double decay, double release, double sustain) {
            return [=](double t) {
                const double since = t - 0.5;
                if (since < 0)
                    return 0.0;
                if (since < attack)
                    return since / attack;
                const double level = sustain + (1 - sustain) * std::exp(-(std::min(since, 2.0) - attack) / decay);
                if (since < 2.0)
                    return level;
                return level * std::exp(-(since - 2.0) / release);
            };
        };
        Segment note{0, "held", 57, 100, (int64) (0.5 * SR), (int64) (2.5 * SR)};
        note.next = (int64) (4.5 * SR);
        const auto normal = synth(4.6, constant(220.0), adsr(0.05, 0.1, 0.15, 0.25), 1000);
        const auto slower = synth(4.6, constant(220.0), adsr(0.065, 0.13, 0.195, 0.25), 1000);
        const Take normalTake{normal, {}, {}}, slowerTake{slower, {}, {}};
        const Value hz{220.0};
        // Expected: 90% of a linear attack at 0.9 of its length, and 10% of an exponential decay or release at ln 10
        // time constants.
        const auto same = compareHeld(0, note, normalTake, normalTake, hz, hz);
        const double expected[3] = {0.045, 0.1 * std::log(10.0), 0.15 * std::log(10.0)};
        for (size_t i = 0; i < 3; i++)
            check(same[i + 1].result == PASS && std::abs(same[i + 1].unit.v / expected[i] - 1) < 0.03,
                  juce::String::formatted("%s: %.1f ms, %.1f ms expected", same[i + 1].label.toRawUTF8(),
                                          same[i + 1].unit.v * 1000, expected[i] * 1000));
        const auto slow = compareHeld(0, note, slowerTake, normalTake, hz, hz);
        check(slow[0].result == PASS && slow[1].result == FAIL && slow[2].result == FAIL && slow[3].result == FAIL
                  && slow[4].result == PASS,
              juce::String::formatted("unit envelopes 30%% longer: attack %s, decay %s, release %s; "
                                      "pitch and centroid pass",
                                      showDifference(slow[1]).toRawUTF8(), showDifference(slow[2]).toRawUTF8(),
                                      showDifference(slow[3]).toRawUTF8()));
        const auto shallow = synth(4.6, constant(220.0), adsr(0.05, 0.1, 0.15, 0.8), 1000);
        const auto shallowSlower = synth(4.6, constant(220.0), adsr(0.05, 0.13, 0.15, 0.8), 1000);
        const Row shallowRow = compareHeld(0, note, Take{shallowSlower, {}, {}}, Take{shallow, {}, {}}, hz, hz)[2];
        check(shallowRow.result == INFO,
              juce::String::formatted("a 1.9 dB decay 30%% longer: %s, %s", RESULT_NAMES[shallowRow.result],
                                      shallowRow.note.toRawUTF8()));
    }

    std::printf("glide: from 10%% to 90%% of the interval\n");
    {
        // From hz, then from 1.5 s an exponential glide an octave up with time constant tau: 10% to 90% takes
        // tau * ln 9. upper > 0 adds a second saw that many semitones up, as a second oscillator.
        const auto glideOf = [&constant](double hz, double tau, double upper) {
            const auto pitch = [hz, tau](double t) {
                if (t < 1.5)
                    return hz;
                return hz * std::pow(2.0, 1 - std::exp(-(t - 1.5) / tau));
            };
            std::vector<float> x = synth(3.5, pitch, constant(1.0), 1000);
            if (upper > 0) {
                const double ratio = std::pow(2.0, upper / 12);
                const auto second = synth(3.5, [&pitch, ratio](double t) { return pitch(t) * ratio; },
                                          constant(1.0), 1000);
                for (size_t i = 0; i < x.size(); i++)
                    x[i] += second[i];
            }
            return glideTime(x, (int64) (1.5 * SR), (int64) (3.5 * SR), hz, 2 * hz);
        };
        const auto checkGlide = [&check](const Value &found, double tau, const char *what) {
            const double expected = tau * std::log(9.0);
            check(found.none == nullptr && std::abs(found.v / expected - 1) < 0.05,
                  juce::String::formatted("%s: %.1f ms, %.1f ms expected", what, found.v * 1000, expected * 1000));
        };
        for (const double tau : {0.04, 0.08, 0.2})
            checkGlide(glideOf(130.81, tau, 0), tau, "C3 to C4");
        // The second saw moves the dip of YIN by tens of cents: thresholds at fromHz and toHz read 20% long.
        checkGlide(glideOf(130.81, 0.0426, 18.6), 0.0426, "C3 to C4 with a second saw 18.6 semitones up");
        const Value fast = glideOf(65.41, 0.00676, 0);
        check(fast.none != nullptr,
              juce::String::formatted("C2 to C3 in 14.9 ms, under 2.5 frames: %s",
                                      fast.none == nullptr ? "measured" : fast.none));
    }

    std::printf("alignment: 70 s of notes as four presets, 2.5 s late, noise at -90 dBFS\n");
    {
        // A note every 1.7 s, with different lengths, pitches and levels. speed > 1 plays it faster.
        const auto song = [](double speed) {
            const auto noteAt = [speed](double t) { return (int) std::floor((t * speed - 0.5) / 1.7); };
            const auto hz = [noteAt](double t) { return 110 * std::pow(2.0, (noteAt(t) * 7 % 24) / 12.0); };
            const auto gain = [noteAt, speed](double t) {
                const int i = noteAt(t);
                const double into = t * speed - 0.5 - 1.7 * i;
                if (i < 0 || into > 0.3 + 0.9 * std::fmod(0.618 * i, 1.0))
                    return 0.0;
                return 0.1 + 0.4 * std::fmod(0.382 * i, 1.0);
            };
            return synth(70.0 / speed, hz, gain, 8);
        };
        const auto late = [](std::vector<float> x) {
            x.insert(x.begin(), (size_t) (2.5 * SR), 0.0f);
            juce::Random random(1);
            for (auto &v : x)
                v += 5.5e-5f * (2 * random.nextFloat() - 1);
            return x;
        };
        const std::vector<float> render = song(1.0);
        const int64 quarter = (int64) render.size() / 4;
        const std::vector<Preset> presets{{0, 0, quarter}, {1, quarter, 2 * quarter}, {2, 2 * quarter, 3 * quarter},
                                          {3, 3 * quarter, 4 * quarter}};
        const TimeMap map = align(late(render), render, presets);
        check(std::abs(map.offset - 2.5 * SR) < MS / 2.0 && std::abs(map.drift) < 1e-6,
              juce::String::formatted("offset %.5f s, drift %+.2f ppm", map.offset / SR, map.drift * 1e6));
        const double speed = 1.0058;
        const TimeMap fast = align(late(song(speed)), render, presets);
        check(std::abs(fast.offset - 2.5 * SR) < 2 * MS && std::abs(fast.drift - (1 / speed - 1)) < 50e-6,
              juce::String::formatted("0.58%% fast: offset %.5f s, drift %+.0f ppm, %+.0f ppm expected",
                                      fast.offset / SR, fast.drift * 1e6, (1 / speed - 1) * 1e6));
    }

    if (midiPath.isNotEmpty()) {
        std::printf("the plugin's render of %s against changed copies of it\n", midiPath.toRawUTF8());
        const Timeline timeline = readTimeline(juce::File::getCurrentWorkingDirectory().getChildFile(midiPath));
        SpProcessor proc;
        const std::vector<float> render = renderPlugin(timeline, proc);
        const Take pluginTake{render, {}, noiseOf(render)};
        const auto run = [&](const char *name, const std::vector<float> &unit) {
            const TimeMap map = align(unit, render, timeline.presets);
            const std::vector<Row> rows = compare(timeline, Take{unit, map, noiseOf(unit)}, pluginTake);
            std::printf("\n%s: offset %.5f s, drift %+.1f ppm, presets within %.3f ms\n", name, map.offset / SR,
                        map.drift * 1e6, map.residual / MS);
            printSummary(rows);
            return std::make_pair(map, rows);
        };
        const auto count = [](const std::vector<Row> &rows, const std::function<bool(const Row &)> &matches) {
            return (int) std::count_if(rows.begin(), rows.end(), matches);
        };
        const auto matching = [](Kind kind, Result result) {
            return [=](const Row &row) { return row.kind == kind && row.result == result; };
        };

        std::vector<float> late((size_t) (2.5 * SR), 0.0f);
        late.insert(late.end(), render.begin(), render.end());
        juce::Random random(1);
        for (auto &v : late)
            v += 5.5e-5f * (2 * random.nextFloat() - 1);
        const auto [lateMap, lateRows] = run("the render 2.5 s late, noise at -90 dBFS", late);
        const int lateFails = count(lateRows, [](const Row &row) { return row.result == FAIL; });
        check(std::abs(lateMap.offset - 2.5 * SR) < MS && lateFails == 0 && count(lateRows, matching(PITCH, PASS)) > 0,
              "the render against itself: offset 2.5 s, no FAIL");

        const double speed = std::pow(2.0, 10 / 1200.0);
        std::vector<float> sharp((size_t) ((double) (render.size() - 1024) / speed));
        juce::WindowedSincInterpolator interpolator;
        interpolator.process(speed, render.data(), sharp.data(), (int) sharp.size());
        const auto sharpRows = run("the render 10 c sharp (resampled, 0.58% shorter)", sharp).second;
        check(count(sharpRows, matching(PITCH, FAIL)) > 0 && count(sharpRows, matching(PITCH, PASS)) == 0
                  && count(sharpRows, [](const Row &row) { return row.kind != PITCH && row.result == FAIL; }) == 0,
              "10 c sharp: every pitch fails, nothing else fails");

        std::vector<float> dark = render;
        juce::IIRFilter lowpass;
        lowpass.setCoefficients(juce::IIRCoefficients::makeLowPass(SR, 500.0));
        lowpass.processSamples(dark.data(), (int) dark.size());
        const auto darkRows = run("the render through a 500 Hz lowpass (12 dB per octave)", dark).second;
        // The lowpass cuts 1 kHz by 12 dB, so a note with its centroid over 1 kHz must move more than 1/3 octave.
        // A near sine wave cannot move: no filter changes the centroid of one partial.
        const auto bright = [](const Row &row) {
            return row.kind == CENTROID && row.plugin.none == nullptr && row.plugin.v > 1000;
        };
        const int brightRows = count(darkRows, bright);
        const int brightFails = count(darkRows, [&](const Row &row) { return bright(row) && row.result == FAIL; });
        const int centroidFails = count(darkRows, matching(CENTROID, FAIL));
        const int centroids = centroidFails + count(darkRows, matching(CENTROID, PASS));
        const int otherFails = count(darkRows, [](const Row &row) {
            return (row.kind == PITCH || row.kind == LFO || row.kind == GLIDE) && row.result == FAIL;
        });
        check(brightRows > 0 && brightFails == brightRows && otherFails == 0,
              juce::String::formatted("500 Hz lowpass: %d of %d notes with a centroid over 1 kHz fail "
                                      "(%d of %d centroids in all); pitch, lfo rate and glide pass",
                                      brightFails, brightRows, centroidFails, centroids));
    }
    std::printf(failures > 0 ? "%d FAILED\n" : "all passed\n", failures);
    return failures > 0 ? 1 : 0;
}
} // namespace

int main(int argc, char **argv)
{
    // The timer of the processor needs a message manager.
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args(argv + 1, argc - 1);
    try {
        if (args[0] == "--self-test")
            return selfTest(args[1]);
        if (args.size() < 2 || args.size() > 3) {
            std::printf("usage: OpenAmSpCompare <calibration.mid> <unit.wav> [plugin-out.wav]\n"
                        "       OpenAmSpCompare --self-test [calibration.mid]\n");
            return 1;
        }
        const juce::File cwd = juce::File::getCurrentWorkingDirectory();
        const Timeline timeline = readTimeline(cwd.getChildFile(args[0]));
        const std::vector<float> unit = readWav(cwd.getChildFile(args[1]));
        std::printf("rendering %s through the plugin\n", args[0].toRawUTF8());
        std::fflush(stdout);
        SpProcessor proc;
        const std::vector<float> plugin = renderPlugin(timeline, proc);
        if (args.size() == 3)
            writeWav(cwd.getChildFile(args[2]), plugin);

        const TimeMap map = align(unit, plugin, timeline.presets);
        const Take unitTake{unit, map, noiseOf(unit)}, pluginTake{plugin, {}, noiseOf(plugin)};
        std::printf("the render starts %.4f s into %s, drift %+.1f ppm, every preset within %.2f ms of that\n",
                    map.offset / SR, args[1].toRawUTF8(), map.drift * 1e6, map.residual / MS);
        std::printf("noise floor: unit %.1f dBFS, plugin %.1f dBFS\n", 20 * std::log10(unitTake.noise.floor),
                    20 * std::log10(pluginTake.noise.floor));
        std::printf("difference: the plugin against the unit (+ is higher, longer or faster in the plugin)\n");
        std::map<int, juce::String> names;
        for (const auto &preset : timeline.presets)
            names[preset.number] = "preset " + proc.getProgramName(preset.number);
        const std::vector<Row> rows = compare(timeline, unitTake, pluginTake);
        printTables(rows, names);
        std::printf("\n");
        printSummary(rows);
        const bool failed = std::any_of(rows.begin(), rows.end(), [](const Row &row) { return row.result == FAIL; });
        return failed ? 1 : 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "OpenAmSpCompare: %s\n", e.what());
        return 1;
    }
}
