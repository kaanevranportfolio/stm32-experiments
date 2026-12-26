"""T-005: designs the FIR low-pass of src/fir_pa1 and writes src/fir_pa1/fir_coeffs.h.

Run again:  python scripts/fir_design.py          (writes the header, prints the design table)
            python scripts/fir_design.py --check  (writes nothing; exit code 1 if the header is out of date)
Needs only the Python standard library. All results are calculated [C].

Method: windowed sinc with a Kaiser window, odd length, symmetrical, so the phase is linear and the delay is a whole
number of samples. The gain is set to 1 at 1 kHz.
"""
import math
import pathlib
import sys

FS = 100_000            # sample rate in Hz, as SAMPLE_RATE_HZ
TAPS = 199              # odd; one zero is added in front because arm_fir_q15() needs an even number
CUTOFF = 2_000          # Hz, half way between 1 kHz (passes) and 3 kHz (stopped)
KAISER_DB = 64          # design value of the Kaiser formula beta = 0.1102 (A - 8.7)
STOP_FROM = 3_000       # Hz
Q15_GAIN_LOG2 = 3       # q15 coefficients are stored times 2^3
HEADER = pathlib.Path(__file__).resolve().parent.parent / "src" / "fir_pa1" / "fir_coeffs.h"


def bessel_i0(x):
    total = term = 1.0
    k = 1
    while term > 1e-17 * total:
        term *= (x / 2 / k) ** 2
        total += term
        k += 1
    return total


def gain(h, freq):
    """Amplitude response of a symmetrical filter (phase taken out)."""
    mid = (len(h) - 1) // 2
    w = 2 * math.pi * freq / FS
    return h[mid] + 2 * sum(h[mid + k] * math.cos(w * k) for k in range(1, mid + 1))


def design():
    mid = (TAPS - 1) // 2
    beta = 0.1102 * (KAISER_DB - 8.7)
    fc = CUTOFF / FS
    h = []
    for i in range(TAPS):
        k = i - mid
        sinc = 2 * fc if k == 0 else math.sin(2 * math.pi * fc * k) / (math.pi * k)
        h.append(sinc * bessel_i0(beta * math.sqrt(1 - (k / mid) ** 2)) / bessel_i0(beta))
    scale = gain(h, 1000)
    return [c / scale for c in h]


def to_q15(h, log2_gain):
    q = [round(c * 32768 * 2 ** log2_gain) for c in h]
    if max(map(abs, q)) > 32767:
        raise SystemExit("a coefficient does not fit into q15")
    return q


def db(ratio):
    return 20 * math.log10(max(abs(ratio), 1e-12))


def report(name, h):
    ref = gain(h, 1000)
    # 5 Hz steps; the lobes of the stop band are about 500 Hz wide
    worst = max(range(STOP_FROM, FS // 2 + 1, 5), key=lambda f: abs(gain(h, f)))
    cells = " ".join(f"{-db(gain(h, f) / ref):7.2f}" for f in (3000, 5000, 7000, 9000))
    print(f"{name:22s} {ref:10.6f} {cells}   {-db(gain(h, worst) / ref):6.2f} at {worst} Hz")


def header_text(h, q):
    pad_f = [0.0] + h
    pad_q = [0] + q
    lines = [
        "/* Written by scripts/fir_design.py; do not edit, change the script and run it again.",
        f" * Low-pass, Kaiser window, {TAPS} taps, cutoff {CUTOFF} Hz at {FS} Hz, gain 1 at 1 kHz. */",
        "#ifndef FIR_COEFFS_H",
        "#define FIR_COEFFS_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define FIR_DESIGN_FS_HZ    {FS}U",
        f"#define FIR_TAPS            {TAPS}U        /* length of the filter itself */",
        f"#define FIR_NUM_TAPS        {TAPS + 1}U        /* with the added zero; arm_fir_q15() needs an even number */",
        f"#define FIR_DELAY_SAMPLES   {(TAPS - 1) // 2}U         /* (FIR_TAPS - 1) / 2 */",
        f"#define FIR_Q15_GAIN        {2 ** Q15_GAIN_LOG2}         /* the q15 coefficients are this much larger */",
        f"#define FIR_Q15_ABS_SUM     {sum(map(abs, q))}    /* sum of |b| in q15 steps, for the headroom check */",
        "",
        "/* Time reversed order, as CMSIS-DSP wants it: b[N - 1] first. The zero is b[N - 1], the oldest sample, so it",
        " * adds no delay (at the end of the array it would be b[0] and add one sample). */",
        "static const float fir_coeffs_f32[FIR_NUM_TAPS] = {",
    ]
    for i in range(0, len(pad_f), 5):
        lines.append("    " + " ".join(f"{c:.9e}f," for c in pad_f[i:i + 5]))
    lines += ["};", "", "static const int16_t fir_coeffs_q15[FIR_NUM_TAPS] = {"]
    for i in range(0, len(pad_q), 10):
        lines.append("    " + " ".join(f"{c:6d}," for c in pad_q[i:i + 10]))
    lines += ["};", "", "#endif", ""]
    return "\n".join(lines)


def main():
    h = design()
    q = to_q15(h, Q15_GAIN_LOG2)
    assert all(abs(a - b) < 1e-15 for a, b in zip(h, reversed(h))) and q == q[::-1], "not symmetrical"

    print(f"{TAPS} taps, delay {(TAPS - 1) // 2} samples = {(TAPS - 1) / 2 / FS * 1e6:.0f} us")
    print("coefficients           gain 1 kHz  attenuation in dB at 3, 5, 7, 9 kHz   smallest from 3 to 50 kHz")
    report("float", h)
    for log2 in (0, Q15_GAIN_LOG2):
        report(f"q15, stored x {2 ** log2}", [c / 32768 / 2 ** log2 for c in to_q15(h, log2)])
    print(f"sum of |b|: float {sum(map(abs, h)):.4f}, q15 as stored {sum(map(abs, q)) / 32768:.4f}; "
          f"largest q15 coefficient {max(q)}")

    text = header_text(h, q)
    if "--check" in sys.argv[1:]:
        same = HEADER.exists() and HEADER.read_text(encoding="ascii") == text
        print(f"{HEADER.name}: {'up to date' if same else 'OUT OF DATE'}")
        return 0 if same else 1
    HEADER.write_text(text, encoding="ascii", newline="\n")
    print(f"written: {HEADER.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
