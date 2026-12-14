/*
 * main.c - sbtest: chạy các test case chức năng cho driver sbpipe.
 */
#include "tests.h"

struct testcase { const char *id; const char *req; const char *desc; void (*fn)(void); };

static const struct testcase tests[] = {
	{ "T01", "R1",    "read() khi co du lieu: <= so byte yeu cau, FIFO, xoa khoi buffer", t01 },
	{ "T02", "R2",    "read() rong + con writer: ngu den khi co du lieu", t02 },
	{ "T03", "R3",    "read() rong + khong con writer: tra ve 0 (EOF)", t03 },
	{ "T04", "R4",    "write() con cho: luu nhieu nhat co the, tra ve so byte", t04 },
	{ "T05", "R5",    "write() day: ngu den khi reader giai phong cho", t05 },
	{ "T06", "R6",    "write() <= 64 byte: luu nguyen khoi, khong xen ke", t06 },
	{ "T07", "R7",    "O_NONBLOCK: tra ve -EAGAIN thay vi ngu", t07 },
	{ "T08", "R8",    "dang ngu nhan signal: -ERESTARTSYS", t08 },
	{ "T09", "R9",    "con tro user khong hop le: -EFAULT, buffer khong doi", t09 },
	{ "T10", "R10",   "poll(): doc duoc khi co du lieu, ghi duoc khi con cho", t10 },
	{ "T12", "S2,S3", "hai thiet bi, major dong, trang thai doc lap", t12 },
	{ "T13", "S3",    "tham so module capacity", t13 },
	{ "T14", "S4",    "stream_open: lseek() -> -ESPIPE", t14 },
	{ "T15", "C2",    "khong ngu khi giu lock ma phia danh thuc can", t15 },
};

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	testlib_init_from_env();
	if (argc < 2 || !strcmp(argv[1], "list")) {
		for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
			printf("%s  [%s]  %s\n", tests[i].id, tests[i].req, tests[i].desc);
		return argc < 2;
	}
	int rc = 0;
	for (int a = 1; a < argc; a++) {
		const struct testcase *t = NULL;
		for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
			if (!strcmp(argv[a], tests[i].id))
				t = &tests[i];
		if (!t) {
			fprintf(stderr, "unknown test %s\n", argv[a]);
			return 2;
		}
		g_failures = 0;
		printf("=== %s [%s] %s\n", t->id, t->req, t->desc);
		t->fn();
		printf("=== %s: %s (%d kiem tra that bai)\n", t->id, g_failures ? "FAIL" : "PASS", g_failures);
		if (g_failures)
			rc = 1;
	}
	return rc;
}
