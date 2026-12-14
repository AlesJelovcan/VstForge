#pragma once
// Sound templates and full kits. Each template only lists what differs from PadParams defaults
// (note and choke come from the kit, not the template).
#include "DrumEngine.h"
#include <string>

namespace perc
{
struct SoundTemplate
{
    const char* name;
    const char* category;
    PadParams params;
};

inline std::vector<SoundTemplate> makeTemplates()
{
    std::vector<SoundTemplate> t;
    auto add = [&t] (const char* name, const char* cat, auto setup)
    {
        PadParams p;
        // neutral baseline for templates
        p.pitchEnv = 0; p.toneLevel = 1; p.noiseLevel = 0; p.drive = 0.2f;
        setup (p);
        t.push_back ({ name, cat, p });
    };


    // ===================== ACOUSTIC (modal physical model, no samples) =====================
    // baseline for real drums: body on, electronic tone off, expressive velocity
    auto ac = [] (PadParams& p) { p.toneLevel = 0; p.bodyLevel = 1; p.drive = 0.12f; p.velSens = 0.9f; p.velTone = 0.6f; };

    // ---- Rock ----
    add ("Rock Kick", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 55; p.bodyDecay = 260; p.bodyDamp = 0.9f; p.strike = 0.25f; p.hardness = 0.75f;
        p.pitchEnv = 6; p.pitchDecay = 30; p.toneLevel = 0.35f; p.pitch = 52; p.toneDecay = 200;
        p.noiseLevel = 0.12f; p.noiseDecay = 15; p.filterFreq = 3000; p.click = 0.25f; p.drive = 0.25f; p.space = 0.05f; });
    add ("Rock Snare", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 195; p.bodyDecay = 220; p.bodyDamp = 0.5f; p.strike = 0.5f; p.hardness = 0.85f;
        p.wires = 0.9f; p.noiseLevel = 0.35f; p.noiseDecay = 180; p.filterFreq = 3500; p.filterQ = 0.7f;
        p.click = 0.15f; p.pitchEnv = 3; p.pitchDecay = 15; p.drive = 0.2f; p.space = 0.12f; });
    add ("Rock Rimshot", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 220; p.bodyDecay = 200; p.bodyDamp = 0.4f; p.strike = 0.9f; p.hardness = 1.0f;
        p.wires = 0.7f; p.noiseLevel = 0.3f; p.noiseDecay = 120; p.filterFreq = 4000; p.click = 0.5f;
        p.toneLevel = 0.3f; p.pitch = 1100; p.toneDecay = 40; p.shape = 0.3f; p.drive = 0.25f; p.space = 0.12f; });
    add ("Cross Stick", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 1; p.bodyTune = 520; p.bodyDecay = 70; p.bodyDamp = 0.8f; p.strike = 0.6f; p.hardness = 1.0f;
        p.wires = 0.08f; p.click = 0.3f; p.level = -4; p.space = 0.08f; });
    add ("Rock Tom", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 125; p.bodyDecay = 650; p.bodyDamp = 0.55f; p.strike = 0.25f; p.hardness = 0.8f;
        p.pitchEnv = 4; p.pitchDecay = 60; p.click = 0.1f; p.drive = 0.15f; p.space = 0.15f; });
    add ("Rock Floor Tom", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 80; p.bodyDecay = 850; p.bodyDamp = 0.55f; p.strike = 0.25f; p.hardness = 0.8f;
        p.pitchEnv = 4; p.pitchDecay = 70; p.click = 0.1f; p.drive = 0.15f; p.space = 0.15f; });
    add ("Hat Closed", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 420; p.bodyDecay = 90; p.bodyDamp = 0.25f; p.strike = 0.7f; p.hardness = 0.9f;
        p.noiseLevel = 0.6f; p.noiseDecay = 60; p.metal = 0.5f; p.pitch = 420; p.filterFreq = 9000; p.filterQ = 0.9f;
        p.pedal = 1.0f; p.level = -5; });
    add ("Hat Pedal", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 420; p.bodyDecay = 45; p.bodyDamp = 0.4f; p.strike = 0.4f; p.hardness = 0.5f;
        p.noiseLevel = 0.4f; p.noiseDecay = 35; p.metal = 0.5f; p.pitch = 420; p.filterFreq = 7000; p.level = -7; });
    add ("Hat Open", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 420; p.bodyDecay = 900; p.bodyDamp = 0.3f; p.strike = 0.75f; p.hardness = 0.9f;
        p.noiseLevel = 0.6f; p.noiseDecay = 700; p.metal = 0.5f; p.pitch = 420; p.filterFreq = 8500; p.filterQ = 0.9f;
        p.pedal = 1.0f; p.level = -6; });
    add ("Crash", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 330; p.bodyDecay = 2600; p.bodyDamp = 0.35f; p.strike = 0.85f; p.hardness = 0.9f;
        p.noiseLevel = 0.5f; p.noiseDecay = 2200; p.metal = 0.3f; p.pitch = 330; p.filterFreq = 7000; p.filterQ = 0.5f;
        p.space = 0.2f; p.level = -4; });
    add ("Ride", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 380; p.bodyDecay = 4000; p.bodyDamp = 0.55f; p.strike = 0.35f; p.hardness = 0.95f;
        p.noiseLevel = 0.25f; p.noiseDecay = 1800; p.metal = 0.4f; p.pitch = 380; p.filterFreq = 9000;
        p.space = 0.12f; p.level = -5; });
    add ("Ride Bell (acoustic)", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 3; p.bodyTune = 760; p.bodyDecay = 2500; p.bodyDamp = 0.3f; p.strike = 0.6f; p.hardness = 1.0f;
        p.noiseLevel = 0.2f; p.noiseDecay = 900; p.metal = 0.6f; p.pitch = 380; p.filterFreq = 8000;
        p.space = 0.12f; p.level = -7; });
    add ("China", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 280; p.bodyDecay = 1800; p.bodyDamp = 0.25f; p.strike = 1.0f; p.hardness = 1.0f;
        p.noiseLevel = 0.7f; p.noiseDecay = 1500; p.metal = 0.7f; p.pitch = 280; p.filterFreq = 5000; p.filterQ = 1.2f;
        p.fold = 0.2f; p.drive = 0.3f; p.space = 0.15f; p.level = -5; });
    add ("Splash", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 520; p.bodyDecay = 900; p.bodyDamp = 0.35f; p.strike = 0.9f; p.hardness = 0.9f;
        p.noiseLevel = 0.5f; p.noiseDecay = 700; p.metal = 0.3f; p.pitch = 520; p.filterFreq = 9000;
        p.space = 0.15f; p.level = -6; });
    add ("Tambourine", "Rock", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 2500; p.bodyDecay = 250; p.strike = 0.8f; p.hardness = 1.0f; p.bodyLevel = 0.5f;
        p.noiseLevel = 0.8f; p.noiseDecay = 200; p.metal = 0.8f; p.pitch = 900; p.filterFreq = 9000;
        p.repeats = 1; p.repeatGap = 25; p.chaos = 0.4f; p.level = -8; });

    // ---- Jazz ----
    add ("Jazz Kick", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 65; p.bodyDecay = 700; p.bodyDamp = 0.5f; p.strike = 0.3f; p.hardness = 0.45f;
        p.pitchEnv = 3; p.pitchDecay = 40; p.click = 0.05f; p.space = 0.15f; });
    add ("Jazz Snare", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 240; p.bodyDecay = 300; p.bodyDamp = 0.35f; p.strike = 0.55f; p.hardness = 0.7f;
        p.wires = 0.7f; p.noiseLevel = 0.2f; p.noiseDecay = 150; p.filterFreq = 4500; p.velSens = 0.85f;
        p.velTone = 0.7f; p.space = 0.15f; });
    add ("Jazz Tom", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 170; p.bodyDecay = 750; p.bodyDamp = 0.4f; p.strike = 0.3f; p.hardness = 0.65f;
        p.pitchEnv = 2; p.pitchDecay = 50; p.space = 0.18f; });
    add ("Jazz Floor Tom", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 110; p.bodyDecay = 950; p.bodyDamp = 0.4f; p.strike = 0.3f; p.hardness = 0.65f;
        p.pitchEnv = 2; p.pitchDecay = 60; p.space = 0.18f; });
    add ("Jazz Ride", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 300; p.bodyDecay = 6000; p.bodyDamp = 0.4f; p.strike = 0.5f; p.hardness = 0.8f;
        p.noiseLevel = 0.45f; p.noiseDecay = 4000; p.metal = 0.4f; p.pitch = 300; p.filterFreq = 6000; p.filterQ = 0.5f;
        p.space = 0.2f; p.level = -5; });
    add ("Jazz Hat", "Jazz", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 360; p.bodyDecay = 120; p.bodyDamp = 0.3f; p.strike = 0.6f; p.hardness = 0.7f;
        p.noiseLevel = 0.5f; p.noiseDecay = 80; p.metal = 0.4f; p.pitch = 360; p.filterFreq = 7500;
        p.pedal = 1.0f; p.level = -7; });
    add ("Brush Tap", "Jazz", [ac] (PadParams& p) { ac (p);
        p.bodyLevel = 0.25f; p.material = 0; p.bodyTune = 220; p.bodyDecay = 150; p.hardness = 0.1f; p.wires = 0.3f;
        p.noiseLevel = 0.9f; p.noiseDecay = 140; p.filterFreq = 4500; p.filterQ = 0.5f; p.attack = 4; p.grain = 0.25f;
        p.chaos = 0.3f; p.velSens = 0.9f; p.level = -2; p.space = 0.15f; });
    add ("Brush Swirl", "Jazz", [ac] (PadParams& p) { ac (p);
        p.bodyLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 1400; p.attack = 350; p.filterFreq = 3500; p.filterQ = 0.6f;
        p.lfoRate = 2.2f; p.lfoAmp = 0.45f; p.lfoFilter = 0.5f; p.grain = 0.2f; p.chaos = 0.3f;
        p.level = -6; p.space = 0.15f; });

    // ---- Metal ----
    add ("Metal Kick", "Metal", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 60; p.bodyDecay = 180; p.bodyDamp = 1.2f; p.strike = 0.4f; p.hardness = 1.0f;
        p.click = 0.7f; p.noiseLevel = 0.25f; p.noiseDecay = 8; p.filterFreq = 5000; p.filterQ = 1.2f;
        p.toneLevel = 0.4f; p.pitch = 55; p.pitchEnv = 12; p.pitchDecay = 15; p.toneDecay = 160;
        p.drive = 0.35f; p.velSens = 0.35f; p.velTone = 0.3f; });
    add ("Metal Snare", "Metal", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 210; p.bodyDecay = 180; p.bodyDamp = 0.6f; p.strike = 0.45f; p.hardness = 1.0f;
        p.wires = 1.0f; p.noiseLevel = 0.5f; p.noiseDecay = 160; p.filterFreq = 4000; p.click = 0.3f;
        p.drive = 0.3f; p.velSens = 0.5f; p.space = 0.1f; });
    add ("Metal Tom", "Metal", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 115; p.bodyDecay = 450; p.bodyDamp = 0.6f; p.strike = 0.3f; p.hardness = 1.0f;
        p.pitchEnv = 5; p.pitchDecay = 50; p.click = 0.3f; p.drive = 0.25f; p.velSens = 0.55f; p.space = 0.1f; });
    add ("Metal Floor Tom", "Metal", [ac] (PadParams& p) { ac (p);
        p.material = 0; p.bodyTune = 75; p.bodyDecay = 550; p.bodyDamp = 0.6f; p.strike = 0.3f; p.hardness = 1.0f;
        p.pitchEnv = 5; p.pitchDecay = 60; p.click = 0.3f; p.drive = 0.25f; p.velSens = 0.55f; p.space = 0.1f; });
    add ("Trash Stack", "Metal", [ac] (PadParams& p) { ac (p);
        p.material = 2; p.bodyTune = 450; p.bodyDecay = 350; p.bodyDamp = 0.2f; p.strike = 1.0f; p.hardness = 1.0f;
        p.noiseLevel = 0.8f; p.noiseDecay = 300; p.metal = 0.8f; p.pitch = 450; p.filterFreq = 6000; p.filterQ = 1.5f;
        p.fold = 0.3f; p.drive = 0.4f; p.level = -5; });

    // ===================== DRUMS =====================
    add ("Kick", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 50; p.pitchEnv = 30; p.pitchDecay = 35; p.shape = 0.15f; p.toneDecay = 450;
        p.noiseLevel = 0.08f; p.noiseDecay = 25; p.filterFreq = 3000; p.click = 0.35f; p.drive = 0.3f; });
    add ("Punch Kick", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 58; p.pitchEnv = 36; p.pitchDecay = 25; p.shape = 0.35f; p.toneDecay = 280;
        p.noiseLevel = 0.1f; p.noiseDecay = 15; p.filterFreq = 4000; p.click = 0.6f; p.drive = 0.55f; });
    add ("Sub Boom", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 42; p.pitchEnv = 7; p.pitchDecay = 90; p.shape = 0.05f; p.toneDecay = 1400;
        p.click = 0.08f; p.drive = 0.35f; p.level = -1; });
    add ("Snare", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 185; p.pitchEnv = 12; p.pitchDecay = 25; p.shape = 0.1f; p.toneLevel = 0.7f; p.toneDecay = 140;
        p.noiseLevel = 0.9f; p.noiseDecay = 230; p.filterFreq = 2800; p.filterQ = 0.5f; p.click = 0.15f;
        p.drive = 0.25f; p.space = 0.08f; });
    add ("Fat Snare", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 160; p.pitchEnv = 14; p.pitchDecay = 30; p.toneLevel = 0.8f; p.toneDecay = 180;
        p.noiseLevel = 1.0f; p.noiseDecay = 320; p.filterFreq = 2200; p.filterQ = 0.6f; p.filterEnv = 1; p.filterEnvTime = 60;
        p.click = 0.2f; p.drive = 0.45f; p.space = 0.15f; });
    add ("Rimshot", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 420; p.pitchEnv = 10; p.pitchDecay = 8; p.shape = 0.5f; p.fmRatio = 2.3f; p.fmAmount = 0.4f;
        p.fmDecay = 15; p.toneLevel = 0.8f; p.toneDecay = 45; p.noiseLevel = 0.4f; p.noiseDecay = 30;
        p.filterFreq = 3500; p.filterQ = 1.5f; p.click = 0.5f; p.drive = 0.4f; p.level = -3; });
    add ("Clap", "Electronic Drums", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 200; p.filterFreq = 1300; p.filterQ = 1.3f;
        p.repeats = 3; p.repeatGap = 11; p.drive = 0.3f; p.level = -2; p.space = 0.2f; });
    add ("Closed Hat", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 400; p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 55; p.metal = 0.75f;
        p.filterFreq = 9500; p.filterQ = 1.2f; p.drive = 0.1f; p.level = -4; });
    add ("Open Hat", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 400; p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 450; p.metal = 0.75f;
        p.filterFreq = 9000; p.filterQ = 1.0f; p.drive = 0.1f; p.level = -5; });
    add ("Cymbal", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 430; p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 1800; p.metal = 0.55f;
        p.filterFreq = 7500; p.filterQ = 0.7f; p.drive = 0.15f; p.level = -6; p.space = 0.15f; });
    add ("Ride Bell", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 520; p.fmRatio = 2.76f; p.fmAmount = 0.5f; p.fmDecay = 900; p.toneLevel = 0.6f; p.toneDecay = 1400;
        p.noiseLevel = 0.5f; p.noiseDecay = 1500; p.metal = 0.7f; p.filterFreq = 8000; p.level = -7; p.space = 0.1f; });
    add ("Tom", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 110; p.pitchEnv = 12; p.pitchDecay = 60; p.toneDecay = 500; p.noiseLevel = 0.15f;
        p.noiseDecay = 80; p.filterFreq = 1500; p.click = 0.2f; p.drive = 0.3f; p.space = 0.1f; });
    add ("Cowbell", "Electronic Drums", [] (PadParams& p) {
        p.pitch = 560; p.shape = 0.8f; p.fmRatio = 1.48f; p.fmAmount = 0.25f; p.fmDecay = 300; p.toneDecay = 300;
        p.level = -9; });
    add ("Shaker", "Electronic Drums", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 90; p.attack = 15; p.filterFreq = 7000; p.filterQ = 1.5f;
        p.chaos = 0.4f; p.level = -6; });

    // ===================== ELECTRONIC =====================
    add ("Zap", "Electronic", [] (PadParams& p) {
        p.pitch = 110; p.pitchEnv = 48; p.pitchDecay = 70; p.shape = 0.55f; p.toneDecay = 220;
        p.noiseLevel = 0.1f; p.noiseDecay = 40; p.crush = 0.35f; p.drive = 0.4f; p.level = -5; });
    add ("Laser", "Electronic", [] (PadParams& p) {
        p.pitch = 400; p.pitchEnv = 36; p.pitchDecay = 150; p.fmRatio = 0.5f; p.fmAmount = 0.3f; p.fmDecay = 200;
        p.toneDecay = 250; p.space = 0.2f; p.level = -7; });
    add ("Blip", "Electronic", [] (PadParams& p) {
        p.pitch = 1200; p.shape = 0.3f; p.toneDecay = 60; p.crush = 0.2f; p.level = -9; });
    add ("Glitch", "Electronic", [] (PadParams& p) {
        p.pitch = 220; p.pitchEnv = 24; p.pitchDecay = 10; p.shape = 0.9f; p.toneLevel = 0.8f; p.toneDecay = 120;
        p.lfoRate = 45; p.lfoAmp = 1.0f; p.lfoPitch = 12; p.crush = 0.55f; p.noiseLevel = 0.3f; p.noiseDecay = 100;
        p.grain = 0.6f; p.filterFreq = 3000; p.chaos = 0.6f; p.level = -7; });
    add ("Bit Noise", "Electronic", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 250; p.filterFreq = 5000; p.filterQ = 0.6f;
        p.crush = 0.8f; p.lfoRate = 18; p.lfoAmp = 0.8f; p.level = -9; });
    add ("Ratchet", "Electronic", [] (PadParams& p) {
        p.pitch = 300; p.pitchEnv = 20; p.pitchDecay = 15; p.shape = 0.6f; p.toneDecay = 70; p.noiseLevel = 0.4f;
        p.noiseDecay = 50; p.filterFreq = 4000; p.repeats = 5; p.repeatGap = 55; p.crush = 0.25f; p.level = -6; });

    // ===================== HORROR =====================
    add ("Dread Boom", "Horror", [] (PadParams& p) {
        p.pitch = 34; p.pitchEnv = 12; p.pitchDecay = 400; p.shape = 0.1f; p.toneDecay = 3500;
        p.noiseLevel = 0.25f; p.noiseDecay = 2500; p.filterFreq = 300; p.filterQ = 0.7f; p.filterEnv = -2;
        p.filterEnvTime = 1500; p.click = 0.1f; p.drive = 0.5f; p.fold = 0.15f; p.space = 0.5f; });
    add ("Heartbeat", "Horror", [] (PadParams& p) {
        p.pitch = 45; p.pitchEnv = 8; p.pitchDecay = 50; p.toneDecay = 220; p.noiseLevel = 0.3f; p.noiseDecay = 80;
        p.filterFreq = 200; p.repeats = 1; p.repeatGap = 190; p.drive = 0.3f; p.space = 0.15f; p.velSens = 0.5f; });
    add ("Iron Bell", "Horror", [] (PadParams& p) {
        p.pitch = 180; p.fmRatio = 3.47f; p.fmAmount = 0.55f; p.fmDecay = 2500; p.toneDecay = 4000;
        p.noiseLevel = 0.1f; p.noiseDecay = 50; p.metal = 1.0f; p.filterFreq = 3000; p.lfoRate = 4; p.lfoPitch = 0.15f;
        p.space = 0.45f; p.level = -5; });
    add ("Ghost Swell", "Horror", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 1200; p.metal = 0.2f; p.filterFreq = 1800; p.filterQ = 2;
        p.attack = 1800; p.resPitch = 220; p.resFeedback = 0.9f; p.resMix = 0.6f; p.lfoRate = 6; p.lfoFilter = 0.5f;
        p.space = 0.6f; p.level = -4; });
    add ("Bone Crack", "Horror", [] (PadParams& p) {
        p.pitch = 900; p.pitchEnv = 24; p.pitchDecay = 5; p.toneLevel = 0.4f; p.toneDecay = 20;
        p.noiseLevel = 1.0f; p.noiseDecay = 35; p.filterFreq = 2500; p.filterQ = 2.5f; p.grain = 0.7f;
        p.click = 0.8f; p.repeats = 2; p.repeatGap = 18; p.chaos = 0.5f; p.drive = 0.6f; p.level = -3; });
    add ("Chain Rattle", "Horror", [] (PadParams& p) {
        p.pitch = 650; p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 160; p.metal = 0.9f;
        p.filterFreq = 6000; p.filterQ = 2; p.repeats = 5; p.repeatGap = 45; p.chaos = 0.8f; p.space = 0.2f; p.level = -3; });
    add ("Banshee", "Horror", [] (PadParams& p) {
        p.pitch = 700; p.pitchEnv = -12; p.pitchDecay = 600; p.shape = 0.2f; p.fmRatio = 0.5f; p.fmAmount = 0.2f;
        p.fmDecay = 2000; p.toneDecay = 2500; p.attack = 300; p.lfoRate = 6.5f; p.lfoPitch = 1.2f;
        p.resPitch = 700; p.resFeedback = 0.7f; p.resMix = 0.3f; p.noiseLevel = 0.2f; p.noiseDecay = 2000;
        p.filterFreq = 2500; p.filterQ = 3; p.space = 0.6f; p.level = -9; });
    add ("Metal Scrape", "Horror", [] (PadParams& p) {
        p.pitch = 300; p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 1500; p.metal = 0.6f;
        p.filterFreq = 2500; p.filterQ = 6; p.filterEnv = 1.5f; p.filterEnvTime = 1200; p.lfoRate = 11;
        p.lfoFilter = 1.0f; p.lfoAmp = 0.4f; p.resPitch = 140; p.resFeedback = 0.85f; p.resMix = 0.5f;
        p.chaos = 0.5f; p.attack = 80; p.space = 0.35f; p.level = -1; });
    add ("Hellgate Hit", "Horror", [] (PadParams& p) {
        p.pitch = 40; p.pitchEnv = 30; p.pitchDecay = 80; p.shape = 0.4f; p.toneDecay = 1800;
        p.noiseLevel = 0.7f; p.noiseDecay = 900; p.filterFreq = 900; p.filterQ = 0.7f; p.filterEnv = -2;
        p.filterEnvTime = 800; p.click = 0.5f; p.drive = 0.8f; p.fold = 0.5f; p.space = 0.55f; p.level = -3; });
    add ("Cave Drip", "Horror", [] (PadParams& p) {
        p.pitch = 900; p.pitchEnv = -14; p.pitchDecay = 30; p.toneLevel = 0.8f; p.toneDecay = 120;
        p.space = 0.7f; p.level = -6; p.velSens = 0.5f; p.chaos = 0.3f; });
    add ("Creaking Door", "Horror", [] (PadParams& p) {
        p.pitch = 90; p.pitchEnv = -5; p.pitchDecay = 900; p.shape = 0.9f; p.toneDecay = 1200; p.attack = 200;
        p.lfoRate = 22; p.lfoAmp = 0.9f; p.lfoPitch = 2; p.resPitch = 400; p.resFeedback = 0.6f; p.resMix = 0.4f;
        p.chaos = 0.6f; p.space = 0.3f; p.level = -9; });
    add ("Geiger Crackle", "Horror", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 2500; p.grain = 0.97f; p.filterFreq = 4000;
        p.filterQ = 0.6f; p.attack = 400; p.chaos = 0.5f; p.space = 0.2f; p.level = -4; });
    add ("Whisper Breath", "Horror", [] (PadParams& p) {
        p.toneLevel = 0; p.noiseLevel = 1.0f; p.noiseDecay = 1800; p.filterFreq = 3000; p.filterQ = 4;
        p.attack = 900; p.lfoRate = 3; p.lfoFilter = 1.5f; p.lfoAmp = 0.3f; p.filterEnv = -1; p.filterEnvTime = 1500;
        p.space = 0.5f; p.level = -5; });
    add ("Doom Drone", "Horror", [] (PadParams& p) {
        p.pitch = 55; p.shape = 0.5f; p.fmRatio = 1.01f; p.fmAmount = 0.3f; p.fmDecay = 4000; p.toneDecay = 4000;
        p.attack = 50; p.lfoRate = 0.7f; p.lfoPitch = 0.3f; p.resPitch = 55; p.resFeedback = 0.9f; p.resMix = 0.35f;
        p.drive = 0.5f; p.space = 0.5f; p.level = -7; });
    add ("Glass Shard", "Horror", [] (PadParams& p) {
        p.pitch = 2000; p.fmRatio = 3.17f; p.fmAmount = 0.7f; p.fmDecay = 300; p.toneDecay = 500;
        p.noiseLevel = 0.6f; p.noiseDecay = 120; p.metal = 0.5f; p.filterFreq = 9000; p.filterQ = 1;
        p.chaos = 0.5f; p.click = 0.3f; p.space = 0.4f; p.level = -10; });
    add ("Tension Riser", "Horror", [] (PadParams& p) {
        p.pitch = 400; p.pitchEnv = -24; p.pitchDecay = 2500; p.shape = 0.3f; p.toneLevel = 0.5f; p.toneDecay = 600;
        p.attack = 2500; p.noiseLevel = 0.7f; p.noiseDecay = 500; p.filterFreq = 4000; p.filterQ = 2;
        p.filterEnv = -3; p.filterEnvTime = 2500; p.lfoRate = 9; p.lfoAmp = 0.5f; p.space = 0.5f; p.level = -6; });

    return t;
}

inline const std::vector<SoundTemplate>& templates()
{
    static const std::vector<SoundTemplate> t = makeTemplates();
    return t;
}

inline int templateIndex (const char* name)
{
    const auto& t = templates();
    for (size_t i = 0; i < t.size(); ++i)
        if (std::string_view (t[i].name) == name)
            return (int) i;
    return 0;
}

struct KitSlot
{
    const char* sound;
    int note;
    int choke;
    float tune = 0.0f;      // semitones
    float decayMul = 1.0f;
    float levelDb = 0.0f;
};
struct Kit
{
    const char* name;
    const char* category;
    float spaceSize, spaceDark, spaceLevel;   // the room
    KitSlot slots[kNumBasePads];
};

// Standard e-kit / General MIDI layout used by all acoustic kits:
// 36 kick, 38 snare, 40 rimshot, 37 cross-stick, 42/44/46 hats, 48/45/43 toms, 49/57 crashes, 51 ride, 53 bell, 52 china, 55 splash
#define ACOUSTIC_KIT(name, cat, sz, dk, lv, kick, snare, rim, xs, hc, hp, ho, t1, t2, t3, cr, cr2, ride, bell, china, splash, T, D) \
    { name, cat, sz, dk, lv, { { kick, 36, 0, T, D }, { snare, 38, 0, T, D }, { rim, 40, 0, T, D }, { xs, 37, 0, T, D }, \
                               { hc, 42, 1, T, D }, { hp, 44, 1, T, D }, { ho, 46, 1, T, D }, \
                               { t1, 48, 0, T + 2, D }, { t2, 45, 0, T, D }, { t3, 43, 0, T, D }, \
                               { cr, 49, 2, T, D }, { cr2, 57, 3, T - 1.5f, D }, { ride, 51, 0, T, D }, { bell, 53, 0, T, D }, \
                               { china, 52, 0, T, D }, { splash, 55, 0, T, D } } }

inline const std::vector<Kit>& kits()
{
    static const std::vector<Kit> k {
        ACOUSTIC_KIT ("Studio Rock", "Rock", 0.35f, 0.5f, 0.35f,
                      "Rock Kick", "Rock Snare", "Rock Rimshot", "Cross Stick", "Hat Closed", "Hat Pedal", "Hat Open",
                      "Rock Tom", "Rock Tom", "Rock Floor Tom", "Crash", "Crash", "Ride", "Ride Bell (acoustic)", "China", "Splash", 0.0f, 1.0f),
        ACOUSTIC_KIT ("Arena Rock", "Rock", 0.75f, 0.45f, 0.6f,
                      "Rock Kick", "Rock Snare", "Rock Rimshot", "Cross Stick", "Hat Closed", "Hat Pedal", "Hat Open",
                      "Rock Tom", "Rock Tom", "Rock Floor Tom", "Crash", "Crash", "Ride", "Ride Bell (acoustic)", "China", "Splash", -1.5f, 1.3f),
        ACOUSTIC_KIT ("70s Dry Rock", "Rock", 0.2f, 0.8f, 0.2f,
                      "Rock Kick", "Rock Snare", "Rock Rimshot", "Cross Stick", "Hat Closed", "Hat Pedal", "Hat Open",
                      "Rock Tom", "Rock Tom", "Rock Floor Tom", "Crash", "Splash", "Ride", "Ride Bell (acoustic)", "China", "Tambourine", 1.0f, 0.7f),
        ACOUSTIC_KIT ("Jazz Bebop", "Jazz", 0.3f, 0.6f, 0.3f,
                      "Jazz Kick", "Jazz Snare", "Rock Rimshot", "Cross Stick", "Jazz Hat", "Hat Pedal", "Hat Open",
                      "Jazz Tom", "Jazz Tom", "Jazz Floor Tom", "Crash", "Jazz Ride", "Jazz Ride", "Ride Bell (acoustic)", "China", "Splash", 0.0f, 1.0f),
        ACOUSTIC_KIT ("Jazz Brushes", "Jazz", 0.3f, 0.65f, 0.3f,
                      "Jazz Kick", "Brush Tap", "Brush Swirl", "Cross Stick", "Jazz Hat", "Hat Pedal", "Hat Open",
                      "Jazz Tom", "Jazz Tom", "Jazz Floor Tom", "Crash", "Jazz Ride", "Jazz Ride", "Ride Bell (acoustic)", "Splash", "Tambourine", 0.0f, 1.0f),
        ACOUSTIC_KIT ("Metal", "Metal", 0.3f, 0.4f, 0.25f,
                      "Metal Kick", "Metal Snare", "Rock Rimshot", "Cross Stick", "Hat Closed", "Hat Pedal", "Hat Open",
                      "Metal Tom", "Metal Tom", "Metal Floor Tom", "Crash", "Crash", "Ride", "Ride Bell (acoustic)", "China", "Trash Stack", 0.0f, 1.0f),
        ACOUSTIC_KIT ("Doom Metal", "Metal", 0.8f, 0.6f, 0.5f,
                      "Metal Kick", "Metal Snare", "Rock Rimshot", "Cross Stick", "Hat Closed", "Hat Pedal", "Hat Open",
                      "Metal Tom", "Metal Tom", "Metal Floor Tom", "Crash", "China", "Ride", "Ride Bell (acoustic)", "China", "Trash Stack", -3.0f, 1.6f),

        { "Hybrid Kit", "Electronic", 0.55f, 0.5f, 0.6f, {
            { "Kick", 36, 0 },      { "Snare", 38, 0 },      { "Closed Hat", 42, 1 }, { "Open Hat", 46, 1 },
            { "Cymbal", 49, 0 },    { "Sub Boom", 35, 0 },   { "Clap", 39, 0 },       { "Zap", 37, 0 },
            { "Tom", 45, 0 },       { "Rimshot", 40, 0 },    { "Ride Bell", 53, 0 },  { "Cowbell", 56, 0 },
            { "Shaker", 70, 0 },    { "Laser", 60, 0 },      { "Glitch", 61, 0 },     { "Ratchet", 62, 0 } } },
        { "Industrial Kit", "Electronic", 0.5f, 0.4f, 0.5f, {
            { "Punch Kick", 36, 0 },   { "Fat Snare", 38, 0 },  { "Closed Hat", 42, 1 }, { "Open Hat", 46, 1 },
            { "Bit Noise", 49, 0 },    { "Sub Boom", 35, 0 },   { "Clap", 39, 0 },       { "Glitch", 37, 0 },
            { "Laser", 45, 0 },        { "Blip", 40, 0 },       { "Zap", 41, 0 },        { "Metal Scrape", 51, 0 },
            { "Hellgate Hit", 52, 0 }, { "Rimshot", 53, 0 },    { "Ratchet", 54, 0 },    { "Cowbell", 56, 0 } } },
        { "Horror Kit", "Horror", 0.8f, 0.65f, 0.7f, {
            { "Dread Boom", 36, 0 },   { "Bone Crack", 38, 0 },    { "Chain Rattle", 42, 1 }, { "Metal Scrape", 46, 1 },
            { "Ghost Swell", 49, 0 },  { "Heartbeat", 35, 0 },     { "Hellgate Hit", 39, 0 }, { "Glass Shard", 37, 0 },
            { "Cave Drip", 45, 0 },    { "Fat Snare", 40, 0 },     { "Iron Bell", 51, 0 },    { "Creaking Door", 52, 0 },
            { "Whisper Breath", 53, 0 }, { "Banshee", 57, 0 },     { "Geiger Crackle", 55, 0 }, { "Tension Riser", 59, 0 } } },
    };
    return k;
}
#undef ACOUSTIC_KIT

// ---------------------------------------------------------------- articulations and extra pieces (pads 16..31)
// Derived from the kit's own pads, so every kit gets them: the rim of each tom is the same drum hit at the edge,
// a choke is a quiet grab in the crash's choke group (it cuts the crash off), and so on.
struct ExtraPad
{
    const char* suffix;        // added to the base pad's sound name ("" = use 'name' as is)
    const char* name;          // used when suffix is empty
    int base;                  // pad to derive from (-1 = template 'name')
    int note, choke;
    float tune;
    void (*shape) (PadParams&);
};

inline void shapeRim (PadParams& p)
{
    p.strike = 0.95f; p.hardness = 1.0f; p.click = std::max (p.click, 0.35f);
    p.bodyDecay *= 0.75f; p.level += 1.0f;
    p.noiseLevel = std::max (p.noiseLevel, 0.15f); p.filterFreq = 5000.0f; p.noiseDecay = 60.0f;
}
inline void shapeHalfOpen (PadParams& p)  { p.bodyDecay *= 0.4f; p.noiseDecay *= 0.4f; p.toneDecay *= 0.4f; }
inline void shapeFootSplash (PadParams& p){ p.bodyDecay *= 3.0f; p.noiseDecay *= 3.0f; p.toneDecay *= 3.0f; p.hardness *= 0.5f; p.level -= 3.0f; }
inline void shapeChoke (PadParams& p)
{
    p.bodyDecay = 45.0f; p.noiseDecay = 35.0f; p.toneDecay = 35.0f; p.hardness = 0.1f; p.level -= 18.0f; p.space = 0.0f;
}
inline void shapeRideEdge (PadParams& p)  { p.strike = 1.0f; p.bodyDecay *= 1.6f; p.noiseDecay *= 1.6f; p.level += 2.0f; }
inline void shapeCrash3 (PadParams& p)    { p.bodyDecay *= 1.3f; p.strike = std::min (1.0f, p.strike + 0.1f); }
inline void shapeStack (PadParams& p)
{
    p.bodyDecay *= 0.3f; p.noiseDecay *= 0.3f; p.toneDecay *= 0.3f; p.strike = 1.0f; p.metal = std::min (1.0f, p.metal + 0.3f); p.chaos += 0.1f;
}
inline void shapeKick2 (PadParams& p)     { p.chaos += 0.05f; }
inline void shapeSame (PadParams&) {}

inline const ExtraPad& extraPad (int pad)
{
    static const ExtraPad e[kNumPads - kNumBasePads] {
        { " rim", "",                 7, 50, 0,  0.0f, shapeRim },        // 16 tom 1 rim
        { " rim", "",                 8, 47, 0,  0.0f, shapeRim },        // 17 tom 2 rim
        { " rim", "",                 9, 58, 0,  0.0f, shapeRim },        // 18 floor tom rim
        { " half-open", "",           6, 23, 1,  0.0f, shapeHalfOpen },   // 19 hi-hat half-open
        { " foot splash", "",         5, 21, 1,  0.0f, shapeFootSplash }, // 20 hi-hat foot splash
        { " choke", "",              10, 28, 2,  0.0f, shapeChoke },      // 21 crash 1 choke
        { " choke", "",              11, 29, 3,  0.0f, shapeChoke },      // 22 crash 2 choke
        { " edge", "",               12, 59, 0,  0.0f, shapeRideEdge },   // 23 ride edge (crash ride)
        { " 3", "",                  10, 31, 0,  2.5f, shapeCrash3 },     // 24 crash 3
        { " 2", "",                  15, 32, 0,  3.0f, shapeSame },       // 25 splash 2
        { "", "Stack",               14, 34, 0,  2.0f, shapeStack },      // 26 stack
        { "", "Cowbell",             -1, 56, 0,  0.0f, shapeSame },       // 27 cowbell
        { "", "Tambourine",          -1, 54, 0,  0.0f, shapeSame },       // 28 tambourine
        { " 2", "",                   0, 35, 0,  0.0f, shapeKick2 },      // 29 kick 2 (double pedal)
        { " 2", "",                   9, 41, 0, -3.0f, shapeSame },       // 30 floor tom 2
        { " 2 rim", "",               9, 33, 0, -3.0f, shapeRim },        // 31 floor tom 2 rim
    };
    return e[pad - kNumBasePads];
}

inline PadParams basePad (int kit, int pad);

// Electronic and horror kits lay their pads out their own way: their extra pads are the acoustic
// articulations of the first kit, a real kit to layer with (on notes that don't clash with theirs).
inline bool isAcousticKit (int kit)
{
    const std::string_view c (kits()[(size_t) kit].category);
    return c == "Rock" || c == "Jazz" || c == "Metal";
}

inline PadParams kitPad (int kit, int pad)
{
    if (pad >= kNumBasePads)
    {
        const auto& x = extraPad (pad);
        const auto& k = kits()[(size_t) kit];
        const int from = isAcousticKit (kit) ? kit : 0;
        PadParams p = x.base >= 0 ? basePad (from, x.base) : templates()[(size_t) templateIndex (x.name)].params;
        p.note = x.note;
        for (const auto& s : k.slots)   // in kits with their own note map, never share a note with a main pad
            if (s.note == x.note) { p.note = 72 + (pad - kNumBasePads); break; }
        p.choke = x.choke;
        const float m = std::exp2 (x.tune / 12.0f);
        p.pitch *= m; p.bodyTune *= m; p.resPitch *= m;
        x.shape (p);
        p.bus = defaultBus (pad);
        return p;
    }
    auto p = basePad (kit, pad);
    p.bus = defaultBus (pad);
    return p;
}

inline std::string kitPadName (int kit, int pad)
{
    if (pad < kNumBasePads)
        return kits()[(size_t) kit].slots[pad].sound;
    const auto& x = extraPad (pad);
    if (x.base < 0 || x.suffix[0] == 0)
        return x.name;
    return std::string (kits()[(size_t) (isAcousticKit (kit) ? kit : 0)].slots[x.base].sound) + x.suffix;
}

inline PadParams basePad (int kit, int pad)
{
    const auto& slot = kits()[(size_t) kit].slots[pad];
    PadParams p = templates()[(size_t) templateIndex (slot.sound)].params;
    p.note = slot.note;
    p.choke = slot.choke;
    const float m = std::exp2 (slot.tune / 12.0f);
    p.pitch *= m; p.bodyTune *= m;
    p.toneDecay *= slot.decayMul; p.noiseDecay *= slot.decayMul; p.bodyDecay *= slot.decayMul;
    p.level += slot.levelDb;
    return p;
}
} // namespace perc
