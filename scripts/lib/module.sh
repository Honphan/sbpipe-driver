# module.sh - nạp/gỡ module sbpipe.

SBPIPE_ALL_MODS="sbpipe sbpipe_nolock sbpipe_sleeplock"

is_loaded() { grep -q "^$1 " /proc/modules; }

# Gỡ mọi biến thể sbpipe đang nạp; dọn tiến trình test sót lại nếu cần.
unload_all() {
	for m in $SBPIPE_ALL_MODS; do
		is_loaded $m || continue
		rmmod $m 2>/dev/null && continue
		# còn tiến trình test sót lại (ví dụ bị treo trên driver lỗi): dọn rồi thử lại
		killall -KILL stress sbtest 2>/dev/null
		sleep 1
		rmmod $m 2>/dev/null || log "    canh bao: khong go duoc $m"
	done
}

# load [tham số module...]: nạp lại module và chờ /dev/sbpipe0,1 xuất hiện
load() {
	unload_all
	if ! insmod "$KO" "$@" >>"$LOG" 2>&1; then
		log "    insmod $KO $* THAT BAI"
		return 1
	fi
	i=0
	while [ ! -c /dev/sbpipe0 ] || [ ! -c /dev/sbpipe1 ]; do
		i=$((i + 1))
		[ $i -gt 50 ] && { log "    /dev/sbpipe0,1 khong xuat hien"; return 1; }
		sleep 0.1
	done
	return 0
}
