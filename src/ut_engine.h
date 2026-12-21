// Undertonez engine: the two manuals (a sawtooth master and three undertone dividers each), the noise source, tube
// drive, the two formant filters, envelopes, the LFO, the rhythm clock with its two sequences, and the effects.
// No allocation, locks, files or logging anywhere in here; buffers are members sized in the constructor.
//
// How a voice works.
//   Each manual has one master phase that runs at the pitch of the note. A divider set to n counts the master's
//   cycles 0, 1, .. n-1 and its own phase is (count + master phase) / n: a sawtooth at exactly pitch / n that can
//   never drift against the master, the way the dividers of the 1930s instruments were slaved to their oscillator.
//   n = 2, 3, 4, 5, 6 ... are the undertones: an octave below, an octave and a fifth, two octaves, two octaves and a
//   major third ... (the overtone series upside down, so 4 : 5 : 6 is a minor chord, not a major one).
//   Every sawtooth's jump is rounded with a four-sample polynomial step (polyBLEP) at the divider's own rate, so the
//   low undertones stay clean. Shape blends in a second sawtooth half a cycle late and upside down: at 100 % the
//   two make a square wave.
//   The eight oscillators are mixed (level x mix x pulse), panned by Spread, driven, then go through the two
//   formant filters side by side (each low-pass or band-pass with its own level; high levels clip softly), and the
//   loudness envelope.
#pragma once
#include "ut_params.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ut {
constexpr int TICK = 64, MAXV = 6, NOSC = 8;       // oscillators: A master, A subs 1-3, B master, B subs 1-3
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;
typedef std::array<float, Count> Patch;

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; } // NaN comes out as hi
inline float sat(float x) { return clampf(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + t * (b - a); }
inline float softClip(float x) {
    x = clampf(x, -1.5f, 1.5f);
    return x - (4.0f / 27.0f) * x * x * x; // reaches 1.0 at 1.5, slope 1 at 0
}
inline float fastSin(float phase01) { // sin(2 pi phase), parabolic, within about 0.1 %
    float x = phase01 - std::floor(phase01);
    x = 2.0f * x - 1.0f;
    float y = 4.0f * x * (1.0f - std::fabs(x));
    return -(0.225f * (y * std::fabs(y) - y) + y);
}
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hashBi(uint32_t x) { return float(hash32(x) >> 8) * (2.0f / 16777216.0f) - 1.0f; }   // -1..1
inline float envCoef(float ms, float sr) { return 1.0f - std::exp(-float(TICK) / (sr * 0.001f * ms * 0.35f)); }

struct Env { float atk, dec, sus, rel; };
struct Lfo { float inc; int shape; float fadeTicks; };

// Everything the voices need, worked out from the parameters and the rhythm clock.
struct Ctl {
    float sr = 44100;
    int div[NOSC] = {1, 2, 3, 4, 1, 2, 5, 6};      // masters are 1
    float mix[NOSC] = {0};                         // level x mix x pulse, 0..1
    float shape[2] = {0, 0};
    float semi[2] = {0, 0};                        // each manual's offset from the key, in semitones
    float noise = 0, ncolor = 0.5f, drive = 0, spread = 0.5f, drift = 0.15f;
    int ftype[2] = {1, 2}; float ffreq[2] = {700, 2200}, fres[2] = {0.3f, 0.4f}, flevel[2] = {1, 0.5f};
    float fenv = 0, fkey = 0, fvel = 0, fpress = 0;
    Env amp{}, mod{};
    Lfo lfo{};
    float vib = 0, lformant = 0, trem = 0, wheelVib = 0;
    int limit = 4; bool mono = false, legato = false;
    float glide = 0, bendRange = 2, fine = 0, velLevel = 0.4f, pressLevel = 0;
    unsigned trig = 0; bool retrig = false;        // trig counts the sequences' steps
};
struct Controls { float bend = 0, wheel = 0, pressure = 0; bool pedal = false; };

// The tempo clock: four dividers of it step two four-step sequences.
struct Rhythm {
    double beats = 0, expect = -1;                 // quarter notes
    long last[4] = {0, 0, 0, 0};
    int lastDiv[4] = {0, 0, 0, 0};
    float lastUnit = 0;
    int step[2] = {0, 0};
    unsigned fired = 0;
    bool following = false;
    void restart() {
        beats = 0; expect = -1; step[0] = step[1] = 0;
        for (int i = 0; i < 4; i++) lastDiv[i] = 0;       // the next advance lines the dividers up without firing
    }
    // While the MPC plays, follow its song position; a jump (start, locate, loop) restarts the sequences.
    void follow(bool playing, bool ppqValid, double ppq) {
        if (!playing || !ppqValid || !(ppq > -1e6 && ppq < 1e9)) { following = false; return; }
        if (!following || std::fabs(ppq - expect) > 0.25) restart();
        following = true;
        beats = ppq;
    }
    // n frames on. unit = clock steps in a quarter note; div = each rhythm's divider, route = 0 off, 1 seq 1, 2 seq 2, 3 both.
    void advance(int n, float sr, float bpm, float unit, const int* div, const int* route) {
        beats += double(n) * bpm / (60.0 * sr);
        expect = beats;
        double pos = beats * unit;
        int hit = 0;
        for (int i = 0; i < 4; i++) {
            long k = long(std::floor(pos / std::max(1, div[i])));
            if (div[i] != lastDiv[i] || unit != lastUnit) { lastDiv[i] = div[i]; last[i] = k; continue; }
            if (k > last[i]) hit |= route[i];
            last[i] = k;
        }
        lastUnit = unit;
        for (int q = 0; q < 2; q++)
            if (hit & (1 << q)) { step[q] = (step[q] + 1) & 3; fired++; }
    }
    // The pulse of an oscillator whose number is n: 1 at the start of its period, falling to 0 over `len` of it.
    float pulse(int n, bool over, float baseBeats, float len) const {
        double period = over ? baseBeats / n : baseBeats * n;
        double x = beats / period;
        float ph = float(x - std::floor(x));
        if (ph >= len) return 0;
        float y = 1 - ph / len;
        return y * y;
    }
};

struct Svf {
    float s1 = 0, s2 = 0;
    void clear() { s1 = s2 = 0; }
    // One sample. a1 = 1 / (1 + g (g + k)), a2 = g a1, a3 = g a2 with g = tan(pi fc / sr), k = 1 / Q.
    inline void run(float in, float a1, float a2, float a3, float& low, float& band) {
        float v3 = in - s2;
        float v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = clampf(2 * v1 - s1, -8.0f, 8.0f); s2 = clampf(2 * v2 - s2, -8.0f, 8.0f);
        low = v2; band = v1;
    }
};

// A sawtooth -1..1 at phase p (0..1) whose jump is rounded over two samples either side (the step response of a
// cubic B-spline, a "four-point polyBLEP"). dt = phase step (under 0.25), rdt = 1 / dt.
inline float saw(float p, float dt, float rdt) {
    float y = 2 * p - 1;
    if (p < dt + dt) {                                   // just after the jump: t = 0..2 samples
        float t = p * rdt;
        if (t < 1) { float t2 = t * t; y += 1 - (4.0f / 3.0f) * t + (2.0f / 3.0f) * t2 * t - 0.25f * t2 * t2; }
        else { float u = 2 - t; u *= u; y += u * u * (1.0f / 12.0f); }
    } else if (p > 1 - dt - dt) {                        // just before it: t = -2..0
        float t = (p - 1) * rdt;
        if (t > -1) { float t2 = t * t; y -= 1 + (4.0f / 3.0f) * t - (2.0f / 3.0f) * t2 * t - 0.25f * t2 * t2; }
        else { float u = t + 2; u *= u; y -= u * u * (1.0f / 12.0f); }
    }
    return y;
}

struct Voice {
    int index = 0, note = -1, ch = 0;
    float vel = 0, pitch = 60, target = 60, glideCoef = 1, level = 0, modLevel = 0;
    int stage = 0, modStage = 0;                  // 0 idle, 1 attack, 2 decay / sustain, 3 release
    bool down = false, releasing = false, held = false;
    unsigned stamp = 0, seenTrig = 0;
    // oscillators
    float ph[2] = {0, 0}, inc[2] = {0, 0}, rinc[2] = {1, 1};
    int k[NOSC] = {0}, div[NOSC] = {1, 1, 1, 1, 1, 1, 1, 1};
    float rn[NOSC], gNow[NOSC], gTo[NOSC], pl[NOSC], pr[NOSC];
    float shape[2] = {0, 0}, shapeGain[2] = {1, 1};
    uint32_t nz = 1; float nlp = 0, nzNow = 0, nzTo = 0, nzCoef = 1; bool nzHigh = false;
    // drive and formants
    float drive = 1, driveComp = 1;
    Svf f[2][2];                                   // [filter][channel]
    float g[2] = {0.1f, 0.1f}, gTo2[2] = {0.1f, 0.1f}, kq[2] = {1, 1}, flv[2] = {1, 0}, bpGain[2] = {1, 1};
    int ftype[2] = {0, 0};
    float ampNow = 0, ampTo = 0;
    int left = 0, age = 0;
    bool mono = true;
    float lfoPhase = 0, lfoVal = 0, lfoA = 0, lfoB = 0, driftPhase = 0;

    bool active() const { return stage != 0; }
    bool sounding() const { return stage != 0 || left > 0; }
    void kill() {
        stage = modStage = 0; level = modLevel = 0; note = -1; down = releasing = held = false;
        left = 0; ampNow = ampTo = 0; nlp = 0;
        for (auto& a : f) for (auto& b : a) b.clear();
        for (int i = 0; i < NOSC; i++) { gNow[i] = gTo[i] = 0; pl[i] = pr[i] = 1; rn[i] = 1; }
    }
    void off(bool pedal) {
        down = false;
        if (pedal) { held = true; return; }
        held = false;
        if (stage) { stage = 3; releasing = true; }
        if (modStage) modStage = 3;
    }
    void start(const Ctl& c, int nn, int channel, int velocity, unsigned seq, float from, bool tie) {
        bool was = active();
        note = nn; ch = channel; stamp = seq; down = true; held = false; releasing = false;
        target = float(nn);
        if (from >= 0 && c.glide > 0) {
            pitch = from;
            glideCoef = 1.0f - std::exp(-float(TICK) / (c.sr * 0.001f * c.glide * 0.33f));
        } else { pitch = target; glideCoef = 1; }
        if (tie) return;                                   // legato: the envelopes carry on, only the pitch moves
        vel = velocity / 127.0f;
        if (!was) {
            // free-running oscillators: every voice starts somewhere else in its cycle, the two manuals apart
            ph[0] = 0.5f + 0.5f * hashBi(seq * 2246822519u + uint32_t(nn));
            ph[1] = 0.5f + 0.5f * hashBi(seq * 3266489917u + uint32_t(nn) * 7u);
            for (int i = 0; i < NOSC; i++) k[i] = 0;
            age = 0; lfoPhase = 0; lfoA = lfoB = 0; driftPhase = 0.37f * index; level = 0; modLevel = 0; left = 0;
            nz = hash32(seq + 77u) | 1u; nlp = 0;
            for (auto& a : f) for (auto& b : a) b.clear();
            for (int i = 0; i < NOSC; i++) gNow[i] = gTo[i] = -1;        // the first tick sets both
        }
        seenTrig = c.trig;
        stage = 1; modStage = 1;
    }

    static float envStep(float& lv, int& st, const Env& e) {
        if (st == 1) { lv += e.atk * (1.3f - lv); if (lv >= 1) { lv = 1; st = 2; } }
        else if (st == 2) lv += e.dec * (e.sus - lv);
        else if (st == 3) { lv += e.rel * (0 - lv); if (lv < 1e-4f) { lv = 0; st = 0; } }
        return lv;
    }
    float lfoStep(const Lfo& l) {
        float p = lfoPhase + l.inc;
        bool wrap = p >= 1;
        if (wrap) p -= std::floor(p);
        lfoPhase = p;
        float y;
        switch (l.shape) {
        case 0: y = fastSin(p); break;
        case 1: y = p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; break;
        case 2: y = 1 - 2 * p; break;
        case 3: y = p < 0.5f ? 1.0f : -1.0f; break;
        case 4:
            if (wrap || age == 0) lfoA = hashBi(stamp * 31u + uint32_t(age) * 7u);
            y = lfoA; break;
        default:
            if (wrap || age == 0) { lfoA = age == 0 ? 0 : lfoB; lfoB = hashBi(stamp * 17u + uint32_t(age) * 3u); }
            { float t = p * p * (3 - 2 * p); y = lerp(lfoA, lfoB, t); }
        }
        float fade = l.fadeTicks > 0 ? std::min(1.0f, age / l.fadeTicks) : 1.0f;
        return lfoVal = y * fade;
    }

    // ---- once a tick (64 samples): envelopes, the LFO, pitch, dividers, levels and filter settings --------------
    void tick(const Ctl& c, const Controls& kc) {
        if (c.retrig && seenTrig != c.trig && down && stage) { stage = 1; modStage = 1; releasing = false; }
        seenTrig = c.trig;
        float ae = envStep(level, stage, c.amp);
        float me = envStep(modLevel, modStage, c.mod);
        float lf = lfoStep(c.lfo);
        age++;
        pitch += glideCoef * (target - pitch);
        float p = pitch + kc.bend * c.bendRange + c.fine + (c.vib + c.wheelVib * kc.wheel) * lf;
        driftPhase += 0.31f * TICK / c.sr;
        for (int m = 0; m < 2; m++) {
            float dr = c.drift * 0.07f * (fastSin(driftPhase + 0.61f * index + 0.4f * m) + 0.6f * fastSin(driftPhase * 2.7f + 0.23f * index + 0.7f * m));
            float hz = clampf(440.0f * std::exp2((p + c.semi[m] + dr - 69.0f) / 12.0f), 8.0f, 0.24f * c.sr);
            inc[m] = hz / c.sr; rinc[m] = 1.0f / inc[m];
            shape[m] = c.shape[m]; shapeGain[m] = 1.0f / (1.0f + 0.6f * c.shape[m]);
        }
        const bool first = gNow[0] < 0;
        mono = c.spread < 0.005f;
        static const float pans[NOSC] = {0.0f, -0.6f, 0.6f, -0.3f, 0.0f, 0.7f, -0.7f, 0.35f};
        for (int i = 0; i < NOSC; i++) {
            int d = std::min(24, std::max(1, c.div[i]));
            if (d != div[i]) { div[i] = d; k[i] %= d; rn[i] = 1.0f / d; }
            gTo[i] = c.mix[i] * 0.27f;
            if (first) gNow[i] = gTo[i];
            float a = (pans[i] * c.spread + 1) * 0.125f;                // an eighth of a turn at the centre
            pl[i] = 1.41421356f * fastSin(a + 0.25f); pr[i] = 1.41421356f * fastSin(a);
        }
        // noise: dark below 50 % (low-pass), bright above (what a low-pass leaves behind)
        nzHigh = c.ncolor > 0.5f;
        float nfc = nzHigh ? 200.0f * std::exp2((c.ncolor - 0.5f) * 11.0f) : 150.0f * std::exp2(c.ncolor * 14.0f);
        nzCoef = 1.0f - std::exp(-kTwoPi * std::min(nfc, 0.45f * c.sr) / c.sr);
        nzTo = c.noise * c.noise * 0.5f * (nzHigh ? 1.0f : std::min(5.0f, 1.0f / std::sqrt(std::max(nzCoef, 0.02f))));
        if (first) nzNow = nzTo;

        float velGain = 1 - c.velLevel + c.velLevel * vel * vel;
        float pressGain = 1 - c.pressLevel + c.pressLevel * kc.pressure;
        float tremGain = 1 - c.trem * (0.5f + 0.5f * lf);
        ampTo = ae * ae * velGain * pressGain * tremGain * (c.mono ? 2.0f : 1.0f);   // one voice alone: 6 dB up
        float oct = c.fkey * (p - 60.0f) / 12.0f + 4 * c.fenv * me + 3 * c.fvel * (vel - 0.5f) + 3 * c.fpress * kc.pressure + 2 * c.lformant * lf;
        for (int q = 0; q < 2; q++) {
            ftype[q] = c.ftype[q];
            if (!ftype[q]) continue;
            float fc = clampf(c.ffreq[q] * std::exp2(oct), 20.0f, 0.45f * c.sr);
            gTo2[q] = std::tan(kPi * fc / c.sr);
            kq[q] = std::max(0.05f, 2.0f - 1.95f * std::sqrt(sat(c.fres[q])));          // Q from 0.5 up to 20
            bpGain[q] = std::min(1.0f, kq[q] + 0.35f);
            flv[q] = c.flevel[q] * 1.5f;
            if (first) g[q] = gTo2[q];
        }
        drive = 1 + 6 * c.drive * c.drive; driveComp = 1.0f / (1 + 1.6f * c.drive * c.drive);
    }

    void render(const Ctl& c, const Controls& kc, float* L, float* R, int nframes) {
        int done = 0;
        while (done < nframes) {
            if (left == 0) {
                ampNow = ampTo; g[0] = gTo2[0]; g[1] = gTo2[1]; nzNow = nzTo;
                for (int i = 0; i < NOSC; i++) gNow[i] = gTo[i];
                tick(c, kc);
                if (!active() && ampNow <= 0 && ampTo <= 0) return;
                left = TICK;
            }
            int m = std::min(nframes - done, left);
            const float inv = 1.0f / TICK;
            float t = float(TICK - left) * inv;
            const bool both = !mono, f1 = ftype[0] != 0, f2 = ftype[1] != 0, driven = drive > 1.001f;
            const bool noisy = nzNow > 0 || nzTo > 0;
            bool on[NOSC];
            for (int i = 0; i < NOSC; i++) on[i] = gNow[i] > 0 || gTo[i] > 0;
            for (int i = 0; i < m; i++, t += inv) {
                float l = 0, r = 0;
                for (int mn = 0; mn < 2; mn++) {
                    const int o = mn * 4;
                    float p = ph[mn] + inc[mn];
                    if (p >= 1) {
                        p -= 1;
                        for (int j = 1; j < 4; j++) if (++k[o + j] >= div[o + j]) k[o + j] = 0;
                    }
                    ph[mn] = p;
                    const float sh = shape[mn], sg = shapeGain[mn];
                    for (int j = 0; j < 4; j++) {
                        if (!on[o + j]) continue;
                        float sp = p, dt = inc[mn], rdt = rinc[mn];
                        if (j) { const float q = rn[o + j]; sp = (k[o + j] + p) * q; dt *= q; rdt *= div[o + j]; }
                        float y = saw(sp, dt, rdt);
                        if (sh > 0) { float s2 = sp + 0.5f; if (s2 >= 1) s2 -= 1; y -= sh * saw(s2, dt, rdt); }
                        y *= sg * lerp(gNow[o + j], gTo[o + j], t);
                        l += y * pl[o + j]; if (both) r += y * pr[o + j];
                    }
                }
                if (noisy) {
                    nz = nz * 1664525u + 1013904223u;
                    float w = float(int32_t(nz)) * (1.0f / 2147483648.0f);
                    nlp += nzCoef * (w - nlp);
                    float y = (nzHigh ? w - nlp : nlp) * lerp(nzNow, nzTo, t);
                    l += y; if (both) r += y;
                }
                l += 1e-18f; r += 1e-18f;
                if (driven) {      // a little lopsided, like a valve: even harmonics
                    l = (softClip(l * drive + 0.12f) - 0.1197f) * driveComp;
                    if (both) r = (softClip(r * drive + 0.12f) - 0.1197f) * driveComp;
                }
                if (f1 || f2) {
                    float ol = 0, orr = 0;
                    for (int q = 0; q < 2; q++) {
                        if (!ftype[q]) continue;
                        const float gg = lerp(g[q], gTo2[q], t), kk = kq[q];
                        const float a1 = 1.0f / (1.0f + gg * (gg + kk)), a2 = gg * a1, a3 = gg * a2;
                        float lo, bd;
                        f[q][0].run(l, a1, a2, a3, lo, bd);
                        ol += (ftype[q] == 1 ? lo : bd * bpGain[q]) * flv[q];
                        if (both) {
                            f[q][1].run(r, a1, a2, a3, lo, bd);
                            orr += (ftype[q] == 1 ? lo : bd * bpGain[q]) * flv[q];
                        }
                    }
                    l = softClip(ol); r = softClip(orr);
                }
                if (!both) r = l;
                float am = lerp(ampNow, ampTo, t);
                L[done + i] += l * am; R[done + i] += r * am;
            }
            left -= m; done += m;
        }
    }
};

// Chorus, tempo delay, reverb, drive and two shelves on the sum of the voices (the family's shared block).
struct Fx {
    static constexpr int kCh = 8192, kDl = 1 << 18, kRv = 16384;
    std::vector<float> ch[2], dl[2], rv[8], ap[4];
    int chW = 0, dlW = 0, rvW = 0, apW = 0;
    float chPh = 0, dlLp[2] = {0, 0}, rvLp[8] = {0}, rvPh = 0, lowS[2] = {0, 0}, highS[2] = {0, 0}, dlTime = 0, dc[2] = {0, 0};
    float sr = 44100;
    Fx() {
        for (auto& b : ch) b.assign(kCh, 0.0f);
        for (auto& b : dl) b.assign(kDl, 0.0f);
        for (auto& b : rv) b.assign(kRv, 0.0f);
        for (auto& b : ap) b.assign(2048, 0.0f);
    }
    void clear() {
        for (auto& b : ch) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : dl) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : rv) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : ap) std::fill(b.begin(), b.end(), 0.0f);
        dlLp[0] = dlLp[1] = lowS[0] = lowS[1] = highS[0] = highS[1] = dc[0] = dc[1] = 0;
        for (float& v : rvLp) v = 0;
        dlTime = 0;
    }
    static float tap(const std::vector<float>& b, int w, float d, int mask) {
        int i = int(d);
        float f = d - i;
        float a = b[(w - i) & mask], c = b[(w - i - 1) & mask];
        return a + f * (c - a);
    }
    struct Set {
        float drive, chorus, chRate, chDepth, width, dMix, dSamples, dFb, dTone, rMix, rSize, rDamp, rMod, low, high, volume;
    };
    void process(float* L, float* R, int n, const Set& s) {
        const float k = sr / 44100.0f;
        static const float len[8] = {1423, 1637, 1877, 2141, 2399, 2687, 2957, 3251};
        static const float apLen[4] = {347, 113, 397, 131};
        float scale = (0.45f + 0.75f * s.rSize) * k;
        float t60 = 0.5f * std::pow(24.0f, s.rSize);
        float fb[8];
        for (int i = 0; i < 8; i++) fb[i] = std::pow(10.0f, -3.0f * len[i] * scale / (sr * t60));
        float damp = 0.08f + 0.8f * (1 - s.rDamp) * (1 - s.rDamp);
        damp = 1.0f - std::exp(-damp * 3.0f * 44100.0f / sr);
        float dCoef = 1.0f - std::exp(-kTwoPi * (300.0f * std::pow(40.0f, s.dTone)) / sr);
        float lowC = 1.0f - std::exp(-kTwoPi * 180.0f / sr), highC = 1.0f - std::exp(-kTwoPi * 4200.0f / sr);
        float dcC = 1.0f - std::exp(-kTwoPi * 12.0f / sr);
        float drv = 1.0f + 5.0f * s.drive * s.drive, comp = 1.0f / (1.0f + 1.6f * s.drive * s.drive);
        if (dlTime <= 0) dlTime = s.dSamples;
        for (int i = 0; i < n; i++) {
            float l = L[i], r = R[i];
            dc[0] += dcC * (l - dc[0]); dc[1] += dcC * (r - dc[1]);       // the drive can leave a little DC: block it
            l -= dc[0]; r -= dc[1];
            float mid = 0.5f * (l + r), side = 0.5f * (l - r) * s.width;
            l = mid + side; r = mid - side;
            if (s.drive > 0) { l = softClip(l * drv) * comp; r = softClip(r * drv) * comp; }
            lowS[0] += lowC * (l - lowS[0]); lowS[1] += lowC * (r - lowS[1]);
            highS[0] += highC * (l - highS[0]); highS[1] += highC * (r - highS[1]);
            l += s.low * lowS[0] + s.high * (l - highS[0]);
            r += s.low * lowS[1] + s.high * (r - highS[1]);
            ch[0][chW] = l; ch[1][chW] = r;
            if (s.chorus > 0) {
                chPh += s.chRate / sr;
                if (chPh > 1) chPh -= 1;
                float base = 0.012f * sr, dep = 0.0045f * sr * s.chDepth;
                float a = tap(ch[0], chW, base + dep * fastSin(chPh), kCh - 1);
                float b = tap(ch[1], chW, base + dep * fastSin(chPh + 0.333f), kCh - 1);
                float c = tap(ch[0], chW, 1.6f * base + dep * fastSin(chPh + 0.666f), kCh - 1);
                float d = tap(ch[1], chW, 1.6f * base + dep * fastSin(chPh + 0.5f), kCh - 1);
                l = l * (1 - 0.3f * s.chorus) + s.chorus * 0.55f * (a + 0.6f * d);
                r = r * (1 - 0.3f * s.chorus) + s.chorus * 0.55f * (b + 0.6f * c);
            }
            chW = (chW + 1) & (kCh - 1);
            dlTime += (s.dSamples - dlTime) * 0.0005f;
            float dL = tap(dl[0], dlW, dlTime, kDl - 1), dR = tap(dl[1], dlW, dlTime, kDl - 1);
            dlLp[0] += dCoef * (dL - dlLp[0]); dlLp[1] += dCoef * (dR - dlLp[1]);
            dl[0][dlW] = (l + r) * 0.5f * (s.dMix > 0 ? 1.0f : 0.0f) + s.dFb * dlLp[1] + 1e-20f;
            dl[1][dlW] = s.dFb * dlLp[0] + 1e-20f;
            dlW = (dlW + 1) & (kDl - 1);
            l += s.dMix * dlLp[0]; r += s.dMix * dlLp[1];
            {
                float in[2] = {l, r};
                for (int q = 0; q < 4; q++) {
                    float d = apLen[q] * k;
                    float o = tap(ap[q], apW, d, 2047);
                    float v = in[q & 1] - 0.6f * o;
                    ap[q][apW] = v + 1e-20f;
                    in[q & 1] = o + 0.6f * v;
                }
                rvPh += 0.31f / sr;
                if (rvPh > 1) rvPh -= 1;
                float o[8];
                for (int q = 0; q < 8; q++) {
                    float d = len[q] * scale + s.rMod * 9.0f * k * (1.0f + fastSin(rvPh + q * 0.125f));
                    float v = tap(rv[q], rvW, d, kRv - 1);
                    rvLp[q] += damp * (v - rvLp[q]);
                    o[q] = rvLp[q];
                }
                float wl = 0.5f * (o[0] - o[2] + o[4] - o[6]), wr = 0.5f * (o[1] - o[3] + o[5] - o[7]);
                for (int step = 1; step < 8; step <<= 1)
                    for (int a = 0; a < 8; a += step << 1)
                        for (int b = a; b < a + step; b++) {
                            float u = o[b], v = o[b + step];
                            o[b] = u + v; o[b + step] = u - v;
                        }
                for (int q = 0; q < 8; q++) rv[q][rvW] = in[q & 1] * 0.5f + o[q] * 0.35355339f * fb[q] + 1e-20f;
                l += s.rMix * wl; r += s.rMix * wr;
            }
            apW = (apW + 1) & 2047;
            rvW = (rvW + 1) & (kRv - 1);
            L[i] = softClip(l * s.volume);
            R[i] = softClip(r * s.volume);
        }
    }
};
} // namespace ut
