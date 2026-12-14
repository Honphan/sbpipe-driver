#!/bin/sh
# run_tests.sh - chạy toàn bộ bộ kiểm thử sbpipe.
#
#   sudo ./run_tests.sh [-k module.ko] [-s stress_seconds] [-o only_ids]
#
#   -k  module cần kiểm thử (mặc định build/sbpipe.ko;
#       ví dụ build/sbpipe_nolock.ko, build/sbpipe_sleeplock.ko)
#   -s  thời gian stress test chính ST1 (mặc định 60 giây, đặc tả yêu cầu >= 60)
#   -o  chỉ chạy các test có mã trong danh sách, ví dụ -o "T01 T08 ST1"
#
# Mỗi test được chạy với module vừa nạp lại (trạng thái ban đầu xác định),
# có giới hạn thời gian (treo = không đạt), và dmesg giữa hai dấu mốc
# "sbpipe-test: BEGIN <id>" / "END <id>" được quét tìm oops/BUG/WARNING...
# Mã thoát 0 khi và chỉ khi mọi test đều đạt.
# Script chỉ dùng sh POSIX + busybox/coreutils (chạy được cả trong initramfs QEMU).
#
# Cấu trúc:
#   scripts/lib/common.sh   log, dấu mốc dmesg, mẫu lỗi kernel
#   scripts/lib/module.sh   nạp/gỡ module
#   scripts/lib/runner.sh   run_case / run_fn / tổng kết
#   scripts/cases.sh        các test viết bằng shell (E00, T11, T13, ST3)
#   file này                tham số và KẾ HOẠCH TEST (danh sách test case)

set -u
DIR=$(cd "$(dirname "$0")" && pwd)
BUILD="$DIR/build"
KO="$BUILD/sbpipe.ko"
STRESS_SECS=60
ONLY=""
while getopts "k:s:o:" opt; do
	case $opt in
	k) KO=$(cd "$(dirname "$OPTARG")" && pwd)/$(basename "$OPTARG") ;;
	s) STRESS_SECS=$OPTARG ;;
	o) ONLY=$OPTARG ;;
	*) echo "usage: $0 [-k module.ko] [-s stress_seconds] [-o \"T01 T02 ...\"]"; exit 2 ;;
	esac
done
MOD=$(basename "$KO" .ko)
export SBPIPE_MODNAME="$MOD"
SBTEST="$BUILD/sbtest"
STRESS="$BUILD/stress"
LOGDIR="${LOGDIR:-$DIR/logs}"
mkdir -p "$LOGDIR"
TS=$(date +%Y%m%d-%H%M%S)
LOG="$LOGDIR/test-$MOD-$TS.log"
DMESG_LOG="$LOGDIR/dmesg-$MOD-$TS.log"
TMP=$(mktemp -d)
RESULTS="$TMP/results"
: > "$RESULTS"

. "$DIR/scripts/lib/common.sh"
. "$DIR/scripts/lib/module.sh"
. "$DIR/scripts/lib/runner.sh"
. "$DIR/scripts/cases.sh"

if [ "$(id -u)" -ne 0 ]; then echo "Can chay voi quyen root (sudo $0)"; exit 2; fi
[ -f "$KO" ] || { echo "Khong tim thay $KO - hay chay 'make' truoc"; exit 2; }
[ -x "$SBTEST" ] && [ -x "$STRESS" ] || { echo "Chua build test - hay chay 'make tests'"; exit 2; }
if [ "$MOD" = sbpipe_nolock ] || [ "$MOD" = sbpipe_sleeplock ]; then
	# driver lỗi: stress ngắn hơn để không mất thời gian
	[ "$STRESS_SECS" -gt 20 ] && STRESS_SECS=20
fi
ST2_SECS=$((STRESS_SECS / 2)); [ $ST2_SECS -lt 10 ] && ST2_SECS=10
ST3_SECS=$((STRESS_SECS / 3)); [ $ST3_SECS -lt 10 ] && ST3_SECS=10

{
	echo "==================================================================="
	echo " sbpipe test suite - $(date)"
	echo " kernel : $(uname -r)  ($(uname -m))"
	echo " uname  : $(uname -a)"
	echo " CPUs   : $(ncpu)"
	echo " module : $KO"
	echo " md5    : $(md5sum "$KO" | cut -d' ' -f1)"
	echo " stress : ST1 ${STRESS_SECS}s, ST2 ${ST2_SECS}s, ST3 ${ST3_SECS}s"
	echo "==================================================================="
} | tee "$LOG"

kmsg "BEGIN RUN"

# ----- KẾ HOẠCH TEST --------------------------------------------------------
#        mã   yêu cầu   timeout(s)           nạp lại  lệnh
run_fn   E00 "nen tang"                        0      t_env
run_case T01 "R1"       60                     1      "$SBTEST" T01
run_case T02 "R2"       60                     1      "$SBTEST" T02
run_case T03 "R3"       60                     1      "$SBTEST" T03
run_case T04 "R4"       60                     1      "$SBTEST" T04
run_case T05 "R5"       60                     1      "$SBTEST" T05
run_case T06 "R6"       120                    1      "$SBTEST" T06
run_case T07 "R7"       60                     1      "$SBTEST" T07
run_case T08 "R8"       60                     1      "$SBTEST" T08
run_case T09 "R9"       60                     1      "$SBTEST" T09
run_case T10 "R10"      60                     1      "$SBTEST" T10
run_fn   T11 "R11"                             1      t_rmmod
run_case T12 "S2,S3"    60                     1      "$SBTEST" T12
run_fn   T13 "S3"                              0      t_capacity
run_case T14 "S4"       60                     1      "$SBTEST" T14
run_case T15 "C2"       60                     1      "$SBTEST" T15
run_case ST1 "C1,R6"    $((STRESS_SECS + 90))  1      "$STRESS" -d /dev/sbpipe0 -w 4 -r 4 -t "$STRESS_SECS" -m thread
run_case ST2 "C1,R6"    $((ST2_SECS + 90))     1      "$STRESS" -d /dev/sbpipe1 -w 6 -r 6 -t "$ST2_SECS" -m proc
run_fn   ST3 "C1,S3"                           1      t_both "$ST3_SECS"
# -----------------------------------------------------------------------------

kmsg "END RUN"
unload_all

# DM [C3]: toàn bộ dmesg của lần chạy không có oops/BUG/WARNING
dmesg | awk '/sbpipe-test: BEGIN RUN$/ {f=1} f {print} /sbpipe-test: END RUN$/ {f=0}' > "$DMESG_LOG"
check_run_dmesg "$DMESG_LOG"

summary; rc=$?
rm -rf "$TMP"
exit $rc
