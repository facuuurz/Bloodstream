"""python compare.py A B: medians of five runs of two builds of cpubench, and how far apart their sound is."""
import statistics, struct, subprocess, sys
def run(exe):
    times, sound = [], None
    for _ in range(5):
        first, *rest = subprocess.run([exe], capture_output=True, text=True, check=True).stdout.split("\n")
        times.append(int(first.split()[1]) / 1000)
        sound = [struct.unpack("<f", struct.pack("<I", int(x)))[0] for x in rest if x]
    return times, sound
(a, sa), (b, sb) = run(sys.argv[1]), run(sys.argv[2])
off = max(abs(x - y) for x, y in zip(sa, sb, strict=True))
for name, t in ((sys.argv[1], a), (sys.argv[2], b)):
    print(f"{name}: {statistics.median(t):.0f} us per 21.3 ms block (from {min(t):.0f} to {max(t):.0f}), {statistics.median(t) / 21333 * 100:.2f}% of one core")
print(f"{len(sa)} samples compared, largest difference {off:.2e}, loudest sample {max(map(abs, sa)):.2f}")
# 16 bits resolve 1.5e-5; AAC is far coarser.
sys.exit(off > 1.5e-5)
