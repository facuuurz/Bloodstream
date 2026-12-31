#!/bin/bash
# Runs a Windows build of Bloodstream on processors that do not have what newer ones do (issue #2).
#
#   sudo tools/ci/oldcpu/run.sh PROGRAM.exe OUT [CPU...]
#
# QEMU emulates the whole machine without KVM, so an instruction the chosen processor lacks really fails, as it does
# on the real one; hiding CPUID bits would not do that. Inside runs Linux with Wine on this machine's own files, seen
# read-only through an overlay. This shows that the program starts and works on such a processor. It says nothing about
# Windows itself, graphics cards or video encoders: Wine has no H.264 encoder.
#
# Needs: qemu-system-x86 busybox-static cpio zstd wine wine64 xvfb, and a kernel package unpacked in $KERNEL
# (default: downloaded with apt-get). `--expect-crash` turns the test round, for a build known to be too new.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
want=ok; [ "$1" = --expect-crash ] && { want=crash; shift; }
exe=$(realpath "$1"); mkdir -p "$2"; out=$(realpath "$2"); shift 2
# TCG cannot boot QEMU's own FX model (it lacks XOP and FMA4). What matters of an FX is a processor that calls itself
# AMD and has AVX but no AVX2, so that is what this one is.
fx=IvyBridge,vendor=AuthenticAMD
cpus=("$@"); [ ${#cpus[@]} -gt 0 ] || cpus=(IvyBridge "$fx" Nehalem Haswell)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
k=${KERNEL:-}
if [ -z "$k" ]; then
  k=$work/kernel; mkdir -p "$k"
  img=$(apt-cache depends linux-image-virtual | awk '/Depends: linux-image-[0-9]/{print $2; exit}')
  (cd "$work" && apt-get download -q "$img" "${img/linux-image/linux-modules}" >/dev/null 2>&1 && for d in ./*.deb; do dpkg-deb -x "$d" "$k"; done)
fi
mods=$(echo "$k"/lib/modules/*/kernel)
mkdir -p "$work"/ird/{bin,mod,proc,sys,dev,new,ro,rw}
cp "$(command -v busybox)" "$work/ird/bin/busybox"; cp "$here/init" "$work/ird/init"; chmod +x "$work/ird/init"
for m in fs/netfs/netfs net/9p/9pnet net/9p/9pnet_virtio fs/9p/9p fs/overlayfs/overlay; do zstd -dqf "$mods/$m.ko.zst" -o "$work/ird/mod/${m##*/}.ko"; done
(cd "$work/ird" && find . | cpio -o -H newc 2>/dev/null | gzip) > "$work/ird.gz"
bad=0
for cpu in "${cpus[@]}"; do
  d=$out/${cpu//[,=]/-}; rm -rf "$d"; mkdir -p "$d"; cp "$exe" "$d/Bloodstream.exe"; cp "$here/guest.sh" "$d/job.sh"; cp "$here/scene.json" "$d/"
  timeout 600 qemu-system-x86_64 -accel tcg,thread=multi -cpu "$cpu" -smp 2 -m 3000 -nographic -no-reboot \
    -kernel "$k"/boot/vmlinuz-* -initrd "$work/ird.gz" -append "console=ttyS0 quiet panic=-1" \
    -virtfs local,path=/,mount_tag=root,security_model=none,readonly=on,multidevs=remap \
    -virtfs local,path="$d",mount_tag=out,security_model=none > "$d/console.txt" 2>&1 < /dev/null || true
  rm -f "$d/Bloodstream.exe" "$d/job.sh" "$d/scene.json"
  echo "== $cpu"; cat "$d/log.txt" 2>/dev/null || true
  got=$(cat "$d/verdict" 2>/dev/null || echo "no answer")
  [ "$got" = "$want" ] || { echo "$cpu: expected $want, got $got"; bad=1; }
done
exit $bad
