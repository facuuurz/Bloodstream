"""Holds the program to what SECURITY.md says about it.

python tools/ci/promises.py [PROGRAM.exe]

Looks at the source, and at the program if one is given: which Windows functions it takes, whether memory protections
are on, and which addresses are written into it. It cannot prove that a program is harmless. It makes sure that nobody
adds one of these things without changing this list, where a reviewer sees it.
"""
import pathlib, re, shutil, subprocess, sys

NEVER = {
    "touch other programs": ["CreateRemoteThread", "CreateRemoteThreadEx", "WriteProcessMemory", "ReadProcessMemory", "VirtualAllocEx", "QueueUserAPC", "SetThreadContext", "NtMapViewOfSection"],
    "watch the keyboard through a hook": ["SetWindowsHookExA", "SetWindowsHookExW", "RegisterRawInputDevices"],
    "write the registry or start with Windows": ["RegSetValueExA", "RegSetValueExW", "RegCreateKeyExA", "RegCreateKeyExW", "CreateServiceA", "CreateServiceW"],
    "download": ["URLDownloadToFileA", "URLDownloadToFileW", "InternetOpenA", "InternetOpenW", "WinHttpOpen", "WinHttpConnect"],
    "gain rights": ["AdjustTokenPrivileges", "OpenProcessToken", "ImpersonateLoggedOnUser"],
}
ADDRESSES = {"rtmp://live.twitch.tv/app", "rtmps://a.rtmps.youtube.com:443/live2"}
root = pathlib.Path(__file__).resolve().parents[2]
bad = []

def source():
    names = {n: why for why, all_ in NEVER.items() for n in all_}
    net = set()
    for folder in ("app", "engine", "studio", "media", "rtmp", "mux", "dsp"):
        for f in (root / folder).rglob("*"):
            if f.suffix not in (".blood", ".c", ".h") or "_tests" in f.name or "linux" in f.parts: continue
            text = f.read_text(encoding="utf-8"); where = f.relative_to(root).as_posix()
            for w in set(re.findall(r"\b\w+\b", text)) & names.keys(): bad.append(f"{where} uses {w}: the program must not {names[w]}")
            for a in re.findall(r"(?:https?|rtmps?|wss?|ftp)://[\w.:/-]*\w", text):
                if a not in ADDRESSES and not re.match(r"rtmps?://(host|HOST)\b", a): bad.append(f"{where} contains the address {a}")
            calls = r"std\.sys\.Net\.\w+\(|media\.Host\.tls_\w+\(" if f.suffix == ".blood" else r"\b(?:connect|send|sendto|WSAConnect|listen|bind|GetAddrInfoW)\("
            if re.search(calls, text): net.add(where)
    allowed = {"engine/uplink.blood", "media/native/win/tls.c"}
    for f in sorted(net - allowed): bad.append(f"{f} reaches the network; only the stream may")
    print("source: read; network code in", ", ".join(sorted(net)))

def program(exe):
    tool = shutil.which("llvm-readobj") or sys.exit("llvm-readobj is missing")
    out = subprocess.run([tool, "--file-headers", "--sections", "--coff-imports", exe], capture_output=True, text=True, check=True).stdout
    taken = set(re.findall(r"Symbol: (\w+)", out))
    if len(taken) < 50: sys.exit("the list of imports could not be read")
    for why, all_ in NEVER.items():
        for n in taken & set(all_): bad.append(f"{exe} imports {n}: the program must not {why}")
    for flag, what in (("DYNAMIC_BASE", "random addresses"), ("HIGH_ENTROPY_VA", "random 64-bit addresses"), ("NX_COMPAT", "data that cannot run")):
        if flag not in out: bad.append(f"{exe} lacks {what} ({flag})")
    for s in out.split("Section {")[1:]:
        if "IMAGE_SCN_MEM_EXECUTE" in s and "IMAGE_SCN_MEM_WRITE" in s: bad.append(f"{exe} has a section that is both writable and executable")
    blob = pathlib.Path(exe).read_bytes()
    if b"requireAdministrator" in blob or b"highestAvailable" in blob: bad.append(f"{exe} asks for administrator rights")
    print(f"{exe}: {len(taken)} imports, protections looked at")

source()
if len(sys.argv) > 1: program(sys.argv[1])
if bad: sys.exit("\n".join(["Broken promises:"] + bad))
print("the promises hold")
