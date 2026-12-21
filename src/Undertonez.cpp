// GreasyCratez Undertonez: a subharmonic synthesizer.
//
// Signal flow:
//   MIDI -> up to six voices. Each voice has two MANUALS, A and B (B can be tuned an interval away from A).
//   A manual is a sawtooth master at the pitch of the key and three dividers that play its undertones: the master's
//   pitch divided by 1-24, locked to the master cycle for cycle (src/ut_engine.h). Shape turns the sawtooths into
//   squares. The eight oscillators + noise are mixed and panned by Spread
//   -> tube drive -> two formant filters side by side (low-pass or band-pass, each with its own level)
//   -> loudness envelope (velocity, pressure swell, tremolo)
//   -> sum of the voices -> width -> drive -> low / high shelves -> chorus -> ping-pong delay (in time with the MPC)
//      -> reverb -> volume -> soft clip -> out.
//   RHYTHM: four dividers of the tempo clock (every 1-16 clock steps) each step sequence 1, sequence 2, both or
//   neither. A sequence has four steps; its value is added to the pitch of a manual (semitones) or to its dividers
//   (undertone steps), and can retrigger the envelopes of held notes. With the MPC playing the clock follows the song
//   position; stopped, it runs by itself at the MPC's tempo.
//   PULSE: every oscillator beats at its own division of the tempo: the undertone /n once every n pulse periods
//   (Under) or n times a period (Over), so a held chord of undertones is also a polyrhythm.
//
// Parameters (the list, order and ids live in tools/panel.py, which writes src/ut_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one), then MIXTUR (the dividers, the
//   manuals' levels, pitch), MIXER, FORMANT, ENV, RHYTHM, PULSE, FX, PLAY.
//   The last 10 are display parameters (Lamp 1-8: how loud each oscillator is; Step 1-2: where each sequence is).
//   They are worked out once a block on the audio thread and reported about 12 times a second, at most four a time
//   and only when a picture would change, never in the two seconds after a load. Nothing in the sound reads them.
#include "ut_engine.h"
#include "ut_bank.h"
#include "gc_preset_report.h"

using namespace ut;

class Undertonez : public mpc::Plugin {
    Ctl ctl;
    Fx fx;
    Rhythm rhythm;
    Voice voice[MAXV];
    Controls ctrl[16]{};
    std::atomic<bool> clear{true};
    float sr = 44100, lastPitch = -1, volume = 0;
    unsigned sequence = 0;
    int stack[16]{}, stackCh[16]{}, stackN = 0;       // held notes, for Mono and Legato
    int keysDown = 0;
    // what the rhythm needs from the parameters, read once a block
    struct Seq {
        int rdiv[4], route[4], value[2][4], target[2], baseDiv[NOSC];
        float unit, level[NOSC], semi[2], pulse, pulseBase, pulseLen; bool over, keys; float bpm;
    } seq{};
    // live display
    static constexpr int kPerTick = 4, kLampFrames = 16, kShow = kLamps + 2;
    int shown[kShow], liveClock = 0, liveQuiet = 0, liveNext = 0;
    float lampLevel[kLamps]{};

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Undertonez";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('U', 'n', 'd', 'z');
        i.version = 1000; // 0.1.0
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }

    void bank() {
        Patch seedPatch{};
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = false;
            addParam(d);
            seedPatch[j] = d.def;
        }
        for (const auto& program : factoryBank) {
            Patch p = seedPatch;
            for (int j = 0; j < program.count; j++) p[program.values[j].id] = program.values[j].value;
            addProgram(program.name, std::vector<float>(p.begin(), p.end()));
        }
    }

    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }

    // ---- parameters -> engine settings, once a block ------------------------------------------------------
    void derive(const Patch& p, const mpc::ProcessContext& ctx) {
        Ctl& c = ctl;
        c.sr = sr;
        float bpm = float(ctx.transport.bpm);
        if (!ctx.transport.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        seq.bpm = bpm;
        // the manuals
        const float la = p[kalevel] * 0.01f, lb = p[kblevel] * 0.01f;
        seq.baseDiv[0] = seq.baseDiv[4] = 1;
        for (int j = 0; j < 3; j++) { seq.baseDiv[1 + j] = whole(p[kadiv1 + j]); seq.baseDiv[5 + j] = whole(p[kbdiv1 + j]); }
        for (int j = 0; j < 4; j++) {
            float a = p[kamaster + j] * 0.01f, b = p[kbmaster + j] * 0.01f;
            seq.level[j] = la * a * a; seq.level[4 + j] = lb * b * b;
        }
        float oct = 12.0f * whole(p[koctave]);
        seq.semi[0] = oct;
        seq.semi[1] = oct + whole(p[kbinterval]) + p[kdetune] * 0.005f;        // Detune 100 % = half a semitone
        c.shape[0] = p[kashape] * 0.01f; c.shape[1] = p[kbshape] * 0.01f;
        c.noise = p[knoise] * 0.01f; c.ncolor = p[kncolor] * 0.01f;
        c.spread = p[kspread] * 0.01f; c.drift = p[kdrift] * 0.01f; c.drive = p[ktdrive] * 0.01f;
        for (int q = 0; q < 2; q++) {
            int o = q * (kf2freq - kf1freq);
            c.ftype[q] = pick(p[kf1type + o], 3); c.ffreq[q] = p[kf1freq + o];
            c.fres[q] = p[kf1res + o] * 0.01f; c.flevel[q] = p[kf1level + o] * 0.01f;
        }
        c.fenv = p[kfenv] * 0.01f; c.fkey = p[kfkey] * 0.01f; c.fvel = p[kfvel] * 0.01f; c.fpress = p[kfpress] * 0.01f;
        c.amp = {envCoef(p[kaatk], sr), envCoef(p[kadec], sr), p[kasus] * 0.01f, envCoef(p[karel], sr)};
        c.mod = {envCoef(p[kmatk], sr), envCoef(p[kmdec], sr), p[kmsus] * 0.01f, envCoef(p[kmrel], sr)};
        static const float beats[] = {0, 32, 16, 8, 4, 2, 1, 0.5f, 0.25f};
        int sync = pick(p[klsync], 9);
        float hz = sync > 0 ? bpm / (60.0f * beats[sync]) : p[klrate];
        c.lfo = {hz * TICK / sr, pick(p[klshape], 6), p[klfade] * 0.001f * sr / TICK};
        c.vib = p[kvib] * 0.01f; c.lformant = p[klformant] * 0.01f; c.trem = p[ktrem] * 0.01f;
        c.wheelVib = p[kwheelvib] * 0.01f;
        static const int limits[] = {1, 1, 2, 4, 6};
        int mode = pick(p[kvoices], 5);
        c.limit = limits[mode]; c.mono = mode < 2; c.legato = mode == 1;
        c.glide = p[kglide]; c.bendRange = p[kbend]; c.fine = p[ktune] * 0.01f;
        c.velLevel = p[kvellevel] * 0.01f; c.pressLevel = p[kpresslevel] * 0.01f;
        // rhythm
        for (int i = 0; i < 4; i++) {
            seq.rdiv[i] = std::min(16, std::max(1, whole(p[kr1div + i])));
            seq.route[i] = pick(p[kr1to + i], 4);
            seq.value[0][i] = whole(p[ks1a + i]); seq.value[1][i] = whole(p[ks2a + i]);
        }
        seq.target[0] = pick(p[ks1dst], 7); seq.target[1] = pick(p[ks2dst], 7);
        c.retrig = p[kstrig] >= 0.5f;
        static const float units[] = {8, 4, 2, 1};
        seq.unit = units[pick(p[kclock], 4)];
        seq.keys = p[krun] >= 0.5f;
        static const float bases[] = {0.25f, 0.5f, 1, 2, 4, 8};
        seq.pulse = p[kpulse] * 0.01f; seq.pulseBase = bases[pick(p[kprate], 6)];
        seq.over = p[kpmode] >= 0.5f; seq.pulseLen = p[kplen] * 0.01f;
    }
    // The clock moves on n frames; the sequences and the pulses then say what the voices play.
    void rhythmStep(int n) {
        rhythm.advance(n, sr, seq.bpm, seq.unit, seq.rdiv, seq.route);
        Ctl& c = ctl;
        c.trig = rhythm.fired;
        int add[2] = {0, 0}; float semi[2] = {seq.semi[0], seq.semi[1]};
        for (int q = 0; q < 2; q++) {
            bool routed = false;
            for (int i = 0; i < 4; i++) routed = routed || (seq.route[i] & (1 << q));
            if (!routed) continue;                             // a sequence nothing steps stays out of the sound
            int v = seq.value[q][rhythm.step[q]];
            switch (seq.target[q]) {
            case 1: semi[0] += v; semi[1] += v; break;
            case 2: semi[0] += v; break;
            case 3: semi[1] += v; break;
            case 4: add[0] += v; break;
            case 5: add[1] += v; break;
            case 6: add[0] += v; add[1] += v; break;
            default: break;
            }
        }
        c.semi[0] = semi[0]; c.semi[1] = semi[1];
        for (int i = 0; i < NOSC; i++) {
            int m = i / 4;
            int d = (i & 3) ? std::min(24, std::max(1, seq.baseDiv[i] + add[m])) : 1;
            c.div[i] = d;
            float g = seq.level[i];
            if (seq.pulse > 0) g *= 1 - seq.pulse + seq.pulse * rhythm.pulse(d, seq.over, seq.pulseBase, seq.pulseLen);
            c.mix[i] = g;
        }
    }
    Fx::Set effects(const Patch& p) const {
        Fx::Set s;
        static const float beats[] = {0.25f, 1.0f / 3, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
        s.drive = p[kdrive] * 0.01f;
        s.chorus = p[kchorus] * 0.01f; s.chRate = p[kchrate]; s.chDepth = p[kchdepth] * 0.01f;
        s.width = p[kwidth] * 0.01f;
        s.dMix = p[kdmix] * 0.01f;
        s.dSamples = clampf(beats[pick(p[kdtime], 7)] * 60.0f / seq.bpm * sr, 64.0f, Fx::kDl - 4.0f);
        s.dFb = p[kdfb] * 0.01f; s.dTone = p[kdtone] * 0.01f;
        s.rMix = p[krmix] * 0.01f * 0.9f; s.rSize = p[krsize] * 0.01f; s.rDamp = p[krdamp] * 0.01f; s.rMod = p[krmod] * 0.01f;
        s.low = std::pow(10.0f, p[klow] / 20.0f) - 1.0f; s.high = std::pow(10.0f, p[khigh] / 20.0f) - 1.0f;
        s.volume = std::pow(10.0f, p[kvolume] / 20.0f);
        return s;
    }

    // ---- notes ---------------------------------------------------------------------------------------------
    void noteOn(int ch, int n, int vel) {
        const Ctl& c = ctl;
        if (keysDown == 0 && seq.keys && !rhythm.following) rhythm.restart();    // Keys: the first key starts the bar
        keysDown++;
        float from = c.glide > 0 ? lastPitch : -1.0f;
        lastPitch = float(n);
        if (c.mono) {
            if (stackN < 16) { stack[stackN] = n; stackCh[stackN++] = ch; }
            Voice& v = voice[0];
            bool tie = c.legato && v.active() && v.down;
            if (v.active() && c.glide > 0) from = v.pitch;
            v.start(c, n, ch, vel, ++sequence, from, tie);
            return;
        }
        Voice* pick = nullptr;
        for (int i = 0; i < c.limit && !pick; i++)
            if (voice[i].active() && voice[i].note == n && voice[i].ch == ch) pick = &voice[i];   // played again: same voice
        for (int i = 0; i < c.limit && !pick; i++)
            if (!voice[i].sounding()) pick = &voice[i];
        if (!pick) {
            pick = &voice[0];
            for (int i = 1; i < c.limit; i++) {
                Voice& v = voice[i];
                bool better = v.releasing != pick->releasing ? v.releasing
                              : v.releasing ? v.level < pick->level : v.stamp < pick->stamp;
                if (better) pick = &v;
            }
        }
        pick->start(c, n, ch, vel, ++sequence, from, false);
    }
    void noteOff(int ch, int n) {
        const Ctl& c = ctl;
        if (keysDown > 0) keysDown--;
        if (c.mono) {
            for (int i = 0; i < stackN; i++)
                if (stack[i] == n && stackCh[i] == ch) {
                    for (int j = i; j + 1 < stackN; j++) { stack[j] = stack[j + 1]; stackCh[j] = stackCh[j + 1]; }
                    stackN--;
                    break;
                }
            Voice& v = voice[0];
            if (!v.active() || v.note != n) return;
            if (stackN > 0) {       // fall back to the key still held
                float from = v.pitch;
                v.start(c, stack[stackN - 1], stackCh[stackN - 1], int(v.vel * 127), ++sequence,
                        c.glide > 0 ? from : -1.0f, true);
                return;
            }
            v.off(ctrl[ch].pedal);
            return;
        }
        for (auto& v : voice)
            if (v.active() && v.ch == ch && v.note == n && v.down) v.off(ctrl[ch].pedal);
    }
    void midi(const mpc::MidiEvent& e) {
        int ch = e.channel();
        Controls& k = ctrl[ch];
        if (e.isNoteOn()) { noteOn(ch, e.note(), e.velocity()); return; }
        if (e.isNoteOff()) { noteOff(ch, e.note()); return; }
        if (e.isPitchBend()) k.bend = e.pitchBend() / 8192.0f;
        if (e.isAftertouch()) k.pressure = e.data[1] / 127.0f;
        if (e.isController()) {
            int cc = e.controller();
            float x = e.controllerValue() / 127.0f;
            if (cc == 1) k.wheel = x;
            if (cc == 64) {
                k.pedal = x >= 0.5f;
                if (!k.pedal)
                    for (auto& v : voice)
                        if (v.active() && v.ch == ch && v.held) v.off(false);
            }
            if (cc == 121) k = Controls{};
            if (cc == 123 || cc == 120) {
                stackN = 0; keysDown = 0;
                for (auto& v : voice)
                    if (v.sounding() && v.ch == ch) {
                        if (cc == 120) v.kill(); else v.off(false);
                    }
            }
        }
    }

    // ---- the live picture: audio thread, once a block, bounded ---------------------------------------------
    void show(int frames) {
        float loud = 0;
        for (const auto& v : voice)
            if (v.active()) loud = std::max(loud, v.level);
        float rate = std::min(1.0f, frames / (0.03f * sr));
        for (int b = 0; b < kLamps; b++) {
            float x = loud > 0 ? sat(std::sqrt(ctl.mix[b]) * std::min(1.0f, loud * 1.5f)) : 0.0f;
            lampLevel[b] += rate * (x - lampLevel[b]);
        }
        if (liveQuiet > 0) { liveQuiet -= frames; return; }
        if ((liveClock -= frames) > 0) return;
        liveClock = int(sr / 12);
        int want[kShow];
        for (int b = 0; b < kLamps; b++) want[b] = int(sat(lampLevel[b]) * (kLampFrames - 1) + 0.5f);
        for (int q = 0; q < 2; q++) {                        // 0 = no light, 1-4 = the step that is playing
            bool routed = false;
            for (int i = 0; i < 4; i++) routed = routed || (seq.route[i] & (1 << q));
            want[kLamps + q] = routed ? rhythm.step[q] + 1 : 0;
        }
        for (int n = 0, sent = 0; n < kShow && sent < kPerTick; n++) {
            int j = (liveNext + n) % kShow;
            if (want[j] == shown[j]) continue;
            shown[j] = want[j];
            set(klamp1 + j, j < kLamps ? want[j] / float(kLampFrames - 1) : want[j] * 0.25f);
            notifyHostParameterChanged(klamp1 + j);
            if (++sent == kPerTick) liveNext = (j + 1) % kShow;
        }
    }

  public:
    Undertonez() : mpc::Plugin(infoForHost()) {
        for (int i = 0; i < MAXV; i++) { voice[i].index = i; voice[i].kill(); }
        bank();
        std::fill(shown, shown + kShow, -1);
    }
    bool formatValue(int index, float value, std::string& out) override {
        if (index >= kSound) { out.clear(); return true; }               // pictures: no text
        char b[16];
        const bool divider = (index >= kadiv1 && index <= kadiv3) || (index >= kbdiv1 && index <= kbdiv3) ||
                             (index >= kr1div && index <= kr4div);
        if (divider) { std::snprintf(b, sizeof(b), "/ %d", whole(value)); out = b; return true; }
        if ((index >= ks1a && index <= ks2d) || index == koctave) { std::snprintf(b, sizeof(b), "%+d", whole(value)); out = b; return true; }
        return false;
    }
    void prepare(double, int) override { reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        Patch p;
        for (int j = 0; j < Count; j++) {
            float x = get(j);
            p[j] = std::isfinite(x) ? x : param(j).def;
        }
        float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100;
        if (clear.exchange(false, std::memory_order_acq_rel) || sr != rate) {
            sr = rate;
            fx.sr = sr;
            fx.clear();
            for (auto& v : voice) v.kill();
            for (auto& k : ctrl) k = Controls{};
            stackN = 0; keysDown = 0; sequence = 0; lastPitch = -1; volume = 0;
            rhythm = Rhythm{};
            std::fill(shown, shown + kShow, -1);
            std::fill(lampLevel, lampLevel + kLamps, 0.0f);
            liveQuiet = int(2 * sr);
        }
        derive(p, ctx);
        rhythm.follow(ctx.transport.valid && ctx.transport.playing, ctx.transport.ppqValid, ctx.transport.ppqPos);
        Fx::Set set = effects(p);
        float volumeTarget = set.volume;
        if (volume <= 0) volume = volumeTarget;
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
            int n = std::min(TICK, ctx.numFrames - done);
            if (event < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[event].sampleOffset - done));
            rhythmStep(n);
            float l[TICK], r[TICK];
            for (int i = 0; i < n; i++) l[i] = r[i] = 0;
            for (int i = 0; i < MAXV; i++) {
                Voice& v = voice[i];
                if (!v.sounding()) continue;
                if (i >= ctl.limit && v.active() && !v.releasing) v.off(false);      // voices beyond a lowered limit let go
                v.render(ctl, ctrl[v.ch], l, r, n);
            }
            volume += (volumeTarget - volume) * std::min(1.0f, n / (0.01f * sr));
            set.volume = volume;
            fx.process(l, r, n, set);
            for (int i = 0; i < n; i++) {
                ctx.outputs[0][done + i] = l[i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = r[i];
            }
            done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        show(ctx.numFrames);
    }
};
GC_PLUGIN_ENTRY(Undertonez)
