"""Builds the SomaticPulse user manual as a PDF.

    pip install reportlab
    python3 docs/make_manual.py

Writes SomaticPulse-Manual.pdf next to this script, using interface.png from
the same directory for the screenshot in section 2.
"""

import os

from reportlab.lib import colors
from reportlab.lib.enums import TA_JUSTIFY, TA_CENTER, TA_LEFT
from reportlab.lib.pagesizes import LETTER
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.units import inch
from reportlab.platypus import (BaseDocTemplate, Frame, Image, KeepTogether,
                                NextPageTemplate, PageBreak, PageTemplate,
                                Paragraph, Spacer, Table, TableStyle)

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "SomaticPulse-Manual.pdf")
UI = os.path.join(HERE, "interface.png")

INK      = colors.HexColor("#15202E")
BODY     = colors.HexColor("#2A3444")
MUTED    = colors.HexColor("#5C6A7D")
CYAN     = colors.HexColor("#0E7C99")
VIOLET   = colors.HexColor("#5A45C4")
RULE     = colors.HexColor("#D3DAE3")
BAND     = colors.HexColor("#F1F5F9")
WARNBG   = colors.HexColor("#FDF3F3")
WARNEDGE = colors.HexColor("#D9534F")
NOTEBG   = colors.HexColor("#F3F8FB")

PAGE_W, PAGE_H = LETTER
MARGIN = 0.85 * inch

ss = getSampleStyleSheet()

def style(name, **kw):
    base = kw.pop("parent", ss["BodyText"])
    return ParagraphStyle(name, parent=base, **kw)

S = {
    "cover_title": style("cover_title", parent=ss["Title"], fontName="Helvetica-Bold",
                         fontSize=40, leading=44, textColor=INK, alignment=TA_LEFT,
                         spaceAfter=6),
    "cover_sub": style("cover_sub", fontName="Helvetica", fontSize=14, leading=20,
                       textColor=MUTED, alignment=TA_LEFT, spaceAfter=0),
    "cover_meta": style("cover_meta", fontName="Helvetica", fontSize=9.5, leading=15,
                        textColor=MUTED, alignment=TA_LEFT),
    "h1": style("h1", fontName="Helvetica-Bold", fontSize=19, leading=23, textColor=INK,
                spaceBefore=4, spaceAfter=10),
    "h2": style("h2", fontName="Helvetica-Bold", fontSize=12.5, leading=16, textColor=CYAN,
                spaceBefore=15, spaceAfter=5),
    "h3": style("h3", fontName="Helvetica-Bold", fontSize=10.5, leading=14, textColor=INK,
                spaceBefore=11, spaceAfter=3),
    "body": style("body", fontName="Helvetica", fontSize=9.6, leading=14.4, textColor=BODY,
                  alignment=TA_JUSTIFY, spaceAfter=8),
    "bullet": style("bullet", fontName="Helvetica", fontSize=9.6, leading=14.2, textColor=BODY,
                    leftIndent=14, bulletIndent=3, spaceAfter=4),
    "step": style("step", fontName="Helvetica", fontSize=9.6, leading=14.2, textColor=BODY,
                  leftIndent=18, bulletIndent=3, spaceAfter=4),
    "cell": style("cell", fontName="Helvetica", fontSize=8.3, leading=11.2, textColor=BODY),
    "cellb": style("cellb", fontName="Helvetica-Bold", fontSize=8.3, leading=11.2, textColor=INK),
    "cellh": style("cellh", fontName="Helvetica-Bold", fontSize=8.2, leading=11,
                   textColor=colors.white),
    "mono": style("mono", fontName="Courier", fontSize=8.4, leading=12, textColor=INK),
    "note": style("note", fontName="Helvetica", fontSize=9.2, leading=13.4, textColor=BODY,
                  alignment=TA_JUSTIFY),
    "caption": style("caption", fontName="Helvetica-Oblique", fontSize=8.3, leading=11.5,
                     textColor=MUTED, alignment=TA_CENTER, spaceBefore=5),
    "toc": style("toc", fontName="Helvetica", fontSize=10, leading=17, textColor=BODY),
}


def P(text, s="body"):
    return Paragraph(text, S[s])


def bullets(items, s="bullet"):
    return [Paragraph(t, S[s], bulletText="•") for t in items]


def steps(items):
    return [Paragraph(t, S["step"], bulletText=f"{i}.") for i, t in enumerate(items, 1)]


def callout(title, text, flavour="note"):
    bg, edge = (NOTEBG, CYAN) if flavour == "note" else (WARNBG, WARNEDGE)
    inner = [Paragraph(f"<b>{title}</b>", S["note"]), Spacer(1, 3), Paragraph(text, S["note"])]
    t = Table([[inner]], colWidths=[PAGE_W - 2 * MARGIN])
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), bg),
        ("LINEBEFORE", (0, 0), (0, -1), 2.4, edge),
        ("LEFTPADDING", (0, 0), (-1, -1), 10),
        ("RIGHTPADDING", (0, 0), (-1, -1), 10),
        ("TOPPADDING", (0, 0), (-1, -1), 8),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 8),
    ]))
    return [t, Spacer(1, 10)]


def table(header, rows, widths, align_right=()):
    data = [[Paragraph(h, S["cellh"]) for h in header]]
    for r in rows:
        data.append([Paragraph(c, S["cellb"] if i == 0 else S["cell"]) for i, c in enumerate(r)])

    t = Table(data, colWidths=widths, repeatRows=1, hAlign="LEFT")
    cmds = [
        ("BACKGROUND", (0, 0), (-1, 0), INK),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 6),
        ("RIGHTPADDING", (0, 0), (-1, -1), 6),
        ("TOPPADDING", (0, 0), (-1, -1), 5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, RULE),
        ("LINEBELOW", (0, 0), (-1, 0), 0, colors.white),
    ]
    for i in range(1, len(data)):
        if i % 2 == 0:
            cmds.append(("BACKGROUND", (0, i), (-1, i), BAND))
    for col in align_right:
        cmds.append(("ALIGN", (col, 1), (col, -1), "RIGHT"))
    t.setStyle(TableStyle(cmds))
    return [t, Spacer(1, 12)]


# --------------------------------------------------------------------------
def cover_page(canvas, doc):
    canvas.saveState()
    canvas.setFillColor(INK)
    canvas.rect(0, PAGE_H - 2.05 * inch, PAGE_W, 2.05 * inch, stroke=0, fill=1)
    canvas.setFillColor(CYAN)
    canvas.rect(0, PAGE_H - 2.17 * inch, PAGE_W, 0.12 * inch, stroke=0, fill=1)
    canvas.setFillColor(colors.white)
    canvas.setFont("Helvetica-Bold", 30)
    canvas.drawString(MARGIN, PAGE_H - 1.25 * inch, "SOMATICPULSE")
    canvas.setFont("Helvetica", 11.5)
    canvas.setFillColor(colors.HexColor("#9FB4CC"))
    canvas.drawString(MARGIN, PAGE_H - 1.62 * inch,
                      "Psychoacoustic resonance engine  ·  VST3 / AU / Standalone")
    canvas.setFont("Helvetica", 8.5)
    canvas.setFillColor(MUTED)
    canvas.drawCentredString(PAGE_W / 2, 0.55 * inch,
                             "SomaticPulse is an audio plug-in. It is not a medical device.")
    canvas.restoreState()


def body_page(canvas, doc):
    canvas.saveState()
    canvas.setStrokeColor(RULE)
    canvas.setLineWidth(0.5)
    canvas.line(MARGIN, PAGE_H - 0.62 * inch, PAGE_W - MARGIN, PAGE_H - 0.62 * inch)
    canvas.setFont("Helvetica", 7.8)
    canvas.setFillColor(MUTED)
    canvas.drawString(MARGIN, PAGE_H - 0.55 * inch, "SOMATICPULSE  ·  USER MANUAL")
    canvas.drawRightString(PAGE_W - MARGIN, PAGE_H - 0.55 * inch, "Version 1.1")
    canvas.line(MARGIN, 0.68 * inch, PAGE_W - MARGIN, 0.68 * inch)
    canvas.setFont("Helvetica", 8.2)
    canvas.drawRightString(PAGE_W - MARGIN, 0.5 * inch, str(canvas.getPageNumber()))
    canvas.drawString(MARGIN, 0.5 * inch, "Not a medical device")
    canvas.restoreState()


doc = BaseDocTemplate(OUT, pagesize=LETTER,
                      leftMargin=MARGIN, rightMargin=MARGIN,
                      topMargin=MARGIN, bottomMargin=0.95 * inch,
                      title="SomaticPulse User Manual",
                      author="Somatic Audio",
                      subject="Operating manual for the SomaticPulse audio plug-in")

cover_frame = Frame(MARGIN, 0.9 * inch, PAGE_W - 2 * MARGIN, PAGE_H - 3.1 * inch, id="cover")
body_frame = Frame(MARGIN, 0.95 * inch, PAGE_W - 2 * MARGIN, PAGE_H - 1.75 * inch, id="body")

doc.addPageTemplates([
    PageTemplate(id="Cover", frames=[cover_frame], onPage=cover_page),
    PageTemplate(id="Body", frames=[body_frame], onPage=body_page),
])

W = PAGE_W - 2 * MARGIN
story = []

# ===========================================================  COVER
story += [
    Spacer(1, 0.25 * inch),
    P("User manual", "cover_sub"),
    Spacer(1, 0.1 * inch),
    P("SomaticPulse layers a binaural sub-oscillator, a rhythmic pulse, a harmonic resonator "
      "and a band-limited tactile send underneath whatever is already playing. It is built to "
      "sit under a mix without muddying the low end or collapsing when the room sums to mono, "
      "to drive a tactile transducer from a second output so the pulse can be felt as well as "
      "heard, and to voice the result for the system it will actually be played on - monitors, "
      "headphones, a shaker, a phone, or a car with factory door speakers.", "body"),
    Spacer(1, 0.12 * inch),
]

story += callout(
    "What this plug-in is, and is not",
    "SomaticPulse is an audio plug-in. It produces sound, and through a second output bus it "
    "produces signal for a tactile transducer. <b>It is not a medical device, it does not deliver "
    "clinical acoustic or shockwave therapy, and it does not treat anything.</b> Clinical devices "
    "in that space apply mechanical energy directly to tissue at ultrasonic frequencies through a "
    "handheld applicator. A plug-in is capped at half the session sample rate and cannot do that, "
    "so nothing here attempts to imitate one. Use it as what it is: a sound design and listening "
    "tool.", "warn")

story += [
    Spacer(1, 0.05 * inch),
    P("<b>Contents</b>", "h3"),
]

TOC = [
    ("1", "Installing SomaticPulse"),
    ("2", "The interface at a glance"),
    ("3", "How the signal flows"),
    ("4", "Beat modes: binaural, monaural, isochronic"),
    ("5", "Parameter reference"),
    ("6", "The tactile output"),
    ("7", "Speaker projection"),
    ("8", "The session clock and ramp"),
    ("9", "Reading the meters"),
    ("10", "Factory presets"),
    ("11", "Use cases, step by step"),
    ("12", "Keeping the mix safe"),
    ("13", "Automation, presets and saved state"),
    ("14", "Troubleshooting"),
    ("A", "Specifications and measured behaviour"),
]
toc_rows = [[n, t] for n, t in TOC]
tt = Table(toc_rows, colWidths=[0.45 * inch, W - 0.45 * inch], hAlign="LEFT")
tt.setStyle(TableStyle([
    ("FONT", (0, 0), (0, -1), "Helvetica-Bold", 9.5),
    ("FONT", (1, 0), (1, -1), "Helvetica", 9.5),
    ("TEXTCOLOR", (0, 0), (0, -1), CYAN),
    ("TEXTCOLOR", (1, 0), (1, -1), BODY),
    ("BOTTOMPADDING", (0, 0), (-1, -1), 3.5),
    ("TOPPADDING", (0, 0), (-1, -1), 3.5),
    ("LEFTPADDING", (0, 0), (-1, -1), 0),
]))
story += [tt, NextPageTemplate("Body"), PageBreak()]

# ===========================================================  1 INSTALL
story += [P("1  Installing SomaticPulse", "h1")]
story += [P("SomaticPulse builds as a VST3 and a Standalone application on every platform, and "
            "additionally as an Audio Unit on macOS. A plug-in binary is platform-specific: a build "
            "made on one operating system will not load on another.", "body")]

story += [P("Prebuilt downloads", "h2"),
          P("Every push to the project rebuilds all three platforms in continuous integration and "
            "attaches the results to the run. Open the repository's <b>Actions</b> tab, click the most "
            "recent <i>Build plugin</i> run, and download the artifact for your platform from the "
            "<b>Artifacts</b> section at the bottom of the page. You need to be signed in to GitHub; "
            "artifact downloads are not public links.", "body")]

story += table(
    ["Artifact", "Contains"],
    [["SomaticPulse-Windows-VST3", "SomaticPulse.vst3 and the standalone .exe"],
     ["SomaticPulse-macOS-VST3-AU",
      "SomaticPulse.vst3, SomaticPulse.component and the standalone .app, universal arm64 and x86_64"],
     ["SomaticPulse-Linux-VST3", "SomaticPulse.vst3 and the standalone binary"]],
    [2.5 * inch, W - 2.5 * inch])

story += [P("Where the files go", "h2")]
story += table(
    ["Platform", "VST3 location", "Note"],
    [["Windows", "C:\\Program Files\\Common Files\\VST3",
      "Needs administrator rights. %LOCALAPPDATA%\\Programs\\Common\\VST3 works per-user instead."],
     ["macOS", "~/Library/Audio/Plug-Ins/VST3",
      "Audio Units go in ~/Library/Audio/Plug-Ins/Components."],
     ["Linux", "~/.vst3", "Or /usr/lib/vst3 for all users."]],
    [0.85 * inch, 2.35 * inch, W - 3.2 * inch])

story += [P("SomaticPulse.vst3 is a <b>folder</b>, not a single file. That is normal for the VST3 "
            "format; copy the whole folder, and do not go looking inside it for a .dll.", "body")]

story += callout(
    "macOS: clear the quarantine flag first",
    "CI builds are unsigned, so macOS quarantines them on download and the plug-in silently fails to "
    "load. Run this once after copying:<br/><br/>"
    "<font face='Courier'>xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SomaticPulse.vst3</font>")

story += [P("Scanning it in FL Studio", "h2")]
story += steps([
    "Run the standalone build first. If its window opens and you hear the sub, the binary is good and "
    "anything that goes wrong afterwards is a host-side issue.",
    "In FL Studio: <b>Options &gt; Manage plugins</b>.",
    "Check that the folder you used appears under <b>Plugin search paths</b>, and add it if not.",
    "Tick <b>Verify plugins</b>. This matters on a re-install: without it FL reuses its cached entry "
    "and you keep testing the old binary. It is the most common reason a rebuilt plug-in appears not "
    "to have changed.",
    "Click <b>Find installed plugins</b>.",
    "SomaticPulse appears under <b>Effects</b>, by <i>Somatic Audio</i>, categorised as Fx / "
    "Modulation / Spatial. Click the star to favourite it.",
])

story += [P("Building from source", "h2"),
          Paragraph("cmake -S . -B build -DCMAKE_BUILD_TYPE=Release<br/>"
                    "cmake --build build --config Release", S["mono"]),
          Spacer(1, 8),
          P("JUCE 8.0.15 is fetched automatically. Pass <font face='Courier'>-DJUCE_DIR=/path/to/JUCE</font> "
            "to use a checkout you already have. On Linux you also need the ALSA, FreeType, "
            "Fontconfig, X11 and OpenGL development packages; the README lists the exact apt line. "
            "Artefacts land under <font face='Courier'>build/SomaticPulse_artefacts/Release/</font>.", "body")]


# ===========================================================  2 INTERFACE
story += [PageBreak(), P("2  The interface at a glance", "h1")]
story += [P("The design size is 920 by 940, and the window opens at 85 % of that so it fits a "
            "1080p screen once the host's own chrome is counted. It resizes with a locked aspect "
            "ratio, so everything scales together: drag the bottom-right corner, or resize the "
            "plug-in window in your host.", "body")]

img = Image(UI, width=W, height=W * 799.0 / 782.0)
story += [img, P("The full interface, running as the Standalone build.", "caption"), Spacer(1, 10)]

story += table(
    ["Region", "What lives there"],
    [["Top bar",
      "Preset selector, Headphones and Limiter switches, and the Output and Ceiling sliders. These "
      "are the controls that apply to everything downstream."],
     ["Centre display",
      "A vectorscope on the left and the pulse trace on the right, with the Correlation, Peak and "
      "Pulse readouts above them."],
     ["Binaural Core",
      "The generated sub: carrier, beat offset, level, warmth, waveform and beat mode, with a strip "
      "showing where the carrier sits relative to how the body reads vibration."],
     ["Somatic Pulse",
      "The modulator: rate or tempo division, shape, and three independent depths."],
     ["Resonance",
      "Parallel resonant bands on a base frequency and its harmonics, plus the micro-detune."],
     ["Phase &amp; Mix",
      "Ducking, the mono-maker corner, and the dry/wet balance for the processed audio."],
     ["Session",
      "Session length, fade, the optional ramp, a Restart button, and the elapsed and loudness readouts."],
     ["Tactile Out",
      "The second output bus: enable, routing, level and the band-pass corners, plus whether the host "
      "has actually given the plug-in that bus."],
     ["Speaker Projection",
      "Voicing for the playback system: the target selector, harmonic restoration, the rattle notch, "
      "and a readout of the protective high-pass the chosen target applies."]],
    [1.3 * inch, W - 1.3 * inch])


# ===========================================================  3 SIGNAL FLOW
story += [P("3  How the signal flows", "h1")]
story += [P("Knowing the order explains most of what the controls do to each other.", "body")]

flow = [
    ("Pulse", "The LFO runs first and produces a pair of values between 0 and 1, one per channel. "
              "A value of 1 means untouched and 0 means fully attenuated, so a depth of zero really "
              "is no modulation."),
    ("Ducking", "The envelope follower listens to the <b>dry</b> input, before anything is added. "
                "It has to: if it listened to the output, the generated sub would duck itself and "
                "the loop would pump."),
    ("Audio processing", "The incoming audio is modulated by Depth: Audio, micro-detuned if Tuning "
                         "Shift is on, then fed through the resonant bands, which are added back on "
                         "top of it."),
    ("Dry/Wet", "Balances the <i>processed</i> audio against the dry audio. It does not touch the "
                "generated sub, which has its own level control including an off position."),
    ("Sub", "The oscillator is rendered, scaled by Depth: Sub, by the duck gain and by the session "
            "envelope, and added to the mix."),
    ("Projection", "The finished mix is voiced for the playback system: a protective high-pass, "
                   "restored harmonics for drivers that cannot reach the fundamental, and the "
                   "rattle notch. It runs before the output stage so the added harmonics are "
                   "inside the limiter rather than sailing past it."),
    ("Output stage", "A Linkwitz-Riley crossover splits the signal, the low band is summed to mono "
                     "unless Headphone Mode is on, a 5 Hz filter removes any DC, then the output "
                     "gain and the soft ceiling are applied."),
    ("Tactile send", "The finished signal is band-passed into the transducer's range and written to "
                     "the second output bus."),
    ("Metering", "The vectorscope shows what the engine produced; the loudness meter measures what "
                 "actually leaves the main bus."),
]
story += table(["Stage", "What happens"],
               [[a, b] for a, b in flow],
               [1.15 * inch, W - 1.15 * inch])

# ===========================================================  4 BEAT MODES
story += [P("4  Beat modes: binaural, monaural, isochronic", "h1")]
story += [P("This is the single most important choice in the plug-in, because the three modes are "
            "not flavours of the same thing. They put the beat in different places, and only two of "
            "them survive a loudspeaker or a transducer.", "body")]

story += table(
    ["Mode", "How the beat is made", "Where it works"],
    [["Binaural",
      "A different frequency in each ear: the carrier minus half the offset on the left, plus half on "
      "the right. Each channel on its own is a steady tone with no amplitude modulation at all. The "
      "beat is produced neurally from hearing the two separately.",
      "Headphones only."],
     ["Monaural",
      "Both carriers are summed into both channels, so the beat is ordinary acoustic amplitude "
      "modulation present in the signal itself. The two channels are identical.",
      "Anywhere, including a single speaker or transducer. Immune to anything downstream that sums "
      "to mono."],
     ["Isochronic",
      "One carrier, gated on and off at the beat rate by a raised-cosine envelope that reaches zero.",
      "Anywhere, and the strongest of the three through a transducer because the whole envelope "
      "moves."]],
    [0.85 * inch, 3.0 * inch, W - 3.85 * inch])

story += callout(
    "A common claim, corrected",
    "Summing a binaural pair to mono does <b>not</b> cancel the beat. Two carriers a few hertz apart, "
    "added together, beat acoustically at the difference frequency. What summing removes is the "
    "<i>dichotic</i> presentation: both ears now receive the same signal, so the effect stops being "
    "the neural one a binaural beat is chosen for and becomes ordinary amplitude modulation.<br/><br/>"
    "The real reason to pick Monaural or Isochronic is narrower and more practical. In Binaural mode "
    "a single channel carries no modulation whatsoever, so one transducer fed one channel reproduces "
    "a steady tone and no pulse. Measured in the project's own test harness: 0.00 modulation cycles "
    "per second in Binaural, against 8.5 and 8.0 for the other two at an 8 Hz setting.")

# ===========================================================  5 PARAMETERS
story += [P("5  Parameter reference", "h1")]
story += [P("Every control below is a host-automatable parameter and is saved with the project. "
            "Where a range is described as skewed, the knob gives more travel to the lower part of "
            "the range, where the useful settings are. Every audible parameter is smoothed over "
            "20 ms, so automation glides rather than clicks.", "body")]

CW = [1.35 * inch, 1.35 * inch, 0.72 * inch, W - 3.42 * inch]

story += [P("Top bar", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Headphones", "On / Off", "Off",
     "Bypasses the mono-maker so the low band keeps its stereo difference. Turn it on for binaural "
     "listening on headphones; leave it off for anything played on speakers."],
    ["Limiter", "On / Off", "On",
     "A tanh soft ceiling. Asymptotic, so the output cannot exceed the ceiling, and smooth, so there "
     "is no hard edge to generate harsh harmonics."],
    ["Output", "-24 to +12 dB", "0 dB", "Final gain, applied before the ceiling."],
    ["Ceiling", "-12 to 0 dB", "-0.3 dB", "The level the limiter asymptotes toward."],
], CW)

story += [P("Binaural Core", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Sub Oscillator", "On / Off", "On", "Mutes the generated layer entirely when off."],
    ["Carrier", "30 to 528 Hz, skewed", "111 Hz",
     "The centre frequency of the generated tone. The strip beneath marks SUB, BODY, PEAK and HI "
     "zones, described below."],
    ["Beat", "0 to 40 Hz, skewed", "6 Hz",
     "The offset between the two carriers, split symmetrically: the left sits at carrier minus half "
     "this, the right at carrier plus half. In Isochronic mode it becomes the gate rate instead."],
    ["Beat Mode", "Binaural / Monaural / Isochronic", "Binaural", "See section 4."],
    ["Waveform", "Sine / Triangle", "Sine",
     "Triangle is additive with four odd harmonics, so it cannot alias at any carrier setting."],
    ["Warmth", "0 to 100 %", "0 %",
     "Blended tanh saturation, peak-normalised so turning it up thickens the tone without also "
     "raising the level. At 0 the signal passes through bit for bit."],
    ["Level", "-60 (off) to +6 dB", "-12 dB",
     "Output level of the generated sub. At the bottom of the range it reads -inf and is silent."],
], CW)

story += [P("Quick-snap buttons", "h3")]
story += [P("Two strips of one-touch values sit under the Carrier and Beat knobs. They write "
            "straight to the same parameter the knob does, so there is one value and nothing for a "
            "host to replay out of order; the button matching the current setting lights up. "
            "Carrier offers <b>40</b> (Gamma), <b>111</b> (cell regeneration), <b>174</b>, "
            "<b>285</b>, <b>432</b>, <b>444</b> and <b>528</b> Hz. Beat offers the brainwave bands: "
            "<b>Delta</b> 2.5 Hz, <b>Theta</b> 6 Hz, <b>Alpha</b> 10 Hz, <b>Beta</b> 20 Hz and "
            "<b>Gamma</b> 40 Hz.", "body")]

story += [P("The carrier strip", "h3")]
story += [P("The thin bar under the Carrier and Beat knobs is a log-scaled map of where the body "
            "reads vibration, with a marker showing the current setting. Fingertip vibrotactile "
            "sensitivity peaks near 250 Hz through the Pacinian channel, which spans roughly 65 to "
            "400 Hz; a bench study of consumer vibrators measured them between 43 and 148 Hz. The "
            "zones are: <b>SUB</b> 30-60 Hz, felt as pressure and movement more than vibration; "
            "<b>BODY</b> 60-150 Hz, where most handheld devices sit; <b>PEAK</b> 150-400 Hz, around "
            "the sensitivity maximum; <b>HI</b> above 400 Hz, where the sensation thins into tone.", "body")]

story += [P("Somatic Pulse", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Pulse", "On / Off", "On", "Master switch for the modulator."],
    ["Sync", "On / Off", "Off", "Follows the host tempo instead of the free-running rate."],
    ["Rate", "0.05 to 30 Hz, skewed", "6 Hz",
     "Free-running rate. Below 1 Hz the readout switches to cycles per minute, because that is how "
     "breath rates are expressed: 0.0917 Hz reads as 5.5/min."],
    ["Division", "1/1, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/32", "1/4",
     "Cycle length in musical time when Sync is on. At 120 BPM, 1/4 is 2 Hz."],
    ["Shape", "Sine / Smooth Pulse / Triangle / Double-Thump", "Sine",
     "Smooth Pulse is a square with its corners rounded by tanh, so it has the flat tops of a gate "
     "without an edge that clicks. Double-Thump is a cardiac lub-dub: a strong first beat, a softer "
     "second at 60 % amplitude, then a long rest."],
    ["Depth: Sub", "0 to 100 %", "50 %", "How much the pulse modulates the generated sub."],
    ["Depth: Audio", "0 to 100 %", "0 %", "How much it modulates the incoming audio."],
    ["Depth: Filter", "0 to 100 %", "0 %",
     "How much it sweeps the resonator's bands. Floored at a quarter of the base frequency, because "
     "sweeping a high-Q band to DC simply makes it disappear."],
    ["Spread", "0 to 180 deg", "0 deg",
     "Phase offset applied to the right channel's pulse, for a rocking rather than pumping motion."],
], CW)

story += [P("Resonance", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Resonate", "On / Off", "On", "Master switch for the resonant bands and the detune."],
    ["Base", "100 to 1000 Hz, skewed", "444 Hz", "Frequency of the first band."],
    ["Q", "4 to 24", "8",
     "Band sharpness. These are zero-delay-feedback state-variable filters, so they keep their "
     "tuning at high Q where a naive biquad would drift sharp."],
    ["Harmonics", "1 to 4", "3",
     "How many bands run in parallel, on the base frequency and its multiples. Output is normalised "
     "by the count, so changing it alters timbre rather than level."],
    ["Amount", "0 to 100 %", "0 %",
     "How much of the resonant content is added back. At 0 the filters are bypassed entirely."],
    ["Retune", "On / Off", "Off", "Enables the micro-detune stage."],
    ["Detune", "-31.77 to +15.67 cents", "0",
     "A tuning alignment, not a pitch shifter. The endpoints are the exact offsets from A4 = 440 Hz "
     "to 432 Hz and to 444 Hz. Implemented as a fractional delay with two crossfaded read heads, "
     "which stays clean only across a few tens of cents, hence the deliberately small range."],
], CW)

story += [P("Phase &amp; Mix", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Duck Sub To Track", "On / Off", "Off",
     "Pulls the generated sub down when the incoming track gets loud, so a kick and a synthesised "
     "sub do not simply add together and clip."],
    ["Amount", "0 to 100 %", "50 %",
     "Duck depth. Scaled so that a -6 dBFS peak is enough to duck fully at 100 %."],
    ["Attack", "1 to 100 ms, skewed", "10 ms", "How fast the ducker reacts."],
    ["Release", "20 to 1000 ms, skewed", "150 ms", "How fast the sub comes back."],
    ["Mono Below", "60 to 200 Hz", "120 Hz",
     "Corner of the 4th-order Linkwitz-Riley crossover whose low band is summed to mono. LR4 is used "
     "because its two bands reconstruct flat, where a Butterworth pair would leave a +3 dB bump."],
    ["Dry/Wet", "0 to 100 %", "100 %",
     "Balance between processed and dry incoming audio. At 0 the track passes through untouched and "
     "only the generated sub is added."],
], CW)

story += [P("Speaker Projection", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Voice For Playback System", "On / Off", "Off",
     "Master switch. Off is a true bypass, not a neutral setting: the whole stage is skipped."],
    ["Playback System",
     "Headphones / Studio Monitors / Car System / Tactile Transducer / Phone / Laptop",
     "Studio Monitors",
     "Sets the protective high-pass corner and where the restored harmonics begin. The readout "
     "beside the switch shows the corner in force."],
    ["Restore Harmonics", "0 to 100 %", "0 %",
     "How much of the generated harmonic series is mixed in. See section 7."],
    ["Rattle Notch", "30 to 200 Hz, skewed", "70 Hz",
     "Centre of the narrow dip that tames panel and trim buzz."],
    ["Notch Depth", "-18 to 0 dB", "0 dB",
     "Depth of that dip. At 0 the filter is skipped entirely rather than run at unity."],
], CW)

story += [P("Session", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Length (min)", "0 (Off) to 60 min", "Off",
     "Session duration. At 0 the clock is disabled and nothing fades."],
    ["Fade", "0 to 50 %", "10 %",
     "Proportion of the session spent fading in, and again fading out."],
    ["Ramp Over Session", "On / Off", "Off", "Enables the targets below."],
    ["Beat Target", "0 to 40 Hz, skewed", "4 Hz",
     "The beat offset interpolates from its own setting to this across the session."],
    ["Pulse Target", "0.05 to 30 Hz, skewed", "1 Hz", "The pulse rate does the same."],
    ["Restart", "Button", "-",
     "Starts the clock again from zero. Starting the host transport, or locating backwards, does "
     "the same thing."],
], CW)

story += [P("Tactile Out", "h2")]
story += table(["Control", "Range", "Default", "What it does"], [
    ["Tactile Send", "On / Off", "Off", "Feeds the second output bus."],
    ["Routing", "Audio + Tactile / Tactile Only", "Audio + Tactile",
     "Tactile Only mutes the main bus. It is ignored unless a second bus actually exists, so "
     "selecting it in a host without one cannot silence the plug-in for no visible reason."],
    ["Level", "-60 (off) to +12 dB", "-6 dB", "Level of the tactile feed, independent of the main output."],
    ["High-Pass", "5 to 80 Hz", "20 Hz",
     "Keeps sub-audio excursion out of the voice coil, where cone travel is largest and useful "
     "output smallest."],
    ["Low-Pass", "40 to 200 Hz", "120 Hz",
     "Keeps midrange out of a driver that cannot turn it into motion."],
], CW)


# ===========================================================  6 TACTILE
story += [P("6  The tactile output", "h1")]
story += [P("A tactile transducer, sometimes called a bass shaker, is a driver with no cone. Bolted "
            "to a chair, a bed frame or a platform, it turns low-frequency signal into movement you "
            "feel rather than hear. It is the one route by which an audio plug-in can produce real "
            "mechanical vibration, which is why SomaticPulse has a dedicated output for it rather "
            "than expecting you to split the main mix.", "body")]

story += [P("Why it is band-limited", "h2")]
story += [P("A transducer is not a speaker. Published usable ranges run roughly 5 to 200 Hz: a "
            "ButtKicker BK-LFE is rated 5-200 Hz with a 9 Hz resonance, an AuraSound AST-2B is rated "
            "20-80 Hz, a Clark Synthesis TST209 reaches 15-800 Hz. Their own amplifiers low-pass "
            "somewhere between 40 and 160 Hz. Content above that band does not become vibration; it "
            "becomes voice-coil heat and mechanical noise. The send is therefore a real band-pass, "
            "defaulting to 20-120 Hz, and you should narrow it to whatever your driver is rated for.", "body")]

story += [P("Getting the bus from your host", "h2")]
story += [P("The second bus is <b>disabled by default</b>, so hosts that cannot route a second "
            "output still see an ordinary stereo effect. You have to ask for it:", "body")]
story += steps([
    "In FL Studio, open the plug-in wrapper's <b>Processing</b> tab and raise the output count.",
    "Route that extra output to the interface channel feeding your transducer amplifier.",
    "Turn <b>Tactile Send</b> on in the plug-in.",
    "Check the readout at the bottom of the Tactile card. It says <i>Connected</i> once the host has "
    "actually handed the bus over, and <i>Not routed</i> until then, so you can tell at a glance "
    "whether step 1 worked.",
])

story += callout(
    "Set the level with the amplifier, not just the plug-in",
    "Start with the plug-in's Tactile Level low and the transducer amplifier low, then bring the "
    "amplifier up. A transducer can be driven to damage with signal you cannot hear, and the audible "
    "cue that normally stops you from over-driving something is absent by design.")

# ===========================================================  7 PROJECTION
story += [P("7  Speaker projection", "h1")]
story += [P("A 45 Hz sub is a different object on each system it is played on, and the differences "
            "are not a matter of taste. Headphones reproduce the fundamental directly. A nearfield "
            "monitor reproduces most of it. A factory car door speaker reproduces almost none of "
            "it, and what it cannot turn into sound it turns into cone excursion and panel buzz. A "
            "phone has no output at all below about 120 Hz. This stage voices the finished mix for "
            "whichever of those it is going to.", "body")]

story += [P("What the target selector does", "h2")]
story += [P("Choosing a playback system sets one thing directly: the corner of a protective "
            "high-pass. Content below what the target can reproduce is not quiet, it is expensive - "
            "it eats excursion, pushes the driver into distortion, and on a car door it is exactly "
            "what rattles the trim. The corner comes from the target rather than from a second "
            "knob, so there is no control that can disagree with it.", "body")]

story += table(["Playback system", "High-pass", "Why"], [
    ["Headphones", "15 Hz", "Reproduce everything; the filter only stops DC and infrasonic rumble."],
    ["Studio Monitors", "30 Hz", "A typical nearfield is honest to about 40 Hz and useless below 30."],
    ["Car System", "45 Hz",
     "Factory door speakers roll off hard under 60 Hz. Below 45 is excursion and trim buzz, not sound."],
    ["Tactile Transducer", "10 Hz", "A shaker wants the lowest content there is; take only DC."],
    ["Phone / Laptop", "120 Hz",
     "Nothing exists below that, and asking for it makes the driver distort what is above it."],
], [1.5 * inch, 0.8 * inch, W - 2.3 * inch])

story += [P("Harmonic restoration, or how a door speaker plays 45 Hz", "h2")]
story += [P("Given the harmonics of a tone, the ear perceives a pitch at a fundamental that is not "
            "physically present. That is the missing-fundamental effect, and it is what lets a sub "
            "survive on a system that cannot reproduce it. The stage generates a distorted copy of "
            "the low band - tanh for the odd harmonics, full-wave rectification for the even ones - "
            "then filters that copy's own fundamental back out and mixes in what remains. A door "
            "speaker that cannot move air at 45 Hz reproduces 90 and 135 Hz perfectly well, and the "
            "listener hears the 45.", "body")]
story += [P("Measured: with a 50 Hz tone and the control at 100 %, the second harmonic rises from "
            "nothing to 0.051 and the third to 0.041, analysed over a whole number of cycles so "
            "nothing leaks between bins.", "body")]

story += [P("The rattle notch", "h2")]
story += [P("Panel and trim buzz is narrow-band and sits where the enclosure resonates, typically "
            "between 50 and 90 Hz in a car. A surgical dip there stops the buzz and leaves the rest "
            "of the low end intact. It is a trade worth making: a resonance you cannot hear past is "
            "worse than 6 dB less of one note. Find the frequency by ear with the depth at maximum, "
            "then back the depth off to the least that stops the rattle.", "body")]

story += callout(
    "Projection is a destination, not an improvement",
    "This stage makes a mix survive one system by giving something up on the others. Voicing for a "
    "phone high-passes at 120 Hz, which on headphones simply deletes the sub you came for. Set the "
    "target to the system you are actually checking on, and switch the stage off when you are "
    "mixing rather than auditioning.")

# ===========================================================  8 SESSION
story += [P("8  The session clock and ramp", "h1")]
story += [P("Set <b>Length</b> above zero and the generated and processed content fades in, holds, "
            "and fades out, then stops. The dry signal is deliberately untouched throughout: a track "
            "should not fade out because the session did.", "body")]
story += [P("<b>Fade</b> is a percentage of the whole session spent on each fade, so a 12-minute "
            "session at 10 % gives a 72-second fade in and the same out. The clock restarts when you "
            "start the host transport, when you locate backwards, when you change the length, and "
            "when you press <b>Restart</b>. <b>Elapsed</b> in the Session card shows where you are.", "body")]
story += [P("With <b>Ramp Over Session</b> on, the beat offset and the pulse rate interpolate from "
            "their knob settings to the two target values across the session. Both the start values "
            "and the targets stay editable while it runs.", "body")]

# ===========================================================  8 METERS
story += [P("9  Reading the meters", "h1")]
story += table(["Readout", "Where", "What it tells you"], [
    ["Vectorscope", "Centre display, left",
     "Incoming frames rotated 45 degrees, so a mono-compatible signal draws a vertical line and "
     "anything that cancels on summing spreads sideways. It shows what the engine produced, so it "
     "keeps working in Tactile Only mode where the main bus is silent by design."],
    ["Correlation", "Centre display",
     "+1 means the channels are identical, 0 uncorrelated, -1 fully cancelling when summed. Above "
     "about +0.5 the low end is safe on a mono system. It turns violet below 0.4 and red below 0."],
    ["Peak", "Centre display", "Sample peak of the main output, with a short decay. Turns red above -0.1 dBFS."],
    ["Pulse", "Centre display", "The LFO's current value, 1 meaning untouched."],
    ["Pulse trace", "Centre display, right", "Four seconds of LFO history, newest on the right."],
    ["Elapsed", "Session card", "Position in the session, as mm:ss of mm:ss. Reads Off when the clock is disabled."],
    ["LUFS-M", "Session card",
     "Momentary loudness, K-weighted, over a 400 ms window. A peak meter says nothing about sitting "
     "under something for fifteen minutes; this does."],
    ["MAX", "Session card", "The loudest 400 ms window since the meter was last reset."],
], [0.95 * inch, 1.15 * inch, W - 2.1 * inch])

story += callout(
    "About the loudness figure",
    "LUFS-M here uses the ITU-R BS.1770 K-weighting filter pair followed by a 400 ms mean square. It "
    "is built from the standard's analog parameters rather than its tabulated 48 kHz coefficients, "
    "and there is no integrated measurement and no gating, so it is not a certified BS.1770 meter. "
    "It is accurate enough to answer the question it exists for: is this too loud to sit under for a "
    "quarter of an hour. Measured against a -20 dBFS 997 Hz tone it reads -20.26 LUFS-M.")


# ===========================================================  9 PRESETS
story += [P("10  Factory presets", "h1")]
story += [P("Nine presets ship with the plug-in, selectable from the top bar or from the host's "
            "own program list. Every preset writes every parameter, so loading one never depends on "
            "what was loaded before it.", "body")]

story += table(["Preset", "What it is for", "Notable settings"], [
    ["444Hz Somatic Sub Bed",
     "A general-purpose bed under a track. Binaural, gently ducked, with the resonator working at "
     "444 Hz on the incoming audio.",
     "Carrier 111 Hz, beat 6 Hz, retune +15.67 cents, duck 40 %"],
    ["528Hz Heart Resonance",
     "Slower and more organic, pulsing at a resting heart rate with the cardiac shape.",
     "Carrier 132 Hz, beat 8 Hz, Double-Thump at 1.2 Hz (72 bpm)"],
    ["Deep Tissue Pulse",
     "Built for a transducer and a room rather than headphones. Isochronic, tactile send on, and a "
     "ten-minute session with fades.",
     "Carrier 111 Hz, isochronic 10 Hz, tactile 20-120 Hz, session 10 min"],
    ["R&amp;B Pad Glue (432Hz Shift)",
     "Width and glue under pads. The carrier deliberately sits above the crossover so the beat "
     "survives mono-summing.",
     "Carrier 216 Hz, tempo-synced 1/8, retune -31.77 cents, Mono Below 140 Hz"],
    ["Sub-Bass Ducking Pulse",
     "Pure low-end reinforcement that steps out of the way of the kick.",
     "Carrier 40 Hz, duck 85 % with a 5 ms attack, synced 1/4"],
    ["Pure Binaural Theta Drift",
     "The binaural layer and nothing else: dry/wet at 0 leaves the track completely untouched. "
     "Ramps down over a quarter of an hour.",
     "Carrier 174 Hz, beat 10 Hz ramping to 4 Hz, headphones on, session 15 min"],
    ["Breath Pace 5.5/min",
     "A breathing pace rather than a beat. Monaural, so it works on speakers.",
     "Pulse 0.0917 Hz (5.5/min), carrier 108 Hz, session 12 min"],
    ["Tactile Body Bed",
     "Transducer-first: the carrier sits in the band every shaker reproduces and the audible layer "
     "stays low so the felt part leads. Voiced for a transducer.",
     "Carrier 55 Hz, isochronic 8 Hz, tactile 20-90 Hz at -3 dB"],
    ["Car System Translation",
     "For a factory car system. The carrier sits where a door speaker can actually move, restored "
     "harmonics supply the octave below it, and a notch removes the band that makes trim buzz.",
     "Carrier 82.5 Hz, monaural 6 Hz, harmonics 65 %, notch 72 Hz at -9 dB"],
], [1.45 * inch, 2.6 * inch, W - 4.05 * inch])

story += [PageBreak()]

# ===========================================================  10 USE CASES
story += [P("11  Use cases, step by step", "h1")]

def recipe(title, intro, body_steps, tail=None):
    out = [P(title, "h2"), P(intro, "body")]
    out += steps(body_steps)
    if tail:
        out += [Spacer(1, 4), P(tail, "body")]
    # A recipe split across a page break is much harder to follow than one
    # that starts a little lower down the page.
    return [KeepTogether(out)]

story += recipe(
    "A. Weight under a beat, without mud",
    "The everyday case: a track needs low-end body, but the kick is already busy down there.",
    ["Put SomaticPulse on the <b>mixer insert</b> the track routes to, not the master. On an insert "
     "the ducker hears that track's own kick; on the master it hears everything and pumps.",
     "Load <b>Sub-Bass Ducking Pulse</b>.",
     "Set <b>Carrier</b> to a sub-octave of your key: 111 Hz suits A-based material, 132 Hz suits C.",
     "Raise <b>Level</b> until you feel it, then back off 3 dB.",
     "Turn on <b>Duck Sub To Track</b> and set <b>Amount</b> so the sub steps aside for each kick. "
     "Shorten <b>Attack</b> if the first transient of the kick sounds crowded.",
     "Leave <b>Headphones</b> off and watch <b>Correlation</b>. Above +0.5 the low end is mono-safe."])

story += recipe(
    "B. A binaural listening session on headphones",
    "The only configuration in which a true binaural beat exists.",
    ["Load <b>Pure Binaural Theta Drift</b>. Dry/Wet is 0, so whatever is playing is untouched and "
     "only the generated layer is added.",
     "Confirm <b>Beat Mode</b> is Binaural and <b>Headphones</b> is on. Headphone Mode bypasses the "
     "mono-maker, which would otherwise convert the effect into ordinary amplitude modulation.",
     "Set <b>Beat</b> to the rate you want and <b>Carrier</b> somewhere it is comfortable to hear "
     "for a long time; 150-200 Hz is easier on the ears than 40 Hz for a long session.",
     "Set <b>Length</b> and leave <b>Ramp</b> on to glide from a faster beat to a slower one.",
     "Check <b>MAX</b> in the Session card after a few minutes. If it is climbing past about "
     "-20 LUFS, turn the output down: this is going to run for a quarter of an hour."])

story += recipe(
    "C. The same thing in a room, on speakers",
    "Binaural does nothing useful here, so the mode has to change.",
    ["Start from <b>Deep Tissue Pulse</b>, or set <b>Beat Mode</b> to <b>Isochronic</b> yourself.",
     "Turn <b>Headphones</b> off so the mono-maker protects the low end.",
     "Raise <b>Depth: Sub</b> until the pulse is clear. Isochronic gating reaches zero, so the "
     "modulation is much more obvious than a binaural setting at the same depth.",
     "Use <b>Smooth Pulse</b> if you want flat tops without the click a square would give."])

story += recipe(
    "D. Driving a tactile transducer",
    "Felt rather than heard. See section 6 for the wiring detail.",
    ["Enable the plug-in's second output in your host and route it to the transducer amplifier.",
     "Turn <b>Tactile Send</b> on and confirm the card reads <i>Connected</i>.",
     "Set <b>High-Pass</b> and <b>Low-Pass</b> to the band your driver is rated for. 20-80 Hz suits "
     "a small shaker; 20-120 Hz suits a larger one.",
     "Choose <b>Isochronic</b> and put the <b>Carrier</b> in the BODY zone, 60-150 Hz, so the driver "
     "is being asked for something it can actually move.",
     "Bring the transducer amplifier up slowly from zero, with the plug-in's <b>Level</b> low.",
     "Use <b>Tactile Only</b> if you want the felt layer with no added sound at all."])

story += recipe(
    "E. Pacing breath rather than beats",
    "Resonance-frequency breathing sits near 0.1 Hz, about six breaths a minute, with individual "
    "rates between 4.5 and 7.0 and 5.5 the most common. The pulse rate reaches down to 0.05 Hz for "
    "exactly this.",
    ["Load <b>Breath Pace 5.5/min</b>.",
     "Adjust <b>Rate</b> to your own comfortable pace. Below 1 Hz the readout is in cycles per "
     "minute, so you can dial 6.0/min directly.",
     "<b>Depth: Sub</b> sets how pronounced the swell is; <b>Sine</b> is the smoothest shape for this.",
     "Set a <b>Length</b> so the session ends on its own rather than running until you stop it."])

story += recipe(
    "F. Aligning a track to 432 or 444 Hz",
    "A tuning alignment of a few tens of cents, not a pitch shifter.",
    ["Turn <b>Resonate</b> on and <b>Retune</b> on.",
     "Set <b>Detune</b> to -31.77 for A = 432 Hz, or +15.67 for A = 444 Hz. Those are the exact "
     "offsets from A = 440 Hz and are the endpoints of the range.",
     "Set <b>Dry/Wet</b> to 100 % so the shifted signal is what you hear.",
     "If you want the named frequency emphasised as well as the tuning moved, set <b>Base</b> to it "
     "and raise <b>Amount</b> to 25-40 %."])

story += recipe(
    "G. Sound design: rhythmic texture under a stem",
    "Nothing to do with entrainment; the modulator is a perfectly good tremolo and filter sweep.",
    ["Turn <b>Sync</b> on and pick a <b>Division</b>.",
     "Raise <b>Depth: Audio</b> for tremolo on the incoming material, and <b>Depth: Filter</b> to "
     "sweep the resonant bands with it.",
     "Push <b>Q</b> to 14 or higher and <b>Harmonics</b> to 4 for a vocal, formant-like character.",
     "Set <b>Spread</b> to 90-150 degrees so the two channels rock against each other instead of "
     "pumping together."])


# ===========================================================  11 MIX SAFETY
story += [P("12  Keeping the mix safe", "h1")]
story += [P("Three things in this plug-in can quietly wreck a mix if they are left unwatched. Each "
            "has a control and a readout.", "body")]

story += [P("Mono compatibility", "h3"),
          P("Anything that lives in the stereo difference disappears when a club system, a phone "
            "speaker or a mono bus sums the channels. The <b>Mono Below</b> crossover sums the low "
            "band for you, and <b>Correlation</b> tells you whether it worked. If you need the "
            "stereo difference preserved, that is what <b>Headphones</b> is for, and you accept that "
            "the result is not mono-safe.", "body")]

story += [P("Level and exposure", "h3"),
          P("The limiter stops overs, but it says nothing about how loud the material has been for "
            "how long. <b>LUFS-M</b> and <b>MAX</b> do. For something playing under a mix for ten or "
            "fifteen minutes, keep an eye on MAX rather than Peak.", "body")]

story += [P("Low-frequency energy you cannot hear", "h3"),
          P("A 40 Hz carrier is inaudible on laptop speakers and perfectly capable of overloading a "
            "club sub or a transducer. The DC blocker removes anything below about 5 Hz, and the "
            "tactile high-pass protects the driver, but the level itself is your call. Check on "
            "headphones or a sub before deciding the plug-in is doing nothing.", "body")]

# ===========================================================  12 AUTOMATION
story += [P("13  Automation, presets and saved state", "h1")]
story += bullets([
    "<b>Everything is automatable.</b> All 43 controls are host parameters. In FL Studio, "
    "right-click a knob and choose <i>Create automation clip</i>.",
    "<b>Presets appear as host programs.</b> The top-bar selector and your host's own program list "
    "are the same thing, so a preset change can be recorded.",
    "<b>State is saved with the project.</b> Settings are stored as XML with a version stamp. A "
    "state saved by a newer build than the one loading it is rejected rather than half-applied, "
    "because applying whichever parameters happened to match and defaulting the rest is worse than "
    "leaving the plug-in as it is.",
    "<b>Parameter IDs are stable.</b> Automation lanes survive updates; new controls are added, "
    "never renamed.",
])

# ===========================================================  13 TROUBLESHOOTING
story += [P("14  Troubleshooting", "h1")]
story += table(["Symptom", "Cause and fix"], [
    ["The plug-in does not appear after scanning",
     "Tick <b>Verify plugins</b> and rescan; FL caches its plug-in list. Check the install folder is "
     "in the search paths. The build is 64-bit only, and FL keeps a separate 32-bit list."],
    ["It loads but makes no sound",
     "Check <b>Level</b> is above -60, and remember a 40-60 Hz carrier is genuinely inaudible on "
     "laptop speakers. Raise <b>Carrier</b> to about 150 Hz to confirm it is alive, then put it back."],
    ["No beat on speakers",
     "Binaural beats exist only on headphones. Switch <b>Beat Mode</b> to Monaural or Isochronic."],
    ["The beat vanishes when I check in mono",
     "The mono-maker is summing the band the carrier is in. Raise <b>Carrier</b> above the "
     "<b>Mono Below</b> corner, or use a non-binaural mode."],
    ["The Tactile card says Not routed",
     "The host has not given the plug-in its second output bus. See section 6; in FL this is the "
     "wrapper's Processing tab."],
    ["Nothing comes out at all",
     "Check <b>Routing</b> is not set to Tactile Only, and that the session clock has not run out: "
     "<b>Elapsed</b> shows where you are, and <b>Restart</b> starts it again."],
    ["The sub pumps or breathes oddly",
     "Ducking with a long release on busy material. Shorten <b>Release</b> or lower <b>Amount</b>."],
    ["macOS refuses to load it",
     "Unsigned build under quarantine. Run the xattr command in section 1."],
    ["A rebuilt version behaves like the old one",
     "FL is using its cached scan. Rescan with <b>Verify plugins</b> ticked."],
], [1.85 * inch, W - 1.85 * inch])

story += [PageBreak()]

# ===========================================================  APPENDIX
story += [P("Appendix A  Specifications and measured behaviour", "h1")]

story += table(["Item", "Value"], [
    ["Formats", "VST3 and Standalone on all platforms; Audio Unit additionally on macOS"],
    ["Framework", "JUCE 8.0.15, C++20, CMake"],
    ["Channels", "Mono or stereo main bus; optional second stereo bus for the tactile send"],
    ["Parameters", "48, all host-automatable"],
    ["Factory presets", "9"],
    ["Latency", "None reported; no lookahead and no oversampling"],
    ["Real-time safety", "No heap allocation, no locks and no blocking calls in the audio callback"],
    ["Smoothing", "20 ms linear ramp on every audible parameter"],
    ["Editor", "920 x 940 at design size, opening at 85 % of it, resizable with a locked aspect ratio"],
], [1.5 * inch, W - 1.5 * inch])

story += [P("Measured behaviour", "h2")]
story += [P("The project ships an offline harness that drives the real processor through its public "
            "parameter interface and measures what comes out. It runs in continuous integration on "
            "every push, and a regression fails the build. These are the figures from the current "
            "release, not estimates.", "body")]

story += table(["Check", "Measured"], [
    ["Binaural split at carrier 200 Hz, beat 10 Hz", "Left 195.000 Hz, right 205.000 Hz, beat 10.000 Hz"],
    ["Modulation in a single channel, Binaural", "0.00 cycles/s"],
    ["Modulation in a single channel, Monaural", "8.50 cycles/s at an 8 Hz setting"],
    ["Modulation in a single channel, Isochronic", "8.00 cycles/s at an 8 Hz setting"],
    ["Monaural channel correlation", "1.0000"],
    ["Mono-maker, side signal below the corner", "0.469 RMS falling to 0.004"],
    ["Soft ceiling under a +12 dB overdrive", "Peak -0.300 dBFS against a -0.3 dB setting"],
    ["Ducking under loud material", "Sub RMS 0.177 falling to 0.023, unchanged in the gaps"],
    ["Tempo sync, 1/4 at 120 BPM", "2.000 Hz"],
    ["Pulse rate floor", "0.050 Hz, that is 3.0 cycles per minute"],
    ["A 0.25 Hz pulse", "15.25 cycles per minute against 15 expected"],
    ["Session envelope", "Fades in, then 0.000000 RMS after the clock runs out"],
    ["Tactile band-pass", "50 Hz passes at 0.322 RMS; 600 Hz rejected to 0.013, about 27 dB down"],
    ["Tactile Only routing", "Main bus 0.000000 RMS, tactile bus 0.322 RMS"],
    ["Loudness meter against a -20 dBFS 997 Hz tone", "-20.26 LUFS-M"],
    ["Protective high-pass, Phone / Laptop target", "40 Hz attenuated by 19.2 dB"],
    ["Harmonic restoration from a 50 Hz tone",
     "Second harmonic 0.051 and third 0.041, from nothing"],
    ["Rattle notch set to -12 dB", "-12.00 dB at the notch frequency"],
    ["Projection switched off", "Bit-for-bit bypass"],
    ["All nine factory presets", "Finite output, peaks between -9.3 and -3.6 dBFS"],
    ["State round-trip", "Values restored exactly"],
], [2.9 * inch, W - 2.9 * inch])

story += [P("Acknowledged limits", "h2")]
story += bullets([
    "The loudness meter is a K-weighted momentary measurement, not a certified BS.1770 meter: no "
    "integrated value and no gating.",
    "Micro-detune stays clean across a few tens of cents only. That is why the range is small.",
    "Multi-output support varies between hosts. Where a host cannot provide the second bus, the "
    "tactile features are inert and the card says so.",
    "CI builds are unsigned. Windows SmartScreen may warn on the standalone executable, and macOS "
    "quarantines the downloads.",
    "This manual describes behaviour that was measured on Linux and compiled on Windows, macOS and "
    "Linux. It has not been through a listening test in FL Studio by its author.",
])

story += [Spacer(1, 14)]
story += callout(
    "One more time, because it matters",
    "SomaticPulse makes sound and vibration. Any claim about what sound or vibration does to a body "
    "belongs to whoever makes it, not to this plug-in, and nothing in this manual should be read as "
    "one. If you are considering this alongside a clinical treatment, that is a conversation for a "
    "clinician.", "warn")

doc.build(story)
print("built", OUT)
