"""T-005: figure of one measured block, before and after the low-pass filter.

Run:  python scripts/fir_figure.py
Reads docs/figures/t005-fir-snapshot.csv and writes docs/figures/t005-fir.svg (standard library only).
With PyMuPDF in the Python environment it also renders the PNG next to it.
"""
import cmath
import math
import pathlib
import sys

sys.dont_write_bytecode = True
import fir_design

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / "docs" / "figures" / "t005-fir-snapshot.csv"
OUT = ROOT / "docs" / "figures" / "t005-fir.svg"
FS = fir_design.FS
DELAY = (fir_design.TAPS - 1) // 2
N = 1024
FIRST = fir_design.TAPS + 1                 # first output that goes into the FFT, as in the firmware
BLUE, RED, AMBER, GREY = "#0072B2", "#C62828", "#A66F00", "#555555"
WIDTH, HEIGHT = 1100, 900
svg = []


def text(x, y, s, size=13, color="#111", anchor="start", bold=False):
    s = s.replace("&", "&amp;").replace("<", "&lt;")
    weight = ' font-weight="bold"' if bold else ""
    svg.append(f'<text x="{x:.1f}" y="{y:.1f}" font-family="Arial, Helvetica, sans-serif" font-size="{size}" '
               f'fill="{color}" text-anchor="{anchor}"{weight}>{s}</text>')


def line(x1, y1, x2, y2, color="#999", width=1.0):
    svg.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{color}" stroke-width="{width}"/>')


def curve(points, color, width=2.0):
    path = " ".join(f"{x:.1f},{y:.1f}" for x, y in points)
    svg.append(f'<polyline points="{path}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linejoin="round"/>')


def dashed(points, color, on=5, off=5):
    """Separate pieces, because the PNG renderer draws no SVG dashes."""
    for i in range(0, len(points) - 1, on + off):
        curve(points[i:i + on + 1], color, 2.0)


def dot(x, y, color, r=3.0):
    svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{color}"/>')


def spectrum(values, bins):
    """Amplitude in counts per bin: mean off, periodic Hann window, plain DFT; as in the firmware."""
    mean = sum(values) / N
    w = [(v - mean) * (0.5 - 0.5 * math.cos(2 * math.pi * i / N)) for i, v in enumerate(values)]
    turn = [cmath.exp(-2j * math.pi * i / N) for i in range(N)]
    return [abs(sum(v * turn[k * i % N] for i, v in enumerate(w))) * 4 / N for k in range(bins)]


def time_panel(raw, f32, q15):
    left, right, top, bottom = 80, 1060, 95, 400
    first, count = FIRST, 400
    px = lambda n: left + (n - first) * (right - left) / count
    py = lambda v: bottom - (v + 1500) * (bottom - top) / 6300
    for v in (0, 1024, 2048, 3072, 4095):
        line(left, py(v), right, py(v), "#ddd")
        text(left - 8, py(v) + 4, str(v), 12, anchor="end")
    for k in range(0, count + 1, 50):
        line(px(first + k), bottom, px(first + k), bottom + 5, "#333")
        text(px(first + k), bottom + 20, f"{k / FS * 1e3:.1f}", 12, anchor="middle")
    line(left, bottom, right, bottom, "#333")
    line(left, top, left, bottom, "#333")
    text((left + right) / 2, bottom + 38, "time in ms", 13, anchor="middle")
    text(left, top - 10, "ADC counts (filter output drawn around 2048)", 13)

    span = range(first, first + count + 1)
    steps = []
    for n in span:                          # each sample is held until the next one
        if steps:
            steps.append((px(n), steps[-1][1]))
        steps.append((px(n), py(raw[n])))
    curve(steps, BLUE, 1.6)
    sine = [(px(n), py(f32[n] + 2048)) for n in span]
    curve(sine, RED, 2.4)
    dashed([(px(n), py(q15[n] / 8 + 2048)) for n in span], AMBER)

    # delay: from the middle of a high half of the input to the sine maximum that belongs to it
    rise = next(n for n in range(first + 20, first + count) if raw[n - 1] < 2048 <= raw[n])
    fall = next(n for n in range(rise, first + count) if raw[n] < 2048)
    middle = (rise + fall - 1) / 2
    y = py(-1300)
    for n, v in ((middle, 4095), (middle + DELAY, 2048 + 2607)):
        line(px(n), py(v), px(n), y + 6, GREY, 1.2)
    line(px(middle), y, px(middle + DELAY), y, GREY, 1.6)
    for n, way in ((middle, 1), (middle + DELAY, -1)):
        x = px(n)
        svg.append(f'<polygon points="{x:.1f},{y:.1f} {x + way * 9:.1f},{y - 4:.1f} {x + way * 9:.1f},{y + 4:.1f}" fill="{GREY}"/>')
    text((px(middle) + px(middle + DELAY)) / 2, y - 7, f"filter delay {DELAY} samples = {DELAY / FS * 1e6:.0f} us [C]", 13,
         GREY, "middle", True)

    x = 440
    for color, name, step in ((BLUE, "PWM at PA1, raw samples", 210), (RED, "filter output, float", 170),
                              (AMBER, "filter output, q15", 0)):
        if color == AMBER:
            line(x, 81, x + 10, 81, color, 2.6)
            line(x + 16, 81, x + 26, 81, color, 2.6)
        else:
            line(x, 81, x + 26, 81, color, 2.6)
        text(x + 32, 85, name, 13)
        x += step


def spectrum_panel(left, title, curves, labels):
    right, top, bottom = left + 440, 500, 800
    low, high, fmax = -3, 4, 10_000
    px = lambda f: left + f * (right - left) / fmax
    py = lambda v: bottom - (math.log10(max(v, 10 ** low)) - low) * (bottom - top) / (high - low)
    for e in range(low, high + 1):
        line(left, py(10 ** e), right, py(10 ** e), "#ddd")
        text(left - 8, py(10 ** e) + 4, f"{10 ** e:g}", 12, anchor="end")
    for khz in range(0, 11):
        line(px(khz * 1000), bottom, px(khz * 1000), bottom + 5, "#333")
        text(px(khz * 1000), bottom + 20, str(khz), 12, anchor="middle")
    line(left, bottom, right, bottom, "#333")
    line(left, top, left, bottom, "#333")
    text((left + right) / 2, bottom + 38, "frequency in kHz", 13, anchor="middle")
    text(left, top - 28, title, 14, bold=True)
    text(left, top - 10, "amplitude in ADC counts, logarithmic", 13)
    for color, values, dots in curves:
        points = [(px(k * FS / N), py(v)) for k, v in enumerate(values) if k >= 2 and k * FS / N <= fmax]
        if dots:
            for p in points:
                dot(*p, color, 2.2)
        else:
            curve(points, color, 2.0)
    for khz, v in labels:
        text(px(khz * 1000), py(v) - 9, f"{v:.0f}" if v >= 1 else f"{v:.2f}", 13, anchor="middle", bold=True)


def harmonic(spec, n):
    """Bin next to n kHz, corrected for its distance as in the firmware (fundamental taken as 1000 Hz)."""
    position = n * 1000 * N / FS
    k = round(position)
    d = position - k
    return spec[k] / (math.sin(math.pi * d) / (math.pi * d * (1 - d * d)))


def main():
    lines = DATA.read_text(encoding="ascii").splitlines()
    rows = [r.split(",") for r in lines if r[0].isdigit()]
    raw = [int(r[1]) for r in rows]
    f32 = [float(r[2]) for r in rows]
    q15 = [int(r[3]) for r in rows]

    bins = 104
    before = spectrum(raw[FIRST - DELAY:FIRST - DELAY + N], bins)
    after = spectrum(f32[FIRST:FIRST + N], bins)
    after_q15 = spectrum([v / 8 for v in q15[FIRST:FIRST + N]], bins)

    text(40, 34, "T-005: 1 kHz PWM before and after the FIR low-pass (STM32F411, 199 taps, 100 kS/s) [M]", 18, bold=True)
    text(40, 56, "The delay is almost one period (1000 us), so the sine looks nearly in step with the square wave one period later.",
         13, GREY)
    time_panel(raw, f32, q15)
    spectrum_panel(80, "Before the filter", [(BLUE, before, False)], [(n, harmonic(before, n)) for n in (1, 3, 5, 7, 9)])
    spectrum_panel(620, "After the filter (line: float, dots: q15)", [(RED, after, False), (AMBER, after_q15, True)],
                   [(n, harmonic(after, n)) for n in (1, 3)])
    text(40, 862, "Spectra: 1024 samples, Hann window, calculated on the PC from the same block. Between the harmonics the curves "
         "show the leakage of the window.", 12, GREY)
    text(40, 882, "Source: docs/figures/t005-fir-snapshot.csv; " + lines[0].lstrip("# "), 12, GREY)

    OUT.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" '
                   f'viewBox="0 0 {WIDTH} {HEIGHT}">\n<rect width="{WIDTH}" height="{HEIGHT}" fill="#fff"/>\n'
                   + "\n".join(svg) + "\n</svg>\n", encoding="utf-8", newline="\n")
    print("before", [round(harmonic(before, n), 2) for n in range(1, 10)])
    print("float ", [round(harmonic(after, n), 3) for n in range(1, 10)])
    print("q15   ", [round(harmonic(after_q15, n), 3) for n in range(1, 10)])
    try:
        import pymupdf
    except ImportError:
        print("no PyMuPDF here: SVG written, no PNG")
        return
    pymupdf.open(OUT)[0].get_pixmap(dpi=110).save(OUT.with_suffix(".png"))


if __name__ == "__main__":
    main()
