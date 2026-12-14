# common.sh - tiện ích chung cho run_tests.sh
#
# Cần các biến: LOG (file log của lần chạy).
# Mẫu lỗi kernel: bất kỳ dòng dmesg nào khớp đều làm test không đạt.
KPAT='Oops|BUG:|WARNING:|cut here|Call Trace|kernel BUG|general protection|INFO: task .* blocked|hung_task|possible circular locking|possible recursive locking|inconsistent lock state|lock held when returning|sleeping function called from invalid context|scheduling while atomic|soft lockup|hard LOCKUP|rcu.*stall|KASAN|UBSAN|list_add corruption|list_del corruption|unreferenced object'

# log MSG: in ra màn hình và ghi vào log
log() { echo "$*" | tee -a "$LOG"; }

# kmsg MSG: ghi dấu mốc "sbpipe-test: MSG" vào dmesg
kmsg() { echo "sbpipe-test: $*" > /dev/kmsg 2>/dev/null || true; }

ncpu() {
	if command -v nproc >/dev/null 2>&1; then nproc; else grep -c '^processor' /proc/cpuinfo; fi
}
