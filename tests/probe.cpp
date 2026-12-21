// Undertonez engine probe: runs the real plugin class with no host.   build/probe [--wav]
// Checks the pitch of the master and of its dividers (exactly pitch / n), how far the rounded sawtooths stay on their
// harmonics, the rhythm clock (free-running and following the song position), Pulse, every factory program (finite,
// bounded, audible, balanced left/right, ends after release), the live display's limits, played-again notes, a
// random-parameter stress run at three sample rates and block sizes from 1 to 512, and prints how fast it runs.
// Writes build/levels.txt for tools/bank.py --level.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Undertonez.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using E = mpc::MidiEvent;
using Clock = std::chrono::steady_clock;

static void check(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); }
}
static Undertonez* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 44100, spent = 0, bpm = 120, ppq = 0;
static bool playing = false;
static long rendered = 0;
static std::vector<float> tape;      // interleaved, when recording
static bool record = false;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n;
    c.midi = events.begin(); c.numMidiEvents = int(events.size());
    c.sampleRate = rate;
    c.transport.valid = true; c.transport.tempoValid = true; c.transport.bpm = bpm;
    c.transport.playing = playing; c.transport.ppqValid = playing; c.transport.ppqPos = ppq;
    auto start = Clock::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Clock::now() - start).count();
    rendered += n;
    if (playing) ppq += n * bpm / (60.0 * rate);
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 1.0f && std::fabs(R[j]) <= 1.0f, "bounded");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void fresh(int program) {
    delete plugin;
    plugin = new Undertonez();
    plugin->prepare(rate, 512);
    plugin->setProgram(program);
    plugin->reset();
    playing = false; ppq = 0;
}
static void setp(int id, float v) { plugin->set(id, v); }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb");
    check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2);
    u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
static int programCalled(const char* name) {
    for (int i = 0; i < plugin->numPrograms(); i++)
        if (!std::strcmp(plugin->programName(i), name)) return i;
    check(false, name);
    return 0;
}
// One oscillator and nothing else: osc 0 = A master, 1-3 = A subs. No filters, effects, drift or movement.
static void bare(int osc, int divider) {
    fresh(programCalled("Bare Dividers"));
    setp(koctave, 0); setp(kvolume, -6); setp(kvellevel, 0); setp(kwheelvib, 0); setp(kvib, 0);
    setp(kalevel, 100); setp(kaatk, 1); setp(kasus, 100);
    for (int j = 0; j < 4; j++) setp(kamaster + j, j == osc ? 100.0f : 0.0f);
    if (osc > 0) setp(kadiv1 + osc - 1, float(divider));
}
static double rmsOf(int frames) {
    double e = 0; int n = 0;
    for (int s = 0; s < frames; s += 64) { block(64); for (int i = 0; i < 64; i++, n++) e += L[i] * L[i] + R[i] * R[i]; }
    return 10 * std::log10(e / (2.0 * n) + 1e-30);
}
static double measureHz(double seconds) {
    double first = -1, last = -1; int n = 0; float prev = 0; long pos = 0;
    for (int s = 0; s < int(seconds * rate); s += 128) {
        block(128);
        for (int i = 0; i < 128; i++, pos++) {
            if (prev <= 0 && L[i] > 0 && L[i] - prev < 0.5f) {       // the slow rise through zero, not the jump
                double t = pos - 1 + (0 - prev) / double(L[i] - prev);
                if (first < 0) first = t; else { last = t; n++; }
            }
            prev = L[i];
        }
    }
    return n ? n * rate / (last - first) : 0;
}

static void pitch() {
    bare(0, 1);
    block(128, {E::noteOn(0, 69, 100)});
    for (int i = 0; i < 40; i++) block(128);
    double hz = measureHz(2);
    std::printf("pitch: A4, the master plays at %.3f Hz\n", hz);
    check(std::fabs(hz - 440) < 0.3, "A4 = 440 Hz");
    for (int n : {2, 3, 5, 7, 16, 24}) {
        bare(1 + n % 3, n);
        block(128, {E::noteOn(0, 81, 100)});            // A5 = 880 Hz
        for (int i = 0; i < 40; i++) block(128);
        double sub = measureHz(3);
        std::printf("pitch: A5 divided by %2d plays at %8.3f Hz (%.3f expected)\n", n, sub, 880.0 / n);
        check(std::fabs(sub - 880.0 / n) < 0.0006 * 880.0 / n + 0.02, "a divider plays pitch / n");
    }
}

// Power that is not on a harmonic of the tone, against the power that is (Blackman-Harris window, DFT at chosen bins).
static double offHarmonic(int note, int osc, int divider, float shape) {
    bare(osc, divider);
    setp(kashape, shape);
    block(128, {E::noteOn(0, note, 100)});
    for (int i = 0; i < 80; i++) block(128);
    const int N = 16384;
    std::vector<double> x(N);
    for (int s = 0; s < N; s += 128) { block(128); for (int i = 0; i < 128; i++) { double a = 2 * 3.14159265358979323846 * (s + i) / N; x[s + i] = L[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a)); } }
    double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0) / divider, on = 0, off = 0;
    for (int b = 8; b < N / 2; b += 1) {
        double hz = b * rate / N, nearest = std::round(hz / f0) * f0;
        bool harmonic = std::fabs(hz - nearest) < 8 * rate / N;
        if (!harmonic && (b % 3)) continue;             // a third of the bins between harmonics is enough
        double re = 0, im = 0, w = 2 * 3.14159265358979323846 * b / N;
        for (int i = 0; i < N; i++) { re += x[i] * std::cos(w * i); im -= x[i] * std::sin(w * i); }
        (harmonic ? on : off) += (re * re + im * im) * (harmonic ? 1 : 3);
    }
    return 10 * std::log10(off / on + 1e-30);
}
static void aliasing() {
    struct Case { int note, osc, div; float shape; double limit; };
    for (const Case& c : {Case{60, 0, 1, 0, -44}, Case{84, 0, 1, 0, -38}, Case{96, 0, 1, 0, -33}, Case{96, 1, 3, 0, -40},
                          Case{96, 2, 8, 100, -46}}) {
        double d = offHarmonic(c.note, c.osc, c.div, c.shape);
        std::printf("aliasing: note %d / %d, shape %.0f %%: off-harmonic power %.1f dB\n", c.note, c.div, c.shape, d);
        check(d < c.limit, "the rounded sawtooth stays on its harmonics");
    }
}

static int stepShown(int q) { return int(plugin->get(kstep1 + q) * 4 + 0.5f); }
static void rhythm() {
    // free-running at 120 BPM: rhythm 1 = every 2 sixteenths (4 steps a second) drives sequence 1
    fresh(programCalled("Bare Dividers"));
    setp(kr1div, 2); setp(kr1to, 1); setp(kclock, 1); setp(ks1dst, 2); setp(krun, 1);
    setp(ks1a, 0); setp(ks1b, 12); setp(ks1c, 0); setp(ks1d, 12);
    for (int s = 0; s < int(2.2 * rate); s += 128) block(128);      // the display's quiet time after a load
    block(128, {E::noteOn(0, 57, 100)});
    int changes = 0, prev = stepShown(0);
    check(stepShown(1) == 0, "a sequence nothing steps shows no light");
    for (int s = 0; s < int(4 * rate); s += 128) { block(128); int now = stepShown(0); changes += now != prev; prev = now; }
    std::printf("rhythm: free-running, sequence 1 moved %d times in 4 s (16 expected)\n", changes);
    check(changes >= 15 && changes <= 17, "a rhythm steps its sequence in time");
    // the step is heard: an octave up on steps 2 and 4
    bare(0, 1);
    setp(kr1div, 4); setp(kr1to, 1); setp(kclock, 1); setp(ks1dst, 2); setp(ks1b, 12); setp(krun, 1);
    block(64, {E::noteOn(0, 57, 100)});
    for (int i = 0; i < 20; i++) block(64);
    double a = measureHz(0.3);                                       // step 1: 0 - 0.5 s
    for (int s = 0; s < int(0.22 * rate); s += 64) block(64);
    double b = measureHz(0.3);                                       // step 2: 0.5 - 1 s
    std::printf("rhythm: step 1 plays %.1f Hz, step 2 (+12) plays %.1f Hz\n", a, b);
    check(std::fabs(a - 220) < 1 && std::fabs(b - 440) < 2, "a sequence step moves the pitch");
    // following the MPC: 3.1 quarter notes in, rhythm /2 sixteenths has stepped 6 times -> step 3
    fresh(programCalled("Bare Dividers"));
    setp(kr1div, 2); setp(kr1to, 1); setp(kclock, 1);
    for (int s = 0; s < int(2.2 * rate); s += 128) block(128);
    playing = true; ppq = 0;
    while (ppq < 3.1) block(64);
    int want = 0;
    for (int i = 0; i < 40; i++) {                       // the display follows within a twelfth of a second
        block(64);
        want = (int(std::floor(ppq * 4 / 2)) & 3) + 1;
        if (stepShown(0) == want) break;
    }
    std::printf("rhythm: following the song position, at %.2f quarter notes sequence 1 shows step %d (%d expected)\n", ppq, stepShown(0), want);
    check(stepShown(0) == want, "the clock follows the song position");
}

static void pulse() {
    // only the undertone /2, Pulse 100 % Under at 1/4: it beats once every 2 quarter notes (1 s), for half of that
    bare(1, 2);
    setp(kpulse, 100); setp(kprate, 2); setp(kpmode, 0); setp(kplen, 50); setp(krun, 1);
    block(64, {E::noteOn(0, 69, 100)});
    double loud = rmsOf(int(0.1 * rate));
    rmsOf(int(0.5 * rate));
    double quiet = rmsOf(int(0.3 * rate));
    rmsOf(int(0.1 * rate));
    double again = rmsOf(int(0.1 * rate));
    std::printf("pulse: the undertone /2 beats: %.1f dB at the start, %.1f dB between beats, %.1f dB on the next beat\n", loud, quiet, again);
    check(loud > -30 && quiet < loud - 40 && std::fabs(again - loud) < 3, "Pulse beats an undertone at its own division");
}

static void programs(bool wavs) {
    FILE* levels = std::fopen("build/levels.txt", "w");
    check(levels, "build/levels.txt");
    int count = plugin->numPrograms();
    for (int index = 0; index < count; index++) {
        fresh(index);
        std::string name = plugin->programName(index);
        bool mono = plugin->get(kvoices) < 1.5f;
        double eL = 0, eR = 0, tail = 0; float peak = 0;
        const int hold = int(3.0 * rate), total = int(5.0 * rate);
        record = wavs; tape.clear();
        for (int s = 0; s < total; s += 128) {
            if (s == 0 && mono) block(128, {E::noteOn(0, 36, 100)});
            else if (s == 0) block(128, {E::noteOn(0, 48, 100), E::noteOn(0, 55, 100), E::noteOn(0, 60, 100), E::noteOn(0, 64, 100)});
            else if (mono && s / 128 == hold / 256) block(128, {E::noteOn(0, 41, 100), E::noteOff(0, 36)});
            else if (s / 128 == hold / 128) block(128, {E::noteOff(0, 41), E::noteOff(0, 36), E::noteOff(0, 48), E::noteOff(0, 55), E::noteOff(0, 60), E::noteOff(0, 64)});
            else block(128);
            if (s < hold)
                for (int i = 0; i < 128; i++) {
                    eL += L[i] * L[i]; eR += R[i] * R[i];
                    peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
                }
        }
        if (wavs) { wav(("build/demo/" + name + ".wav").c_str()); }
        record = false;
        for (int s = 0; s < int(40 * rate); s += 512) block(512);
        for (int i = 0; i < 512; i++) tail = std::max(tail, double(std::fabs(L[i]) + std::fabs(R[i])));
        double rms = 10 * std::log10((eL + eR) / (2.0 * hold) + 1e-20), bal = 10 * std::log10((eL + 1e-20) / (eR + 1e-20));
        std::printf("%-18s RMS %6.1f dB  peak %5.2f  L-R %+4.1f dB  rest %.1e\n", name.c_str(), rms, peak, bal, tail);
        std::fprintf(levels, "LEVEL\t%s\t%.2f\t%.3f\t%.2f\n", name.c_str(), rms, peak, bal);
        check(rms > -45, "audible");
        check(peak < 0.98f, "under full scale");
        check(std::fabs(bal) < 3.0, "balanced left and right");
        check(tail < 2e-3, "silent 40 s after release");
    }
    std::fclose(levels);
}

static void display() {
    fresh(programCalled("Three On Four"));
    float last[Count];
    auto snap = [&] { for (int j = kSound; j < Count; j++) last[j] = plugin->get(j); };
    auto changed = [&] { int n = 0; for (int j = kSound; j < Count; j++) n += plugin->get(j) != last[j]; return n; };
    snap();
    block(128, {E::noteOn(0, 60, 100), E::noteOn(0, 67, 100)});
    for (int s = 0; s < int(1.9 * rate); s += 128) block(128);
    check(changed() == 0, "display quiet for 2 s after a load");
    int most = 0, total = 0;
    for (int s = 0; s < int(4 * rate); s += 128) {
        snap(); block(128); int n = changed(); most = std::max(most, n); total += n;
        for (int j = klamp1; j < klamp1 + kLamps; j++) {
            float f = plugin->get(j) * 15;
            check(std::fabs(f - std::round(f)) < 1e-3f, "lamp values sit on film-strip frames");
        }
    }
    std::printf("display: %d reports in 4 s of playing, at most %d in a block\n", total, most);
    check(total > 20, "display moves while notes play");
    check(most <= 4 && total <= 4 * 50, "display stays inside its budget");
    block(128, {E::noteOff(0, 60), E::noteOff(0, 67)});
    for (int s = 0; s < int(30 * rate); s += 512) block(512);
    for (int b = 0; b < kLamps; b++) check(plugin->get(klamp1 + b) == 0.0f, "lamps are dark in silence");
}

static void stress() {
    uint32_t r = 22222;
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); };
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr;
        fresh(0);
        int held[8] = {0};
        for (long s = 0; s < long(12 * sr);) {
            int n = 1 + int(rnd() * rnd() * 511);
            for (int k = 0; k < 6; k++) {
                int j = int(rnd() * kSound);
                const auto& d = plugin->param(j);
                setp(j, d.min + rnd() * (d.max - d.min));
            }
            if (rnd() < 0.02f) plugin->setProgram(int(rnd() * plugin->numPrograms()));
            if (rnd() < 0.004f) plugin->reset();
            if (rnd() < 0.01f) { playing = !playing; ppq = rnd() * 64; }
            if (rnd() < 0.01f) bpm = 30 + rnd() * 300;
            int slot = int(rnd() * 8), note = 12 + int(rnd() * 108);
            if (rnd() < 0.5f) {
                if (held[slot]) block(n, {E::noteOff(0, held[slot])});
                else block(n, {E::noteOn(0, note, 1 + int(rnd() * 126), int(rnd() * n)), E::cc(0, 1, int(rnd() * 127)), E::cc(0, 64, rnd() < 0.3f ? 127 : 0)});
                held[slot] = held[slot] ? 0 : note;
            } else block(n);
            s += n;
        }
    }
    rate = 44100; bpm = 120; playing = false;
    std::printf("stress: random parameters, programs, resets, tempo, transport and notes at 44.1 / 48 / 96 kHz passed\n");
}

static void retrigger() {
    fresh(0);
    float worst = 0, prev = 0, peak = 0;
    for (int hit = 0; hit < 12; hit++) {
        block(128, {E::noteOn(0, 57, 120)});
        for (int k = 0; k < 20; k++) {
            if (k) block(128);
            for (int i = 0; i < 128; i++) { worst = std::max(worst, std::fabs(L[i] - prev)); peak = std::max(peak, std::fabs(L[i])); prev = L[i]; }
        }
    }
    std::printf("played again: largest step %.4f against a peak of %.3f\n", worst, peak);
    check(worst < 0.5f * peak + 0.02f, "notes played again do not pop");
}

static void speed() {
    struct Case { const char* what; int voices; bool all; };
    for (const Case& c : {Case{"4 voices, the first program", 3, false}, Case{"6 voices, all 8 oscillators as squares, noise, both formants, pulse", 4, true}}) {
        fresh(0);
        setp(kvoices, float(c.voices)); setp(kasus, 100);
        if (c.all) {
            for (int j = 0; j < 4; j++) { setp(kamaster + j, 100); setp(kbmaster + j, 100); }
            setp(kashape, 100); setp(kbshape, 100); setp(knoise, 50); setp(kf1type, 1); setp(kf2type, 2); setp(kpulse, 50);
            setp(kspread, 100); setp(ktdrive, 50);
        }
        block(128);
        std::vector<E> on;
        for (int i = 0; i < 6; i++) on.push_back(E::noteOn(0, 36 + 5 * i, 100));
        mpc::ProcessContext cx;
        cx.outputs = out; cx.numOutputs = 2; cx.numFrames = 128; cx.midi = on.data(); cx.numMidiEvents = 6; cx.sampleRate = rate;
        plugin->process(cx);
        spent = 0; rendered = 0;
        for (int s = 0; s < int(8 * rate); s += 128) block(128);
        std::printf("speed: %s: %.2f %% of one core of this computer (%.0f x real time)\n", c.what,
                    100 * spent / (rendered / rate), rendered / rate / spent);
    }
}

int main(int argc, char** argv) {
    bool wavs = argc > 1 && !std::strcmp(argv[1], "--wav");
    plugin = new Undertonez();
    pitch();
    aliasing();
    rhythm();
    pulse();
    programs(wavs);
    display();
    retrigger();
    stress();
    speed();
    std::printf("probe: all checks passed\n");
    return 0;
}
