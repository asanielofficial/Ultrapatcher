#pragma once

// The starting point of the open-source plugin index. Licences and releases are
// refreshed from GitHub in the Library window; these entries are best effort.

namespace library
{
inline const char* bundledIndexJson()
{
    return
R"JSON({
"version": 1,
"entries": [
{
"id": "surge-xt",
"name": "Surge XT",
"vendor": "Surge Synth Team",
"library": "Surge XT",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "surge-synthesizer/surge",
"homepage": "https://surge-synthesizer.github.io",
"description": "Hybrid synthesizer with wavetables, FM and a large effects section.",
"source": "Open-source CLAP list",
"formats": [
"CLAP",
"VST3",
"LV2",
"AU"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth",
"wavetable",
"fx"
],
"stars": 0
},
{
"id": "cardinal",
"name": "Cardinal",
"vendor": "DISTRHO",
"library": "Cardinal",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "DISTRHO/Cardinal",
"homepage": "",
"description": "Virtual modular synthesizer plugin based on VCV Rack.",
"source": "Open-source CLAP list",
"formats": [
"CLAP",
"VST3",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"modular",
"synth",
"fx"
],
"stars": 0
},
{
"id": "dexed",
"name": "Dexed",
"vendor": "Digital Suburban",
"library": "Dexed",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "asb2m10/dexed",
"homepage": "",
"description": "DX7-compatible FM synthesizer.",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"fm",
"synth"
],
"stars": 0
},
{
"id": "odin2",
"name": "Odin 2",
"vendor": "TheWaveWarden",
"library": "Odin2",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "TheWaveWarden/odin2",
"homepage": "",
"description": "Semi-modular polyphonic synthesizer.",
"source": "GitHub releases",
"formats": [
"VST3",
"LV2",
"AU"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth",
"polyphonic"
],
"stars": 0
},
{
"id": "helm",
"name": "Helm",
"vendor": "Matt Tytel",
"library": "Helm",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "mtytel/helm",
"homepage": "",
"description": "Polyphonic synthesizer with a modulation matrix.",
"source": "GitHub releases",
"formats": [
"VST3",
"LV2",
"AU"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth"
],
"stars": 0
},
{
"id": "zynaddsubfx",
"name": "ZynAddSubFX",
"vendor": "Mark McCurry",
"library": "ZynAddSubFX",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-2.0",
"repo": "zynaddsubfx/zynaddsubfx",
"homepage": "",
"description": "Additive, subtractive and pad synthesis with a rich effects chain.",
"source": "GitHub releases",
"formats": [
"LV2",
"VST3"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth",
"additive"
],
"stars": 0
},
{
"id": "geonkick",
"name": "Geonkick",
"vendor": "Iurie Nistor",
"library": "Geonkick",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "Geonkick-Synthesizer/geonkick",
"homepage": "",
"description": "Kick drum synthesizer.",
"source": "GitHub releases",
"formats": [
"LV2",
"VST3"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"drums",
"synth"
],
"stars": 0
},
{
"id": "sfizz",
"name": "sfizz",
"vendor": "SFZ Tools",
"library": "sfizz",
"kind": "Instrument",
"category": "Sampler",
"licence": "BSD-2-Clause",
"repo": "sfztools/sfizz",
"homepage": "",
"description": "SFZ sampler.",
"source": "GitHub releases",
"formats": [
"CLAP",
"VST3",
"LV2",
"AU"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"sampler",
"sfz"
],
"stars": 0
},
{
"id": "dragonfly-reverb",
"name": "Dragonfly Reverb",
"vendor": "Michael Willis",
"library": "Dragonfly Reverb",
"kind": "Effect",
"category": "Reverb",
"licence": "GPL-3.0",
"repo": "michaelwillis/dragonfly-reverb",
"homepage": "",
"description": "Hall, room, plate and early-reflections reverbs.",
"source": "GitHub releases",
"formats": [
"VST3",
"LV2",
"CLAP"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"reverb"
],
"stars": 0
},
{
"id": "lsp-plugins",
"name": "LSP Plugins",
"vendor": "Linux Studio Plugins",
"library": "LSP Plugins",
"kind": "Effect",
"category": "Dynamics",
"licence": "LGPL-3.0",
"repo": "lsp-plugins/lsp-plugins",
"homepage": "https://lsp-plug.in",
"description": "A large collection of compressors, EQs, delays, analyzers and more.",
"source": "LV2/LADSPA collections",
"formats": [
"CLAP",
"VST3",
"LV2",
"LADSPA"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"collection",
"eq",
"dynamics"
],
"stars": 0
},
{
"id": "calf",
"name": "Calf Studio Gear",
"vendor": "Calf Studio Gear",
"library": "Calf",
"kind": "Effect",
"category": "Dynamics",
"licence": "LGPL-2.1",
"repo": "calf-studio-gear/calf",
"homepage": "https://calf-studio-gear.org",
"description": "Effects and instruments for Linux: compressors, sidechain tools, crossovers and more.",
"source": "LV2/LADSPA collections",
"formats": [
"LV2",
"LADSPA"
],
"platforms": [
"linux"
],
"tags": [
"collection",
"sidechain"
],
"stars": 0
},
{
"id": "x42-meters",
"name": "x42 meters",
"vendor": "Robin Gareus",
"library": "x42",
"kind": "Effect",
"category": "Analyzer",
"licence": "GPL-2.0",
"repo": "x42/meters.lv2",
"homepage": "https://x42-plugins.com",
"description": "Audio meters and analyzers (EBU R128, K-meter, spectrum).",
"source": "LV2/LADSPA collections",
"formats": [
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"meter",
"analyzer"
],
"stars": 0
},
{
"id": "x42-fil4",
"name": "x42 fil4",
"vendor": "Robin Gareus",
"library": "x42",
"kind": "Effect",
"category": "EQ / Filter",
"licence": "GPL-2.0",
"repo": "x42/fil4.lv2",
"homepage": "https://x42-plugins.com",
"description": "Four-band parametric equalizer.",
"source": "LV2/LADSPA collections",
"formats": [
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"eq"
],
"stars": 0
},
{
"id": "zam-plugins",
"name": "ZamAudio plugins",
"vendor": "Damien Zammit",
"library": "ZamAudio",
"kind": "Effect",
"category": "Dynamics",
"licence": "GPL-2.0",
"repo": "zamaudio/zam-plugins",
"homepage": "",
"description": "Compressors, EQs, delays and a wide range of utilities.",
"source": "LV2/LADSPA collections",
"formats": [
"LV2",
"VST3",
"CLAP",
"LADSPA"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"collection",
"dynamics"
],
"stars": 0
},
{
"id": "ladspa-pack-caps",
"name": "CAPS (Windows and macOS build)",
"vendor": "Tim Goetze",
"library": "CAPS",
"kind": "Effect",
"category": "Other",
"licence": "GPL-3.0-or-later",
"repo": "asanielofficial/Ultrapatcher",
"releaseTag": "ladspa-pack",
"homepage": "http://quitte.de/dsp/caps.html",
"description": "The C* Audio Plugin Suite: guitar amps and pedals, reverbs, compressors, EQs, phasers and more. Built for Windows and macOS by this project, since upstream ships it for Linux only.",
"source": "LV2/LADSPA collections",
"formats": [
"LADSPA"
],
"platforms": [
"windows",
"macos"
],
"tags": [
"collection",
"ladspa",
"amp",
"reverb"
],
"stars": 0
},
{
"id": "swh-plugins",
"name": "SWH plugins",
"vendor": "Steve Harris",
"library": "SWH",
"kind": "Effect",
"category": "Other",
"licence": "GPL-2.0",
"repo": "swh/ladspa",
"homepage": "http://plugin.org.uk/",
"description": "The classic LADSPA collection of effects and generators.",
"source": "LV2/LADSPA collections",
"formats": [
"LADSPA"
],
"platforms": [
"linux"
],
"tags": [
"collection",
"ladspa"
],
"stars": 0
},
{
"id": "tap-plugins",
"name": "TAP plugins",
"vendor": "Tom Szilagyi",
"library": "TAP",
"kind": "Effect",
"category": "Other",
"licence": "GPL-2.0",
"repo": "tomszilagyi/tap-plugins",
"homepage": "",
"description": "Tom's Audio Processing LADSPA plugins: reverb, delay, EQ and more.",
"source": "LV2/LADSPA collections",
"formats": [
"LADSPA",
"LV2"
],
"platforms": [
"linux"
],
"tags": [
"collection",
"ladspa"
],
"stars": 0
},
{
"id": "wolf-shaper",
"name": "Wolf Shaper",
"vendor": "Patrick Desaulniers",
"library": "Wolf",
"kind": "Effect",
"category": "Distortion",
"licence": "GPL-3.0",
"repo": "wolf-plugins/wolf-shaper",
"homepage": "",
"description": "Waveshaper with a graph editor.",
"source": "GitHub releases",
"formats": [
"LV2",
"VST3",
"CLAP"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"distortion",
"waveshaper"
],
"stars": 0
},
{
"id": "chow-tape",
"name": "CHOW Tape Model",
"vendor": "Chowdhury DSP",
"library": "ChowDSP",
"kind": "Effect",
"category": "Distortion",
"licence": "GPL-3.0",
"repo": "jatinchowdhury18/AnalogTapeModel",
"homepage": "",
"description": "Physical model of an analog tape machine.",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2",
"CLAP"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"tape",
"saturation"
],
"stars": 0
},
{
"id": "chow-matrix",
"name": "ChowMatrix",
"vendor": "Chowdhury DSP",
"library": "ChowDSP",
"kind": "Effect",
"category": "Delay",
"licence": "GPL-3.0",
"repo": "Chowdhury-DSP/ChowMatrix",
"homepage": "",
"description": "Spatial delay effect with a graph of delay lines.",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2",
"CLAP"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"delay"
],
"stars": 0
},
{
"id": "airwindows",
"name": "Airwindows",
"vendor": "Chris Johnson",
"library": "Airwindows",
"kind": "Effect",
"category": "Other",
"licence": "MIT",
"repo": "airwindows/airwindows",
"homepage": "https://www.airwindows.com",
"description": "Hundreds of small, characterful effects.",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"collection"
],
"stars": 0
},
{
"id": "ysfx",
"name": "ysfx",
"vendor": "Jean Pierre Cimalando",
"library": "ysfx",
"kind": "Effect",
"category": "Other",
"licence": "Apache-2.0",
"repo": "jpcima/ysfx",
"homepage": "",
"description": "Hosts JSFX effects and instruments.",
"source": "GitHub releases",
"formats": [
"VST3",
"CLAP",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"jsfx",
"scripting"
],
"stars": 0
},
{
"id": "ob-xd",
"name": "OB-Xd",
"vendor": "reales",
"library": "OB-Xd",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "reales/OB-Xd",
"homepage": "",
"description": "Oberheim-style polyphonic analog synth emulation.",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth",
"analog"
],
"stars": 0
},
{
"id": "vital",
"name": "Vital",
"vendor": "Matt Tytel",
"library": "Vital",
"kind": "Instrument",
"category": "Synth",
"licence": "GPL-3.0",
"repo": "mtytel/vital",
"homepage": "https://vital.audio",
"description": "Spectral warping wavetable synth (source is GPL; binaries come from vital.audio).",
"source": "GitHub releases",
"formats": [
"VST3",
"AU",
"LV2"
],
"platforms": [
"windows",
"macos",
"linux"
],
"tags": [
"synth",
"wavetable"
],
"stars": 0
}
]
}
)JSON";
}
}
