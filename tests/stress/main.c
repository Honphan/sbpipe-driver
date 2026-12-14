/*
 * main.c - stress: stress test nhiều luồng / nhiều tiến trình cho sbpipe với
 * dữ liệu tự kiểm chứng.
 *
 *   ./stress [-d /dev/sbpipe0] [-w 4] [-r 4] [-t 60] [-m thread|proc]
 *            [-b 0|1] [-s 26] [-S 20]
 *
 *   -w/-r  số writer / reader (mỗi worker mở fd riêng)
 *   -t     thời gian ghi (giây)
 *   -m     thread: pthreads trong 1 tiến trình; proc: fork() nhiều tiến trình
 *   -b     1 (mặc định): worker chỉ số lẻ dùng O_NONBLOCK + poll() để stress
 *          cả đường poll/EAGAIN; 0: tất cả dùng I/O chặn
 *   -s     log2 số bản ghi tối đa mỗi writer (kích thước bitmap)
 *   -S     số giây không có tiến triển thì coi là treo (lost wakeup/deadlock)
 *
 * Cấu trúc: record.c (định dạng bản ghi), seqmap.c (bản ghi đã nhận),
 * workers.c (writer/reader), file này (khởi động, giám sát, tổng kết).
 * Cuối cùng: mọi seq trong [0, written[w]) đều đã được nhận (không mất byte).
 * Mã thoát: 0 = đạt, 1 = sai dữ liệu, 2 = treo.
 */
#include <getopt.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/wait.h>

#include "stress.h"

struct stress_cfg cfg = {
	.dev = "/dev/sbpipe0", .nw = 4, .nr = 4, .secs = 60,
	.use_nb = 1, .stall_sec = 20,
};
struct shared *S;
struct seqmap seen;

void report(const char *fmt, ...)
{
	if (__atomic_fetch_add(&S->errors_printed, 1, __ATOMIC_RELAXED) >= 20)
		return;
	/* ghép cả dòng rồi ghi bằng một write() để các luồng không chen nhau */
	char line[512];
	va_list ap;
	va_start(ap, fmt);
	int n = snprintf(line, sizeof(line), "    [ERR] ");
	n += vsnprintf(line + n, sizeof(line) - n - 1, fmt, ap);
	va_end(ap);
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	fflush(stdout);
	if (write(STDOUT_FILENO, line, n) < 0)
		return;
}

/* ---- khởi động worker ----------------------------------------------------- */
struct worker { int is_writer, idx, fd; };

static void *worker_main(void *a)
{
	struct worker *t = a;
	if (t->is_writer)
		writer(t->idx, t->fd);
	else
		reader(t->idx, t->fd);
	return NULL;
}

struct workers {
	int n;
	struct worker *w;
	pthread_t *th;
	pid_t *pids;
};

static void start_workers(struct workers *ws)
{
	ws->n = cfg.nw + cfg.nr;
	ws->w = calloc(ws->n, sizeof(*ws->w));
	ws->th = calloc(ws->n, sizeof(*ws->th));
	ws->pids = calloc(ws->n, sizeof(*ws->pids));

	/* Mở mọi fd TRƯỚC khi chạy: reader không bao giờ thấy "không có writer"
	 * trước khi writer kịp mở thiết bị. */
	for (int i = 0; i < ws->n; i++) {
		ws->w[i].is_writer = i < cfg.nw;
		ws->w[i].idx = i < cfg.nw ? i : i - cfg.nw;
		ws->w[i].fd = xopen(cfg.dev, ws->w[i].is_writer ? O_WRONLY : O_RDONLY);
	}
	for (int i = 0; i < ws->n; i++) {
		if (!cfg.proc_mode) {
			pthread_create(&ws->th[i], NULL, worker_main, &ws->w[i]);
			continue;
		}
		ws->pids[i] = fork();
		if (ws->pids[i] == 0) {
			prctl(PR_SET_PDEATHSIG, SIGKILL);	/* chết theo tiến trình cha */
			if (getppid() == 1)
				_exit(3);
			for (int j = 0; j < ws->n; j++)		/* chỉ giữ fd của mình */
				if (j != i)
					close(ws->w[j].fd);
			worker_main(&ws->w[i]);
			_exit(0);
		}
	}
	if (cfg.proc_mode)
		for (int i = 0; i < ws->n; i++)
			close(ws->w[i].fd);
}

static void stop_workers(struct workers *ws, int hang)
{
	for (int i = 0; i < ws->n; i++) {
		if (hang) {
			if (cfg.proc_mode)
				kill(ws->pids[i], SIGKILL);
		} else if (cfg.proc_mode) {
			waitpid(ws->pids[i], NULL, 0);
		} else {
			pthread_join(ws->th[i], NULL);
		}
	}
}

/* ---- giám sát ------------------------------------------------------------- */
static uint64_t total_read(void)
{
	uint64_t s = 0;
	for (int i = 0; i < cfg.nr; i++)
		s += __atomic_load_n(&S->recs_read[i], __ATOMIC_RELAXED);
	return s;
}

static uint64_t total_written(void)
{
	uint64_t s = 0;
	for (int i = 0; i < cfg.nw; i++)
		s += __atomic_load_n(&S->written[i], __ATOMIC_RELAXED);
	return s;
}

/* Chờ worker xong, dừng ghi sau cfg.secs giây. Trả 1 nếu phát hiện treo. */
static int watchdog(double t0)
{
	double last_progress = t0, last_print = t0;
	uint64_t last_total = 0;

	for (;;) {
		msleep(200);
		double t = now_sec();
		uint64_t tr = total_read();
		if (tr != last_total) {
			last_total = tr;
			last_progress = t;
		}
		if (!S->stop && t - t0 >= cfg.secs) {
			S->stop = 1;
			printf("  t=%5.1fs  dung ghi; cho reader doc het...\n", t - t0);
		}
		if (t - last_print >= 10) {
			last_print = t;
			printf("  t=%5.1fs  ghi=%llu  doc=%llu ban ghi (%.0f rec/s)\n", t - t0,
			       (unsigned long long)total_written(), (unsigned long long)tr, tr / (t - t0));
		}
		if (__atomic_load_n(&S->readers_done, __ATOMIC_ACQUIRE) == cfg.nr &&
		    __atomic_load_n(&S->writers_done, __ATOMIC_ACQUIRE) == cfg.nw)
			return 0;
		if (S->stop && t - t0 > cfg.secs + 2 * cfg.stall_sec) {
			printf("  [HANG] da dung ghi %d s nhung reader van chua gap EOF (doc=%llu / ghi=%llu, "
			       "writers_done=%d readers_done=%d) -> trang thai buffer sai\n", 2 * cfg.stall_sec,
			       (unsigned long long)tr, (unsigned long long)total_written(),
			       S->writers_done, S->readers_done);
			return 1;
		}
		if (t - last_progress > cfg.stall_sec) {
			printf("  [HANG] khong co tien trien trong %d s (ghi=%llu doc=%llu, writers_done=%d "
			       "readers_done=%d) -> nghi lost wakeup/deadlock\n", cfg.stall_sec,
			       (unsigned long long)total_written(), (unsigned long long)tr,
			       S->writers_done, S->readers_done);
			return 1;
		}
	}
}

/* ---- tổng kết --------------------------------------------------------------- */
/* Kiểm tra cuối: mọi bản ghi đã ghi đều được đọc đúng một lần. Trả 1 nếu sai. */
static int summarize(double elapsed, int hang)
{
	uint64_t lost = 0, extra = 0, tw = total_written(), tr = total_read();

	for (int w = 0; w < cfg.nw; w++) {
		uint64_t n = S->written[w], got, ext;
		seqmap_count(&seen, w, n, &got, &ext);
		extra += ext;
		if (got < n && !hang) {
			lost += n - got;
			if (lost == n - got) {
				for (uint64_t s = 0; s < n; s++)
					if (!seqmap_test(&seen, w, s)) {
						report("writer %d: seq %llu bi MAT (khong reader nao nhan)",
						       w, (unsigned long long)s);
						break;
					}
			}
		}
		printf("  writer %2d: ghi %llu ban ghi, nhan duoc %llu\n", w,
		       (unsigned long long)n, (unsigned long long)got);
	}
	for (int r = 0; r < cfg.nr; r++)
		printf("  reader %2d: doc %llu ban ghi\n", r, (unsigned long long)S->recs_read[r]);

	printf("  ---------------------------------------------------------------\n");
	printf("  thoi gian           : %.1f s (ghi trong %d s)\n", elapsed, cfg.secs);
	printf("  ban ghi da ghi      : %llu (%llu byte)\n", (unsigned long long)tw,
	       (unsigned long long)tw * REC_SIZE);
	printf("  ban ghi da doc      : %llu (%llu byte nhan)\n", (unsigned long long)tr,
	       (unsigned long long)S->bytes_read);
	printf("  EAGAIN (r/w)        : %llu / %llu\n", (unsigned long long)S->eagain_r,
	       (unsigned long long)S->eagain_w);
	printf("  loi: lech 64B=%llu hong/tron=%llu doc-2-lan=%llu sai-thu-tu=%llu "
	       "ghi-thieu=%llu io=%llu mat=%llu thua=%llu\n",
	       (unsigned long long)S->err_misaligned, (unsigned long long)S->err_corrupt,
	       (unsigned long long)S->err_dup, (unsigned long long)S->err_order,
	       (unsigned long long)S->err_short_write, (unsigned long long)S->err_io,
	       (unsigned long long)lost, (unsigned long long)extra);
	return S->err_misaligned || S->err_corrupt || S->err_dup || S->err_order ||
	       S->err_short_write || S->err_io || lost || extra ||
	       (!hang && (tr != tw || S->bytes_read != tw * REC_SIZE));
}

static int parse_args(int argc, char **argv)
{
	int c, slog = 26;

	while ((c = getopt(argc, argv, "d:w:r:t:m:b:s:S:")) != -1) {
		switch (c) {
		case 'd': cfg.dev = optarg; break;
		case 'w': cfg.nw = atoi(optarg); break;
		case 'r': cfg.nr = atoi(optarg); break;
		case 't': cfg.secs = atoi(optarg); break;
		case 'm': cfg.proc_mode = !strcmp(optarg, "proc"); break;
		case 'b': cfg.use_nb = atoi(optarg); break;
		case 's': slog = atoi(optarg); break;
		case 'S': cfg.stall_sec = atoi(optarg); break;
		default:
			fprintf(stderr, "usage: %s [-d dev] [-w N] [-r N] [-t sec] [-m thread|proc] "
				"[-b 0|1] [-s log2] [-S stall_sec]\n", argv[0]);
			return -1;
		}
	}
	if (cfg.nw < 1 || cfg.nw > MAXW || cfg.nr < 1 || cfg.nr > MAXR ||
	    slog < 10 || slog > 30) {
		fprintf(stderr, "tham so khong hop le\n");
		return -1;
	}
	cfg.maxseq = 1ull << slog;
	return 0;
}

int main(int argc, char **argv)
{
	struct workers ws;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (parse_args(argc, argv))
		return 2;
	S = mmap(NULL, sizeof(*S), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (S == MAP_FAILED || seqmap_init(&seen, cfg.nw, cfg.maxseq))
		DIE("mmap");
	memset(S, 0, sizeof(*S));

	printf("stress: dev=%s writers=%d readers=%d time=%ds mode=%s nonblock-mix=%d "
	       "cpus=%ld record=%dB maxseq/writer=%llu\n", cfg.dev, cfg.nw, cfg.nr, cfg.secs,
	       cfg.proc_mode ? "proc" : "thread", cfg.use_nb, sysconf(_SC_NPROCESSORS_ONLN),
	       REC_SIZE, (unsigned long long)cfg.maxseq);

	drain(cfg.dev);
	start_workers(&ws);
	double t0 = now_sec();
	int hang = watchdog(t0);
	double elapsed = now_sec() - t0;
	stop_workers(&ws, hang);

	int bad = summarize(elapsed, hang);
	if (hang) {
		printf("  KET QUA: FAIL (treo)\n");
		fflush(stdout);
		_exit(2);	/* luồng có thể còn kẹt trong kernel */
	}
	printf("  KET QUA: %s\n", bad ? "FAIL" : "PASS");
	return bad ? 1 : 0;
}
