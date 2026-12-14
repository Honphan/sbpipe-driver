/* testlib.c - xem testlib.h. */
#include "testlib.h"

#include <time.h>
#include <sys/syscall.h>

const char *g_dev0 = "/dev/sbpipe0";
const char *g_dev1 = "/dev/sbpipe1";
int g_failures;

double now_sec(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

void msleep(int ms)
{
	struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
	while (nanosleep(&ts, &ts) && errno == EINTR)
		;
}

pid_t gettid_(void)
{
	return (pid_t)syscall(SYS_gettid);
}

void testlib_init_from_env(void)
{
	if (getenv("SBPIPE_DEV0"))
		g_dev0 = getenv("SBPIPE_DEV0");
	if (getenv("SBPIPE_DEV1"))
		g_dev1 = getenv("SBPIPE_DEV1");
}

int xopen(const char *path, int flags)
{
	int fd = open(path, flags);
	if (fd < 0)
		DIE("open(%s, 0x%x)", path, flags);
	return fd;
}

size_t dev_capacity(void)
{
	const char *mods[] = { getenv("SBPIPE_MODNAME"), "sbpipe",
			       "sbpipe_nolock", "sbpipe_sleeplock" };
	char path[256];
	for (unsigned i = 0; i < sizeof(mods) / sizeof(mods[0]); i++) {
		if (!mods[i])
			continue;
		snprintf(path, sizeof(path), "/sys/module/%s/parameters/capacity", mods[i]);
		FILE *f = fopen(path, "r");
		if (f) {
			unsigned long c = 0;
			if (fscanf(f, "%lu", &c) != 1)
				c = 0;
			fclose(f);
			if (c)
				return c;
		}
	}
	return 4096;
}

void drain(const char *path)
{
	char buf[4096];
	int fd = xopen(path, O_RDWR | O_NONBLOCK);
	while (read(fd, buf, sizeof(buf)) > 0)
		;
	close(fd);
}

size_t fill_nb(int fd, size_t len, unsigned char seed)
{
	unsigned char buf[4096];
	size_t done = 0;
	while (done < len) {
		size_t n = len - done < sizeof(buf) ? len - done : sizeof(buf);
		for (size_t i = 0; i < n; i++)
			buf[i] = (unsigned char)(seed + done + i);
		ssize_t r = write(fd, buf, n);
		if (r <= 0)
			break;
		done += r;
	}
	return done;
}

unsigned char *pattern(size_t len, unsigned seed)
{
	unsigned char *p = malloc(len ? len : 1);
	for (size_t i = 0; i < len; i++)
		p[i] = (unsigned char)(seed * 131 + i * 7 + (i >> 8));
	return p;
}

short poll_now(int fd)
{
	struct pollfd p = { .fd = fd, .events = POLLIN | POLLOUT | POLLRDNORM | POLLWRNORM };
	if (poll(&p, 1, 0) < 0)
		return -1;
	return p.revents;
}

char thread_state(pid_t tid)
{
	char path[64], buf[512];
	snprintf(path, sizeof(path), "/proc/self/task/%d/stat", (int)tid);
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return '?';
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return '?';
	buf[n] = 0;
	char *p = strrchr(buf, ')');
	return (p && p[1] == ' ') ? p[2] : '?';
}
