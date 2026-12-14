# cases.sh - các test case viết bằng shell

# E00: máy phải có ít nhất 2 CPU
t_env() {
	n=$(ncpu)
	echo "    so CPU online: $n"
	[ "$n" -ge 2 ] && { echo "    [ok]   >= 2 CPU"; return 0; }
	echo "    [FAIL] chi co $n CPU"; return 1
}

# T11: rmmod khi còn file mở bị từ chối; sau khi đóng hết thì gỡ sạch
t_rmmod() {
	fail=0
	ok()  { echo "    [ok]   $*"; }
	bad() { echo "    [FAIL] $*"; fail=1; }
	exec 3<>/dev/sbpipe0
	echo "    refcnt khi co 1 fd mo: $(cat /sys/module/$MOD/refcnt)"
	if rmmod "$MOD" 2>"$TMP/rm.err"; then bad "rmmod thanh cong du con file mo"; else
		ok "rmmod bi tu choi khi con fd mo: $(cat "$TMP/rm.err")"; fi
	is_loaded "$MOD" && ok "module van con nap" || bad "module da bi go"
	# một tiến trình đang NGỦ trong read() cũng giữ module
	cat /dev/sbpipe0 > /dev/null &
	catpid=$!
	sleep 0.5
	exec 3>&-
	if rmmod "$MOD" 2>/dev/null; then bad "rmmod thanh cong khi co tien trinh dang ngu trong read()"; else
		ok "rmmod bi tu choi khi co tien trinh dang ngu trong read() (refcnt=$(cat /sys/module/$MOD/refcnt))"; fi
	kill "$catpid" 2>/dev/null; wait "$catpid" 2>/dev/null
	echo "    refcnt sau khi dong het: $(cat /sys/module/$MOD/refcnt)"
	if [ -w /sys/kernel/debug/kmemleak ]; then echo clear > /sys/kernel/debug/kmemleak; fi
	if rmmod "$MOD"; then ok "rmmod thanh cong sau khi dong het file"; else bad "rmmod that bai"; fi
	is_loaded "$MOD" && bad "module van con trong /proc/modules" || ok "khong con trong /proc/modules"
	[ -e /dev/sbpipe0 ] || [ -e /dev/sbpipe1 ] && bad "/dev/sbpipe* van ton tai" || ok "/dev/sbpipe0,1 da bi xoa"
	[ -e /sys/class/sbpipe ] && bad "/sys/class/sbpipe van ton tai" || ok "/sys/class/sbpipe da bi xoa"
	grep -q ' sbpipe$' /proc/devices && bad "major van con trong /proc/devices" || ok "major da duoc tra lai (/proc/devices)"
	[ -d /sys/module/$MOD ] && bad "/sys/module/$MOD van ton tai" || ok "/sys/module/$MOD da bi xoa"
	# nạp/gỡ lặp lại 20 lần
	k=0
	while [ $k -lt 20 ]; do
		insmod "$KO" || { bad "insmod lan $k that bai"; break; }
		rmmod "$MOD" || { bad "rmmod lan $k that bai"; break; }
		k=$((k + 1))
	done
	[ $k -eq 20 ] && ok "nap/go lap lai 20 lan thanh cong"
	grep -q ' sbpipe$' /proc/devices && bad "major bi ro ri sau 20 lan nap/go" || ok "khong ro ri major"
	if [ -w /sys/kernel/debug/kmemleak ]; then
		echo scan > /sys/kernel/debug/kmemleak; sleep 1; echo scan > /sys/kernel/debug/kmemleak
		nleak=$(grep -c 'unreferenced object' /sys/kernel/debug/kmemleak)
		[ "$nleak" -eq 0 ] && ok "kmemleak: 0 vung nho bi ro ri" || {
			bad "kmemleak bao $nleak vung nho ro ri"; head -40 /sys/kernel/debug/kmemleak; }
	else
		echo "    (kmemleak khong co tren kernel nay - bo qua kiem tra ro ri bo nho)"
	fi
	return $fail
}

# T13: tham số capacity
t_capacity() {
	fail=0
	unload_all
	if insmod "$KO" capacity=10 2>/dev/null; then echo "    [FAIL] capacity=10 duoc chap nhan"; fail=1; rmmod "$MOD"
	else echo "    [ok]   insmod capacity=10 bi tu choi (< 64)"; fi
	if insmod "$KO" capacity=2000000 2>/dev/null; then echo "    [FAIL] capacity=2000000 duoc chap nhan"; fail=1; rmmod "$MOD"
	else echo "    [ok]   insmod capacity=2000000 bi tu choi (> 1 MiB)"; fi
	load capacity=256 || return 1
	EXPECT_CAP=256 "$SBTEST" T13 || fail=1
	load capacity=100 || return 1
	EXPECT_CAP=100 "$SBTEST" T13 || fail=1
	load
	return $fail
}

# ST3: stress đồng thời trên cả hai thiết bị; $1 = số giây
t_both() {
	timeout -s KILL $(($1 + 90)) "$STRESS" -d /dev/sbpipe0 -w 4 -r 4 -t "$1" -m thread > "$TMP/s0" 2>&1 &
	p0=$!
	timeout -s KILL $(($1 + 90)) "$STRESS" -d /dev/sbpipe1 -w 4 -r 4 -t "$1" -m proc > "$TMP/s1" 2>&1 &
	p1=$!
	wait $p0; r0=$?
	wait $p1; r1=$?
	echo "  [sbpipe0, threads]"; cat "$TMP/s0"
	echo "  [sbpipe1, processes]"; cat "$TMP/s1"
	[ $r0 -eq 0 ] && [ $r1 -eq 0 ]
}
