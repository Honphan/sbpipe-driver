#!/bin/sh
# Chạy kernel trong QEMU, chia sẻ thư mục dự án qua 9p, thực thi lệnh rồi tắt.
#   ./run-qemu.sh <arm64|x86_64> <kernel-image> <initramfs> [lệnh...]
ARCH=$1; KERNEL=$2; INITRD=$3; shift 3
PROJ=$(cd "$(dirname "$0")/.." && pwd)
CPUS=${CPUS:-4}
MEM=${MEM:-2048}
RUN=$(echo "$*" | tr ' ' ',')
APPEND="loglevel=4 panic=-1 ${RUN:+sbrun=$RUN}"
ACCEL=""
[ -w /dev/kvm ] && [ "$ARCH" = "$(uname -m | sed 's/aarch64/arm64/')" ] && ACCEL="-enable-kvm"
case $ARCH in
arm64)
	exec qemu-system-aarch64 -M virt -cpu cortex-a57 -smp "$CPUS" -m "$MEM" $ACCEL \
		-accel tcg,thread=multi -nographic -no-reboot \
		-kernel "$KERNEL" -initrd "$INITRD" -append "console=ttyAMA0 $APPEND" \
		-virtfs local,path="$PROJ",mount_tag=sbpipe,security_model=none,id=sbpipe ;;
x86_64)
	exec qemu-system-x86_64 -smp "$CPUS" -m "$MEM" $ACCEL -nographic -no-reboot \
		-kernel "$KERNEL" -initrd "$INITRD" -append "console=ttyS0 $APPEND" \
		-virtfs local,path="$PROJ",mount_tag=sbpipe,security_model=none,id=sbpipe ;;
*) echo "ARCH phai la arm64 hoac x86_64"; exit 2 ;;
esac
