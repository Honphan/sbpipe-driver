#!/bin/sh
# Tạo initramfs tối giản 
set -e
BB=$1; OUT=$2
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
mkdir -p "$W/bin" "$W/sbin" "$W/proc" "$W/sys" "$W/dev" "$W/tmp" "$W/mnt" "$W/etc"
cp "$BB" "$W/bin/busybox"
for a in $("$W/bin/busybox" --list 2>/dev/null || true); do
	[ "$a" = busybox ] || ln -sf busybox "$W/bin/$a"
done
# nếu busybox là binary khác kiến trúc, tạo danh sách applet cố định
if [ ! -e "$W/bin/sh" ]; then
	for a in sh ash cat cp mv rm ls mkdir mount umount echo grep egrep sed awk tr tee \
	         sleep date dmesg insmod rmmod lsmod modprobe timeout md5sum cut wc head tail \
	         mktemp id nproc kill hostname poweroff reboot sync setsid cttyhack printf \
	         uname dirname basename test [ true false env seq stat find sort xargs ps \
	         killall pidof chmod ln which; do
		ln -sf busybox "$W/bin/$a"
	done
fi
ln -sf ../bin/busybox "$W/sbin/poweroff"
cp "$HERE/init" "$W/init"
chmod +x "$W/init"
(cd "$W" && find . | cpio -o -H newc 2>/dev/null | gzip -9) > "$OUT"
rm -rf "$W"
echo "initramfs: $OUT"
