# runner.sh - khung chạy test case: dấu mốc dmesg, giới hạn thời gian,
# quét lỗi kernel, ghi kết quả và in bảng tổng kết.

want() {
	[ -z "$ONLY" ] && return 0
	for x in $ONLY; do [ "$x" = "$1" ] && return 0; done
	return 1
}

# dmesg_errors ID: in các dòng lỗi kernel giữa hai dấu mốc của test ID
dmesg_errors() {
	dmesg | awk -v b="sbpipe-test: BEGIN $1\$" -v e="sbpipe-test: END $1\$" \
		'$0 ~ b {f=1} f {print} $0 ~ e {f=0}' > "$TMP/dm.$1"
	grep -E "$KPAT" "$TMP/dm.$1"
}

# record ID REQ RESULT SECONDS NOTE: thêm một dòng vào bảng kết quả
record() {
	printf '%s|%s|%s|%s|%s\n' "$1" "$2" "$3" "$4" "$5" >> "$RESULTS"
}

# _finish ID REQ RC T0: quét dmesg, kết luận PASS/FAIL, ghi kết quả
_finish() {
	id=$1; req=$2; rc=$3; t0=$4
	t1=$(date +%s)
	kmsg "END $id"
	note=""
	[ $rc -eq 137 ] && note="TIMEOUT sau ${to:-?}s (treo)"
	[ $rc -eq 99 ] && note="khong nap duoc module"
	if dmesg_errors "$id" > "$TMP/kerr"; then
		log "    [FAIL] dmesg co loi kernel trong luc chay $id:"
		sed 's/^/        /' "$TMP/kerr" | head -40 | tee -a "$LOG"
		[ $rc -eq 0 ] && rc=98
		note="${note:+$note; }dmesg co oops/BUG/WARNING"
	else
		log "    [ok]   dmesg sach (khong oops/BUG/WARNING) trong luc chay $id"
	fi
	if [ $rc -eq 0 ]; then res=PASS; else res=FAIL; fi
	log "    => $id: $res (rc=$rc, $((t1 - t0)) s) $note"
	record "$id" "$req" "$res" "$((t1 - t0))" "$note"
}

_begin() {
	log ""
	log "----- $1 [$2] -----------------------------------------------"
	kmsg "BEGIN $1"
}

# run_case ID REQ TIMEOUT RELOAD(1/0) chương-trình [tham số...]
#   Chạy một chương trình dưới timeout -s KILL; treo = không đạt.
run_case() {
	id=$1; req=$2; to=$3; reload=$4; shift 4
	want "$id" || return 0
	_begin "$id" "$req"
	t0=$(date +%s)
	rc=0
	if [ "$reload" = 1 ]; then load || rc=99; fi
	if [ $rc -eq 0 ]; then
		timeout -s KILL "$to" "$@" > "$TMP/out" 2>&1
		rc=$?
		cat "$TMP/out" | tee -a "$LOG"
	fi
	_finish "$id" "$req" "$rc" "$t0"
}

# run_fn ID REQ RELOAD(1/0) hàm-shell [tham số...]
#   Chạy một test viết bằng shell (không dùng được timeout với hàm shell).
run_fn() {
	id=$1; req=$2; reload=$3; shift 3
	want "$id" || return 0
	_begin "$id" "$req"
	t0=$(date +%s)
	rc=0; to=""
	if [ "$reload" = 1 ]; then load || rc=99; fi
	if [ $rc -eq 0 ]; then
		"$@" > "$TMP/out" 2>&1
		rc=$?
		cat "$TMP/out" | tee -a "$LOG"
	fi
	_finish "$id" "$req" "$rc" "$t0"
}

# check_run_dmesg FILE: test DM - toàn bộ dmesg của lần chạy không có lỗi kernel
check_run_dmesg() {
	log ""
	log "----- DM [C3] toan bo dmesg trong lan chay ------------------------"
	if grep -E "$KPAT" "$1" > "$TMP/kerr"; then
		log "    [FAIL] dmesg co loi kernel:"; head -60 "$TMP/kerr" | sed 's/^/        /' | tee -a "$LOG"
		record DM C3 FAIL 0 "dmesg co oops/BUG/WARNING"
	else
		log "    [ok]   $(wc -l < "$1") dong dmesg, khong co oops/BUG/WARNING"
		record DM C3 PASS 0 ""
	fi
}

# summary: in bảng tổng kết; trả 0 khi và chỉ khi mọi test đạt
summary() {
	log ""
	log "==================================================================="
	log " TONG KET  (module: $MOD)"
	log "==================================================================="
	log "$(printf '%-5s %-10s %-6s %6s  %s' ID 'Yeu cau' 'KQ' 'Tg(s)' 'Ghi chu')"
	npass=0; nfail=0
	while IFS='|' read -r id req res tm note; do
		log "$(printf '%-5s %-10s %-6s %6s  %s' "$id" "$req" "$res" "$tm" "$note")"
		if [ "$res" = PASS ]; then npass=$((npass + 1)); else nfail=$((nfail + 1)); fi
	done < "$RESULTS"
	log "-------------------------------------------------------------------"
	log " $npass dat, $nfail khong dat"
	log " log  : $LOG"
	log " dmesg: $DMESG_LOG"
	[ $nfail -eq 0 ]
}
