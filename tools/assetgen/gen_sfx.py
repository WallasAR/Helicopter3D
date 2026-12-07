#!/usr/bin/env python3
"""Procedural SFX generator for Helicopter3D Remaster (deterministic, no samples).

Usage: python3 tools/gen_sfx.py [output_dir] [preview.png]
Writes mono 16-bit 44.1 kHz WAVs + sfx.json manifest. Requires numpy, scipy (matplotlib for preview).
Loops are exactly periodic (integer cycles) or cross-faded; engine/rotor/wind/missile loops are meant to be
pitch-shifted by playback rate (e.g. turbine 0.7..1.5 with throttle, rotor chop with rotor RPM).
"""
import json
import math
import os
import sys

import numpy as np
from scipy import signal
from scipy.io import wavfile

OUT = sys.argv[1] if len(sys.argv) > 1 else "assets/audio/sfx"
PREVIEW = sys.argv[2] if len(sys.argv) > 2 else None
SR = 44100
rng = np.random.default_rng(2024)
SFX = {}
VOLUME = {"engine": 0.8, "weapon": 0.9, "explosion": 1.0, "impact": 0.9, "ui": 0.45, "jingle": 0.55,
          "alert": 0.55, "pickup": 0.7, "ambient": 0.5}
PI2 = 2 * np.pi


# ------------------------------------------------------------------ DSP helpers
def N(d):
    return int(round(d * SR))


def noise(n):
    return rng.uniform(-1, 1, n)


def _sos(kind, fc, order):
    return signal.butter(order, fc, btype=kind, fs=SR, output="sos")


def lp(x, fc, o=2):
    return signal.sosfilt(_sos("low", fc, o), x)


def hp(x, fc, o=2):
    return signal.sosfilt(_sos("high", fc, o), x)


def bp(x, lo, hi, o=2):
    return signal.sosfilt(_sos("band", [lo, hi], o), x)


def lp_var(x, fc):
    a = 1 - np.exp(-PI2 * np.asarray(fc) / SR)
    y = np.zeros_like(x)
    s1 = s2 = 0.0
    for i in range(len(x)):
        s1 += a[i] * (x[i] - s1)
        s2 += a[i] * (s1 - s2)
        y[i] = s2
    return y


def env(n, tau, attack=0.0):
    t = np.arange(n) / SR
    e = np.exp(-t / tau)
    if attack > 0:
        e = e * np.minimum(1, t / attack)
    return e


def sweep(f0, f1, n):
    t = np.arange(n) / SR
    f = f0 * (f1 / f0) ** (t / (n / SR))
    return np.sin(PI2 * np.cumsum(f) / SR)


def osc(kind, f, n, duty=0.5):
    f = np.full(n, f, float) if np.isscalar(f) else np.asarray(f, float)
    ph = np.cumsum(f) / SR
    if kind == "sine":
        return np.sin(PI2 * ph)
    if kind == "square":
        return np.where((ph % 1) < duty, 1.0, -1.0) - (2 * duty - 1)
    if kind == "tri":
        return 2 * np.abs(2 * (ph % 1) - 1) - 1
    if kind == "saw":
        return 2 * (ph % 1) - 1
    raise ValueError(kind)


def pnoise_band(n, lo, hi, slope=0.0):
    """Exactly periodic band-limited noise (random-phase spectrum)."""
    k = np.arange(n // 2 + 1)
    f = k * SR / n
    mag = np.where((f >= lo) & (f <= hi), np.maximum(f, 1.0) ** (-slope), 0.0)
    spec = mag * np.exp(1j * rng.uniform(0, PI2, len(k)))
    spec[0] = 0
    x = np.fft.irfft(spec, n)
    return x / np.max(np.abs(x))


def loopify(x, ms=25):
    n = N(ms / 1000)
    w = np.linspace(0, 1, n)
    out = x[:-n].copy()
    out[:n] = x[:n] * np.sqrt(w) + x[-n:] * np.sqrt(1 - w)
    return out


def fade(x, ms=3):
    n = min(N(ms / 1000), len(x) // 2)
    w = np.linspace(0, 1, n)
    x[:n] *= w
    x[-n:] *= w[::-1]
    return x


def put(dst, src, at):
    s = N(at)
    e = min(len(dst), s + len(src))
    if e > s:
        dst[s:e] += src[: e - s]


def finish(name, x, cat, usage, loop=False, peak=0.8, variation=None, fade_ms=3):
    x = np.asarray(x, float)
    if loop:
        x = x - x.mean()
    else:
        x = fade(hp(x, 20, 1), fade_ms)
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    SFX[name] = dict(data=x, cat=cat, loop=loop, usage=usage, variation=variation)


def midi(m):
    return 440.0 * 2 ** ((m - 69) / 12)


def chip(kind, f, dur, a=0.004, r=0.04, duty=0.5):
    n = N(dur)
    x = osc(kind, f, n, duty)
    e = np.ones(n)
    na, nr = max(1, N(a)), max(1, min(n, N(r)))
    e[:na] = np.linspace(0, 1, na)
    e[-nr:] *= np.linspace(1, 0, nr)
    return x * e


def track(notes, kind="square", vol=1.0, r=0.03, duty=0.5):
    out = []
    for m, d in notes:
        out.append(np.zeros(N(d)) if m is None else chip(kind, midi(m), d, r=min(r, d * 0.6), duty=duty))
    return np.concatenate(out) * vol


def mix(*tracks):
    n = max(len(t) for t in tracks)
    out = np.zeros(n)
    for t in tracks:
        out[: len(t)] += t
    return out


# ------------------------------------------------------------------ LOOPS
def turbine_loop():
    n = SR
    t = np.arange(n) / SR
    w = 0.3 * np.sin(PI2 * 900 * t + 0.8 * np.sin(PI2 * 3 * t))
    w += 0.15 * np.sin(PI2 * 1800 * t + 0.6 * np.sin(PI2 * 5 * t))
    w += 0.15 * np.sin(PI2 * 450 * t + 0.4 * np.sin(PI2 * 2 * t))
    hiss = pnoise_band(n, 1500, 7000, 1.0) * 0.3 * (1 + 0.2 * np.sin(PI2 * 7 * t))
    rumble = pnoise_band(n, 40, 220, 0.5) * 0.5
    return w + hiss + rumble


def rotor_chop_loop():
    n = SR
    t = np.arange(n) / SR
    p = (t * 12) % 1
    gains = rng.uniform(0.85, 1.0, 12)
    pulse = np.exp(-p * 9) * (1 - np.exp(-p * 150)) * gains[(t * 12).astype(int) % 12]
    body = 0.7 * np.sin(PI2 * 80 * t) + 0.8 * pnoise_band(n, 50, 500, 0.3)
    slap = pnoise_band(n, 1200, 5000, 0.5) * 0.35
    return pulse * body + pulse ** 2 * slap + 0.12 * pnoise_band(n, 30, 120, 0.0)


def wind_loop():
    n = 2 * SR
    t = np.arange(n) / SR
    x = pnoise_band(n, 80, 1800, 1.0)
    return x * (1 + 0.4 * np.sin(PI2 * 0.5 * t + 1) + 0.2 * np.sin(PI2 * 1 * t + 2))


def missile_flight_loop():
    n = SR
    t = np.arange(n) / SR
    hiss = pnoise_band(n, 300, 4000, 0.5)
    buzz = 2 * ((110 * t) % 1) - 1
    return (hiss * 0.8 + buzz * 0.3) * (1 + 0.3 * np.sin(PI2 * 23 * t))


def lock_tone_loop():
    n = N(0.25)
    t = np.arange(n) / SR
    return 0.6 * np.sin(PI2 * 1900 * t) + 0.15 * np.sin(PI2 * 5700 * t)


def warning_siren():
    # 4 segments of 0.2 s with integer cycles (620 Hz=124, 820 Hz=164): starts/ends at zero crossing -> seamless
    segs = []
    for f in (620, 820, 620, 820):
        t = np.arange(N(0.2)) / SR
        th = PI2 * f * t
        segs.append(np.sin(th) + 0.3 * np.sin(3 * th) + 0.15 * np.sin(5 * th))
    return np.concatenate(segs)


# ------------------------------------------------------------------ ENGINE ONE-SHOTS
def engine_start():
    d = 3.4
    n = N(d)
    t = np.arange(n) / SR
    u = t / d
    p = (np.cumsum(1.5 + 12.5 * u ** 1.5) / SR) % 1
    pulse = np.exp(-p * 9) * (1 - np.exp(-p * 150))
    body = lp(noise(n), 500) * 3 + np.sin(PI2 * np.cumsum(40 + 40 * u) / SR)
    chop = pulse * body * u ** 0.8
    fw = 60 + 840 * u ** 2
    whine = 0.35 * np.sin(PI2 * np.cumsum(fw) / SR) * u ** 1.2 + 0.15 * np.sin(PI2 * np.cumsum(2 * fw) / SR) * u ** 1.5
    hiss = hp(noise(n), 2000) * 0.12 * u ** 2
    click = np.zeros(n)
    k = N(0.02)
    click[:k] = hp(noise(k), 1500) * np.linspace(1, 0, k) * 0.8
    return chop + whine + hiss + click


def engine_stop():
    d = 2.6
    n = N(d)
    t = np.arange(n) / SR
    u = t / d
    p = (np.cumsum(1.2 + 12 * (1 - u) ** 1.3) / SR) % 1
    pulse = np.exp(-p * 9) * (1 - np.exp(-p * 150))
    a = np.exp(-u * 2.2)
    body = lp(noise(n), 500) * 3 + np.sin(PI2 * np.cumsum(80 - 40 * u) / SR)
    fw = 900 * (1 - u) ** 1.5 + 60
    whine = 0.35 * np.sin(PI2 * np.cumsum(fw) / SR) + 0.15 * np.sin(PI2 * np.cumsum(2 * fw) / SR)
    return a * (pulse * body + whine * (1 - u) ** 0.5)


# ------------------------------------------------------------------ WEAPONS / IMPACTS
def mg_shot(f0):
    n = N(0.22)
    return (hp(noise(n), 2500) * env(n, 0.004) * 0.7 + bp(noise(n), 800, 6000) * env(n, 0.02)
            + sweep(f0, 55, n) * env(n, 0.05) * 0.9 + lp(noise(n), 900) * env(n, 0.07) * 0.3)


def missile_launch():
    n = N(1.6)
    t = np.arange(n) / SR
    thunk = sweep(130, 35, n) * env(n, 0.12) * 0.9
    fc = 300 * (5000 / 300) ** np.minimum(1, t / 0.9)
    whoosh = lp_var(noise(n), fc) * env(n, 0.5, 0.04) * 3.0
    crackle = hp(noise(n) * (rng.random(n) > 0.985), 3000) * env(n, 0.6) * 2.0
    return thunk + whoosh + crackle


def explosion(dur, s0, s1, stau, c0, c1, btau, rtau, debris, crack=0.8):
    n = N(dur)
    t = np.arange(n) / SR
    fc = c0 * (c1 / c0) ** np.minimum(1, t / (dur * 0.7))
    out = lp_var(noise(n), fc) * env(n, btau, 0.003) * 2.5
    out += sweep(s0, s1, n) * env(n, stau, 0.004)
    out += lp(noise(n), 120) * env(n, rtau, 0.02) * 1.2
    k = N(0.012)
    out[:k] += hp(noise(k), 1000) * np.linspace(1, 0, k) * crack
    for _ in range(debris):
        k = N(rng.uniform(0.01, 0.05))
        seg = bp(noise(k), 1000, 4500) * np.exp(-np.arange(k) / (0.015 * SR)) * rng.uniform(0.1, 0.35)
        put(out, seg, rng.uniform(0.15, dur * 0.75))
    return out


def crash():
    d = 2.6
    out = explosion(d, 75, 22, 0.6, 4500, 150, 0.5, 1.0, 14)
    n = N(d)
    t = np.arange(n) / SR
    scrape = lp_var(noise(n), 3000 * (800 / 3000) ** np.minimum(1, t / 1.2)) * env(n, 0.5, 0.01) * 1.0
    out = out + scrape * (t < 1.4)
    for f, at in ((520, 0.25), (830, 0.5), (1240, 0.85)):
        k = N(0.5)
        put(out, np.sin(PI2 * f * np.arange(k) / SR) * env(k, 0.12) * 0.25, at)
    return out


def hit_metal(f):
    n = N(0.3)
    t = np.arange(n) / SR
    x = (np.sin(PI2 * f * t) * env(n, 0.12) + 0.7 * np.sin(PI2 * f * 1.48 * t) * env(n, 0.09)
         + 0.5 * np.sin(PI2 * f * 2.12 * t) * env(n, 0.06))
    return x * 0.6 + hp(noise(n), 2000) * env(n, 0.003) * 0.8


def hit_ground():
    n = N(0.2)
    return lp(noise(n), 700) * env(n, 0.05) * 1.5 + sweep(120, 60, n) * env(n, 0.04)


def splash():
    n = N(0.7)
    t = np.arange(n) / SR
    fc = 3000 * (500 / 3000) ** np.minimum(1, t / 0.5)
    return lp_var(noise(n), fc) * env(n, 0.22, 0.01) * 3.0 + bp(noise(n), 2000, 6000) * env(n, 0.05) * 0.3


def touchdown():
    n = N(0.4)
    t = np.arange(n) / SR
    return (sweep(110, 45, n) * env(n, 0.09) + lp(noise(n), 400) * env(n, 0.06) * 1.2
            + 0.1 * np.sin(PI2 * (300 + 15 * np.sin(PI2 * 9 * t)) * t) * env(n, 0.12))


def player_hit():
    n = N(0.3)
    return (lp(noise(n), 2000) * env(n, 0.05) * 1.2 + sweep(300, 100, n) * env(n, 0.06)
            + 0.5 * np.sin(PI2 * 2000 * np.arange(n) / SR) * env(n, 0.04))


# ------------------------------------------------------------------ ALERTS / UI / JINGLES
def warning_beep():
    one = lp(chip("square", 920, 0.08, r=0.01), 3500)
    return np.concatenate([one, np.zeros(N(0.05)), one])


def lock_search():
    return lp(chip("square", 1100, 0.09, r=0.015), 5000)


def checkpoint():
    n = N(0.6)
    t = np.arange(n) / SR
    return (np.sin(PI2 * 1320 * t) * env(n, 0.18) + 0.6 * np.sin(PI2 * 1980 * t) * env(n, 0.12)
            + 0.3 * np.sin(PI2 * 2640 * t) * env(n, 0.08))


def ammo_reload():
    n = N(0.55)
    out = np.zeros(n)
    k = N(0.1)
    put(out, bp(noise(k), 1500, 5000) * env(k, 0.01) * 1.0 + np.sin(PI2 * 1200 * np.arange(k) / SR) * env(k, 0.02) * 0.5, 0.0)
    put(out, bp(noise(N(0.2)), 300, 1200) * env(N(0.2), 0.06) * 0.8, 0.1)
    put(out, bp(noise(k), 1000, 4000) * env(k, 0.012) * 1.0 + np.sin(PI2 * 800 * np.arange(k) / SR) * env(k, 0.03) * 0.5, 0.3)
    return out


def repair():
    out = np.zeros(N(0.7))
    for i in range(3):
        k = N(0.08)
        put(out, sweep(600, 1400, k) * np.hanning(k) * 0.6, i * 0.12)
    put(out, checkpoint()[: N(0.3)] * 0.8, 0.4)
    return out


def pad_refuel():
    notes = []
    for r in range(3):
        for m in (60, 64, 67, 72):
            notes.append((m + r, 0.075))
    return track(notes, "tri", 1.0, r=0.02)


def mission_complete():
    lead = track([(72, .12), (76, .12), (79, .12), (84, .30), (79, .12), (84, .55)], "square", 0.5, duty=0.25)
    harm = track([(60, .36), (67, .36), (72, .78)], "tri", 0.8)
    chord = track([(None, .36), (None, .36), (76, .78)], "tri", 0.4)
    return mix(lead, harm, chord)


def mission_failed():
    lead = lp(track([(69, .25), (65, .25), (62, .25), (57, .8)], "saw", 0.5), 2500)
    low = track([(45, .25), (41, .25), (38, .25), (33, .8)], "tri", 0.9)
    return mix(lead, low)


def medal():
    return mix(track([(79, .08), (84, .08), (88, .08), (91, .35)], "square", 0.5, duty=0.25),
               track([(67, .08), (72, .08), (76, .08), (79, .35)], "tri", 0.6))


def perfect_landing():
    notes = [(84, .07), (88, .07), (91, .07), (96, .3)]
    x = track(notes, "sine", 1.0, r=0.05)
    return x + 0.35 * track([(m + 12, d) for m, d in notes], "sine", 1.0, r=0.05)


def ui_error():
    n = N(0.18)
    return lp(0.6 * osc("saw", 150, n) + 0.6 * osc("saw", 160, n), 1200) * np.hanning(n) ** 0.3


def build():
    finish("turbine_loop", turbine_loop(), "engine", "Camada da turbina; playback rate 0.7..1.5 conforme o acelerador.", loop=True, peak=0.6)
    finish("rotor_chop_loop", rotor_chop_loop(), "engine", "Camada do rotor (whop-whop); rate segue a RPM do rotor e a velocidade.", loop=True, peak=0.8)
    finish("wind_loop", wind_loop(), "ambient", "Vento; volume proporcional à velocidade/altitude.", loop=True, peak=0.5)
    finish("missile_flight_loop", missile_flight_loop(), "weapon", "Rastro do míssil em voo (volume por distância).", loop=True, peak=0.6)
    finish("lock_tone_loop", lock_tone_loop(), "alert", "Tom contínuo com o alvo travado (lock-on).", loop=True, peak=0.5)
    finish("warning_siren", warning_siren(), "alert", "Sirene de perigo (vida crítica/queda iminente).", loop=True, peak=0.55)
    finish("engine_start", engine_start(), "engine", "Partida do motor (~3,4 s); crossfade para turbine_loop + rotor_chop_loop.", peak=0.8)
    finish("engine_stop", engine_stop(), "engine", "Desligamento do motor (~2,6 s).", peak=0.8)
    for i, f0 in enumerate((170, 190, 210), 1):
        finish(f"mg_shot_{i}", mg_shot(f0), "weapon", "Tiro da metralhadora; sortear variante + pitch.", peak=0.8, variation=[0.95, 1.06])
    finish("missile_launch", missile_launch(), "weapon", "Disparo de míssil.", peak=0.85)
    finish("explosion_small", explosion(1.1, 90, 28, 0.3, 5000, 250, 0.22, 0.5, 4), "explosion", "Explosão pequena (inimigos leves, drone).", peak=0.9, variation=[0.92, 1.08])
    finish("explosion_large", explosion(2.2, 70, 20, 0.7, 4000, 120, 0.55, 1.2, 10), "explosion", "Explosão grande (tanque, torre, míssil em solo).", peak=0.95, variation=[0.92, 1.05])
    finish("crash", crash(), "explosion", "Queda/destruição do helicóptero do jogador.", peak=0.95)
    for i, f in enumerate((1850, 2200, 1500), 1):
        finish(f"hit_metal_{i}", hit_metal(f), "impact", "Projétil acertando metal/inimigo.", peak=0.7, variation=[0.95, 1.08])
    finish("hit_ground", hit_ground(), "impact", "Projétil/míssil no chão.", peak=0.7, variation=[0.9, 1.1])
    finish("splash", splash(), "impact", "Impacto na água.", peak=0.7)
    finish("touchdown", touchdown(), "impact", "Pouso (volume por velocidade vertical).", peak=0.8)
    finish("player_hit", player_hit(), "impact", "Jogador atingido.", peak=0.85, variation=[0.95, 1.05])
    finish("warning_beep", warning_beep(), "alert", "Bipe duplo: pouco combustível/munição.", peak=0.5)
    finish("lock_search", lock_search(), "alert", "Bipe de busca de alvo (repetir ~2,5x/s).", peak=0.5)
    finish("checkpoint", checkpoint(), "alert", "Anel/checkpoint coletado.", peak=0.7)
    finish("ammo_reload", ammo_reload(), "pickup", "Recarga de munição no helipad.", peak=0.7)
    finish("repair", repair(), "pickup", "Reparo no helipad.", peak=0.65)
    finish("pad_refuel", pad_refuel(), "pickup", "Reabastecimento no helipad (arpejo; tocar 1x por tick de 1 s).", peak=0.5)
    finish("rescue_pickup", track([(72, .08), (79, .08), (84, .22)], "square", 1.0, duty=0.25), "pickup", "Sobrevivente resgatado.", peak=0.5)
    finish("objective_complete", track([(76, .1), (83, .3)], "square", 1.0, duty=0.25), "jingle", "Objetivo concluído.", peak=0.55)
    finish("score_tick", chip("square", 1760, 0.04, r=0.01), "ui", "Tick de pontuação.", peak=0.4)
    finish("combo_up", track([(72, .06), (76, .06), (79, .06), (84, .16)], "square", 1.0, duty=0.25), "ui", "Combo aumentou (variar pitch +1 semitom por nível).", peak=0.5)
    finish("medal", medal(), "jingle", "Medalha concedida.", peak=0.6)
    finish("perfect_landing", perfect_landing(), "jingle", "Pouso perfeito.", peak=0.55)
    finish("mission_complete", mission_complete(), "jingle", "Missão concluída.", peak=0.65)
    finish("mission_failed", mission_failed(), "jingle", "Missão falhou.", peak=0.65)
    finish("ui_move", chip("square", 660, 0.04, r=0.01), "ui", "Mover seleção no menu.", peak=0.4)
    finish("ui_confirm", track([(76, .05), (83, .1)], "square", 1.0, duty=0.25), "ui", "Confirmar.", peak=0.45)
    finish("ui_back", track([(83, .05), (76, .1)], "square", 1.0, duty=0.25), "ui", "Voltar/cancelar.", peak=0.45)
    finish("ui_error", ui_error(), "ui", "Ação inválida.", peak=0.5)
    finish("ui_start", track([(60, .08), (64, .08), (67, .08), (72, .08), (76, .08), (79, .08), (84, .35)], "square", 1.0, duty=0.25), "ui", "Início de missão.", peak=0.5)


def stats(name, s):
    x = s["data"]
    peak = 20 * np.log10(np.max(np.abs(x)) + 1e-12)
    rms = 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)
    seam = float((np.abs(np.diff(x)) < abs(x[0] - x[-1])).mean()) if s["loop"] else 0.0
    return len(x) / SR, peak, rms, x.mean(), seam


def main():
    build()
    os.makedirs(OUT, exist_ok=True)
    manifest, groups = {}, {}
    print(f"{'name':22s} {'dur':>5s} {'peak':>6s} {'rms':>6s} {'dc':>8s} {'seam%':>6s}")
    for name, s in SFX.items():
        pcm = np.int16(np.clip(s["data"], -1, 1) * 32767)
        wavfile.write(os.path.join(OUT, name + ".wav"), SR, pcm)
        d, pk, rms, dc, seam = stats(name, s)
        print(f"{name:22s} {d:5.2f} {pk:6.1f} {rms:6.1f} {dc:8.5f} {seam*100:5.1f}%" + ("  LOOP" if s["loop"] else ""))
        manifest[name] = {"file": f"audio/sfx/{name}.wav", "category": s["cat"], "loop": s["loop"],
                          "duration_s": round(d, 3), "volume": VOLUME[s["cat"]], "usage": s["usage"]}
        if s["variation"]:
            manifest[name]["pitch_range"] = s["variation"]
        if name[-2] == "_" and name[-1].isdigit():
            groups.setdefault(name[:-2], []).append(name)
    with open(os.path.join(OUT, "sfx.json"), "w", encoding="utf-8") as f:
        json.dump({"sample_rate": SR, "format": "wav mono 16-bit", "groups": groups, "sounds": manifest}, f, indent=2, ensure_ascii=False)
    if PREVIEW:
        preview()


def preview():
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    names = list(SFX)
    cols = 3
    rows = math.ceil(len(names) / cols)
    fig = plt.figure(figsize=(18, rows * 1.25), facecolor="#1f2233")
    outer = fig.add_gridspec(rows, cols, hspace=0.55, wspace=0.08)
    for i, nm in enumerate(names):
        inner = outer[i // cols, i % cols].subgridspec(2, 1, height_ratios=[1, 1.6], hspace=0.0)
        x = SFX[nm]["data"]
        a1 = fig.add_subplot(inner[0])
        a1.plot(np.arange(len(x)) / SR, x, lw=0.4, color="#ffd84a" if SFX[nm]["loop"] else "#8fd0f0")
        a1.set_ylim(-1, 1)
        a1.set_xlim(0, len(x) / SR)
        a1.set_title(f"{nm}  {len(x)/SR:.2f}s" + ("  [loop]" if SFX[nm]["loop"] else ""), fontsize=7, color="#f4f4f0", pad=2)
        a2 = fig.add_subplot(inner[1])
        a2.specgram(x + 1e-9 * rng.standard_normal(len(x)), NFFT=512, Fs=SR, noverlap=384, cmap="magma", vmin=-110, vmax=-20)
        a2.set_ylim(0, 8000)
        a2.set_xlim(0, len(x) / SR)
        for a in (a1, a2):
            a.set_facecolor("#0f1220")
            a.tick_params(labelsize=4, colors="#8a8ea3", length=1.5)
            for sp in a.spines.values():
                sp.set_color("#353a4d")
        a1.set_xticklabels([])
    np.seterr(all="ignore")
    fig.savefig(PREVIEW, dpi=70, facecolor=fig.get_facecolor(), bbox_inches="tight")


if __name__ == "__main__":
    main()
