#!/bin/sh
# Thí nghiệm thu hẹp lỗi của build/sbpipe_nolock.ko: chạy stress với các tổ
# hợp số writer/reader khác nhau để xác định cặp thao tác nào gây lỗi.
cd "$(dirname "$0")/../.."
OUT=logs/experiment-nolock-narrow.log
{
echo "== $(uname -a), $(nproc) CPU"
for mod in sbpipe sbpipe_nolock; do
	ko=build/$mod.ko
	for cfg in "1 1" "1 4" "4 1" "4 4"; do
		set -- $cfg
		insmod $ko
		echo "--- $mod: $1 writer, $2 reader, 10 s, I/O chan"
		timeout -s KILL 60 build/stress -w $1 -r $2 -t 10 -b 0 -S 10 2>&1 | grep -E 'HANG|loi:|KET QUA|ban ghi da'
		killall -KILL stress 2>/dev/null; sleep 1
		rmmod $mod
	done
done
} 2>&1 | tee $OUT
