"""Refuses a program that needs more than a plain x86-64 processor (issue #2).

python tools/ci/isa.py PROGRAM [--objdump llvm-objdump]

BMI, LZCNT, MOVBE and FMA instructions cannot be hidden behind a check by accident: Blood and clang emit them all
over a program built for x86-64-v3, and none in one built for x86-64. AVX alone is only counted, because the C
runtime that is linked in has a few functions that ask the processor first. TZCNT is not counted: older processors
run it as BSF, and compilers use it only where both give the same answer.
"""
import collections, re, shutil, subprocess, sys

NEEDS = re.compile(r"^(andn|bextr|blsi|blsmsk|blsr|bzhi|mulx|pdep|pext|rorx|sarx|shlx|shrx|movbe|lzcnt|vfn?m(add|sub)\w*)[lqwd]?$")
AVX = re.compile(r"^v[a-z]\w+$")
# The v3 builds of 0.1.1 and 0.1.2 have about 1,500 and 60,000. A C runtime could bring a handful.
LIMIT, AVX_LIMIT = 20, 6000

def scan(lines):
    hard, avx, total = collections.Counter(), 0, 0
    for line in lines:
        part = line.split(None, 2)
        if len(part) < 2 or not part[0].endswith(":"): continue
        total += 1
        if NEEDS.match(part[1]): hard[part[1]] += 1
        elif AVX.match(part[1]): avx += 1
    return hard, avx, total

def main():
    exe = sys.argv[1]
    tool = sys.argv[sys.argv.index("--objdump") + 1] if "--objdump" in sys.argv else shutil.which("llvm-objdump")
    if not tool: sys.exit("llvm-objdump is missing")
    p = subprocess.Popen([tool, "-d", "--no-show-raw-insn", exe], stdout=subprocess.PIPE, text=True, errors="replace")
    hard, avx, total = scan(p.stdout)
    if p.wait() or total < 1000: sys.exit(f"{exe} could not be read")
    print(f"{exe}: {total} instructions, {avx} AVX, {sum(hard.values())} that need Haswell or newer {dict(hard) or ''}")
    if sum(hard.values()) > LIMIT or avx > AVX_LIMIT:
        sys.exit("This program does not start on older processors. Build it with BLOOD_CPU=x86-64")
    print("runs on every x86-64 processor")

if __name__ == "__main__": main()
