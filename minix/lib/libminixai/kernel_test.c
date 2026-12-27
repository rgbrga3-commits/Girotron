#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <minix/minixai.h>
#include <minix/syslib.h>

#include "kernel_test.h"

static void test_trace(const char *message);

int
minixai_physical_window_test(void)
{
	const uint32_t page_size = 4096;
	const uint32_t arena_bytes = page_size * 4;
	minixai_window_t window;
	minixai_query_t query;
	volatile uint32_t *arena_words;
	volatile uint32_t *window_words;
#if defined(_MINIX_SYSTEM)
	phys_bytes arena_phys;
	endpoint_t self_ep;
#endif
	void *arena;
	const char *stage = "alloc";
	unsigned int pass;
	int r;
	int high_memory_expected = 0;

#if defined(_MINIX_SYSTEM)
	memset(&query, 0, sizeof(query));
	r = sys_ai(AI_QUERY, 0, &query);
	if (r != 0) {
		fprintf(stderr, "SYS_AI high-memory query failed: %d\n", r);
		return 1;
	}
	high_memory_expected = query.pae != 0 &&
	    query.phys_high > 0x100000000ULL;
	if (high_memory_expected && getprocnr(getpid(), &self_ep) != 0) {
		fprintf(stderr, "SYS_AI high-memory test cannot resolve endpoint\n");
		return 1;
	}
#else
	(void)query;
#endif

	for (pass = 0; pass < 3; pass++) {
		arena = mmap(NULL, arena_bytes, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_CONTIG | MAP_PREALLOC, -1, 0);
		if (arena == MAP_FAILED) {
			perror("SYS_AI window: contiguous mmap");
			return 1;
		}
#if defined(_MINIX_SYSTEM)
		if (high_memory_expected) {
			arena_phys = vm_getphys(self_ep, arena);
			if (arena_phys < 0x100000000ULL ||
			    arena_phys > query.phys_high ||
			    arena_bytes > query.phys_high - arena_phys) {
				fprintf(stderr, "PAE high-memory allocation failed "
				    "(phys=%llu high=%llu)\n",
				    (unsigned long long)arena_phys,
				    (unsigned long long)query.phys_high);
				(void)munmap(arena, arena_bytes);
				return 1;
			}
			printf("PAE high-memory arena: phys=%llu bytes=%u\n",
			    (unsigned long long)arena_phys, arena_bytes);
		}
#endif
		arena_words = (volatile uint32_t *)arena;
		arena_words[0] = 0x13572468u + pass;
		arena_words[page_size / sizeof(*arena_words)] =
		    0x24681357u + pass;

		memset(&window, 0, sizeof(window));
		window.abi_version = MINIXAI_WINDOW_ABI;
		window.window_bytes = page_size;
		r = sys_ai_window(AI_ALLOC_WINDOW, &window);
		if (r != 0) {
			char trace[80];

			(void)snprintf(trace, sizeof(trace),
			    "SYS_AI physical window allocation failed: %d\n", r);
			fprintf(stderr, "%s", trace);
			test_trace(trace);
			goto fail_arena;
		}
		window.arena = arena;
		window.arena_bytes = arena_bytes;
		stage = "bind";
		r = sys_ai_window(AI_BIND_ARENA, &window);
		if (r != 0 || !window.address)
			goto fail_window;
		stage = "arena-busy";
		errno = 0;
		if (munmap(arena, arena_bytes) != -1 || errno != EBUSY) {
			r = errno ? errno : EINVAL;
			goto fail_window;
		}

		stage = "initial-window-read";
		window_words = (volatile uint32_t *)window.address;
		if (window_words[0] != 0x13572468u + pass) {
			r = EINVAL;
			goto fail_window;
		}
		stage = "slide";
		window.offset = page_size;
		r = sys_ai_window(AI_SLIDE_WINDOW, &window);
		if (r != 0 || !window.address)
			goto fail_window;
		stage = "slid-window-read";
		window_words = (volatile uint32_t *)window.address;
		if (window_words[0] != 0x24681357u + pass) {
			r = EINVAL;
			goto fail_window;
		}
		stage = "write-through";
		window_words[0] = 0xabcdef00u + pass;
		if (arena_words[page_size / sizeof(*arena_words)] !=
		    0xabcdef00u + pass) {
			r = EINVAL;
			goto fail_window;
		}

		stage = "out-of-range-slide";
		window.offset = arena_bytes;
		r = sys_ai_window(AI_SLIDE_WINDOW, &window);
		if (r != -EINVAL) {
			fprintf(stderr, "SYS_AI invalid slide returned %d "
			    "(offset=%u arena=%u window=%u; expected %d)\n", r,
			    window.offset, window.arena_bytes,
			    window.window_bytes, -EINVAL);
			r = EINVAL;
			goto fail_window;
		}
		stage = "free";
		r = sys_ai_window(AI_FREE_WINDOW, &window);
		if (r != 0)
			goto fail_window;
		stage = "arena-unmap";
		if (munmap(arena, arena_bytes) != 0) {
			perror("SYS_AI window: unmap arena");
			return 1;
		}
	}

#if defined(_MINIX_SYSTEM)
	if (!high_memory_expected)
		puts("PAE high-memory arena test: SKIP (no reported RAM above 4 GiB)");
#endif
	puts("SYS_AI physical window allocate/bind/slide/free: PASS");
	return 0;

fail_window:
	fprintf(stderr, "SYS_AI physical window test failed at %s (status=%d)\n",
	    stage, r);
	(void)sys_ai_window(AI_FREE_WINDOW, &window);
fail_arena:
	(void)munmap(arena, arena_bytes);
	return 1;
}

static const uint32_t avx_parent_pattern[8] __attribute__((aligned(32))) = {
	0x10203040, 0x11213141, 0x12223242, 0x13233343,
	0x14243444, 0x15253545, 0x16263646, 0x17273747
};
static const uint32_t avx_child_pattern[8] __attribute__((aligned(32))) = {
	0x20304050, 0x21314151, 0x22324252, 0x23334353,
	0x24344454, 0x25354555, 0x26364656, 0x27374757
};
static const uint32_t avx_signal_pattern[8] __attribute__((aligned(32))) = {
	0x30405060, 0x31415161, 0x32425262, 0x33435363,
	0x34445464, 0x35455565, 0x36465666, 0x37475767
};
static volatile sig_atomic_t avx_signal_seen;
static volatile sig_atomic_t avx_signal_pattern_ok;
static volatile sig_atomic_t avx_signal_observed[8];

static void
test_trace(const char *message)
{
	size_t len = strlen(message);
	int fd;

	(void)write(STDERR_FILENO, message, len);
	fd = open("/dev/tty00", O_WRONLY | O_NONBLOCK);
	if (fd >= 0) {
		(void)write(fd, message, len);
		(void)close(fd);
	}
}

static void
avx_set_pattern(const uint32_t pattern[8])
{
	__asm__ volatile("vmovdqu (%0), %%ymm0"
	    : : "r"(pattern) : "memory");
}

static void
avx_get_pattern(uint32_t pattern[8])
{
	__asm__ volatile("vmovdqu %%ymm0, (%0)"
	    : : "r"(pattern) : "memory");
}

static int
avx_pattern_matches(const uint32_t actual[8], const uint32_t expected[8])
{
	const volatile uint32_t *observed = actual;
	unsigned int i;

	for (i = 0; i < 8; i++) {
		if (observed[i] != expected[i])
			return 0;
	}
	return 1;
}

static void
avx_report_pattern(const char *stage, const uint32_t actual[8],
    const uint32_t expected[8])
{
	unsigned int i;
	char line[256];
	size_t used;
	int n;

	n = snprintf(line, sizeof(line), "AVX_CHECK stage=%s expected=", stage);
	if (n < 0 || (size_t)n >= sizeof(line)) {
		test_trace("AVX_CHECK formatting failed\n");
		return;
	}
	used = (size_t)n;
	for (i = 0; i < 8; i++) {
		n = snprintf(line + used, sizeof(line) - used, "%s%08x",
		    i == 0 ? "" : ",", (unsigned int)expected[i]);
		if (n < 0 || (size_t)n >= sizeof(line) - used) {
			test_trace("AVX_CHECK formatting failed\n");
			return;
		}
		used += (size_t)n;
	}
	n = snprintf(line + used, sizeof(line) - used, " actual=");
	if (n < 0 || (size_t)n >= sizeof(line) - used) {
		test_trace("AVX_CHECK formatting failed\n");
		return;
	}
	used += (size_t)n;
	for (i = 0; i < 8; i++) {
		n = snprintf(line + used, sizeof(line) - used, "%s%08x",
		    i == 0 ? "" : ",", (unsigned int)actual[i]);
		if (n < 0 || (size_t)n >= sizeof(line) - used) {
			test_trace("AVX_CHECK formatting failed\n");
			return;
		}
		used += (size_t)n;
	}
	n = snprintf(line + used, sizeof(line) - used, " match=%s\n",
	    avx_pattern_matches(actual, expected) ? "yes" : "no");
	if (n < 0 || (size_t)n >= sizeof(line) - used) {
		test_trace("AVX_CHECK formatting failed\n");
		return;
	}
	test_trace(line);
}

static void
avx_signal_handler(int signo)
{
	uint32_t actual[8] __attribute__((aligned(32)));
	unsigned int i;

	(void)signo;
	avx_set_pattern(avx_signal_pattern);
	avx_get_pattern(actual);
	for (i = 0; i < 8; i++)
		avx_signal_observed[i] = (sig_atomic_t)actual[i];
	avx_signal_pattern_ok =
	    avx_pattern_matches(actual, avx_signal_pattern);
	avx_signal_seen = 1;
}

int
minixai_avx_context_test(void)
{
	uint32_t actual[8] __attribute__((aligned(32)));
	struct sigaction action, old_action;
	pid_t child;
	int status, wait_attempt, wait_result, child_result;
	unsigned int i;

	test_trace("AVX stage: scheduler switch begin\n");
	avx_set_pattern(avx_parent_pattern);
	(void)sleep(1);
	avx_get_pattern(actual);
	avx_report_pattern("scheduler-switch", actual, avx_parent_pattern);
	if (!avx_pattern_matches(actual, avx_parent_pattern)) {
		test_trace("AVX stage: scheduler switch mismatch\n");
		puts("AVX state lost across scheduler switch");
		return 1;
	}
	test_trace("AVX stage: scheduler switch complete\n");

	avx_set_pattern(avx_parent_pattern);
	test_trace("AVX stage: fork begin\n");
	child = fork();
	if (child < 0) {
		test_trace("AVX stage: fork failed\n");
		perror("fork");
		return 1;
	}
	if (child == 0) {
		test_trace("AVX stage: child context begin\n");
		avx_get_pattern(actual);
		avx_report_pattern("fork-inherited", actual, avx_parent_pattern);
		if (!avx_pattern_matches(actual, avx_parent_pattern))
			_exit(2);
		avx_set_pattern(avx_child_pattern);
		(void)sleep(1);
		avx_get_pattern(actual);
		avx_report_pattern("child-scheduler-switch", actual,
		    avx_child_pattern);
		test_trace("AVX stage: child context complete\n");
		child_result = !avx_pattern_matches(actual, avx_child_pattern);
		test_trace("AVX stage: child exit begin\n");
		_exit(child_result == 0 ? 0 : 3);
	}
	test_trace("AVX stage: parent waiting for child\n");
	wait_result = 0;
	for (wait_attempt = 0; wait_attempt < 3; wait_attempt++) {
		wait_result = waitpid(child, &status, WNOHANG);
		if (wait_result != 0)
			break;
		(void)sleep(1);
	}
	if (wait_result == 0) {
		test_trace("AVX stage: child exit timed out\n");
		(void)kill(child, SIGKILL);
		puts("AVX child did not exit within 3 seconds");
		return 1;
	}
	if (wait_result != child || !WIFEXITED(status) ||
	    WEXITSTATUS(status) != 0) {
		test_trace("AVX stage: child context failed\n");
		puts("AVX state lost across fork or child context switch");
		return 1;
	}
	test_trace("AVX stage: parent-child isolation complete\n");
	avx_get_pattern(actual);
	avx_report_pattern("parent-after-fork", actual, avx_parent_pattern);
	if (!avx_pattern_matches(actual, avx_parent_pattern)) {
		test_trace("AVX stage: parent state mismatch\n");
		puts("AVX parent state changed by child");
		return 1;
	}

	memset(&action, 0, sizeof(action));
	action.sa_handler = avx_signal_handler;
	if (sigemptyset(&action.sa_mask) != 0 ||
	    sigaction(SIGUSR1, &action, &old_action) != 0) {
		test_trace("AVX stage: signal setup failed\n");
		perror("sigaction");
		return 1;
	}
	avx_signal_seen = 0;
	avx_signal_pattern_ok = 0;
	avx_set_pattern(avx_parent_pattern);
	test_trace("AVX stage: signal delivery begin\n");
	if (raise(SIGUSR1) != 0 ||
	    sigaction(SIGUSR1, &old_action, NULL) != 0) {
		test_trace("AVX stage: signal delivery failed\n");
		perror("signal");
		return 1;
	}
	for (i = 0; i < 8; i++)
		actual[i] = (uint32_t)avx_signal_observed[i];
	avx_report_pattern("signal-handler", actual, avx_signal_pattern);
	if (!avx_signal_seen || !avx_signal_pattern_ok ||
	    !avx_pattern_matches(actual, avx_signal_pattern)) {
		test_trace("AVX stage: signal handler state mismatch\n");
		puts("AVX state was not set inside signal handler");
		return 1;
	}
	avx_get_pattern(actual);
	avx_report_pattern("signal-return", actual, avx_parent_pattern);
	if (!avx_pattern_matches(actual, avx_parent_pattern)) {
		test_trace("AVX stage: signal state mismatch\n");
		puts("AVX state lost across signal delivery/return");
		return 1;
	}

	test_trace("AVX stage: signal delivery complete\n");
	puts("AVX state preserved across scheduler switch, fork and signal");
	return 0;
}

int
minixai_kernel_test(void)
{
	minixai_query_t query;
	unsigned int cpu, ncpus, bsp_cpu, step;
	int r;

	memset(&query, 0, sizeof(query));
	test_trace("SYS_AI stage: AI_QUERY begin\n");
	puts("SYS_AI stage: AI_QUERY begin");
	r = sys_ai(AI_QUERY, 0, &query);
	if (r != 0) {
		fprintf(stderr, "SYS_AI AI_QUERY failed: %d\n", r);
		return 1;
	}
	printf("SYS_AI AI_QUERY: abi=%u cpus=%u bsp=%u cpu=%u apic=%u "
	    "pae=%u avx=%u phys_high=%llu\n",
	    query.abi_version, query.ncpus, query.bsp_cpu, query.my_cpu,
	    query.apic_id, query.pae, query.avx,
	    (unsigned long long)query.phys_high);
	puts("SYS_AI stage: AI_QUERY complete");
	if (query.abi_version != MINIXAI_KERNEL_ABI ||
	    query.ncpus == 0 || query.bsp_cpu >= query.ncpus ||
	    query.my_cpu >= query.ncpus) {
		fprintf(stderr, "SYS_AI AI_QUERY returned invalid CPU topology "
		    "(cpus=%u bsp=%u cpu=%u)\n", query.ncpus, query.bsp_cpu,
		    query.my_cpu);
		return 1;
	}

	ncpus = query.ncpus;
	bsp_cpu = query.bsp_cpu;
	test_trace("SYS_AI stage: all four CPUs online\n");
	if (ncpus != 4) {
		fprintf(stderr, "SYS_AI four-CPU test requires 4 online CPUs, "
		    "found %u\n", ncpus);
		return 1;
	}
	r = sys_ai(AI_PIN_SELF, (int)query.my_cpu, NULL);
	if (r != 0) {
		fprintf(stderr, "SYS_AI could not pin to its current CPU: %d\n",
		    r);
		return 1;
	}
	test_trace("SYS_AI: current-CPU pin returned\n");
	for (step = 0; step < ncpus; step++) {
		cpu = (step + 1) % ncpus;
		if (cpu == bsp_cpu)
			continue;
		{
			char trace[48];

			(void)snprintf(trace, sizeof(trace),
			    "SYS_AI: pin CPU %u begin\n", cpu);
			test_trace(trace);
		}
		printf("SYS_AI stage: AI_PIN_SELF cpu=%u begin\n", cpu);
		r = sys_ai(AI_PIN_SELF, (int)cpu, NULL);
		test_trace("SYS_AI: AI_PIN_SELF syscall returned\n");
		if (r != 0) {
			fprintf(stderr, "SYS_AI could not pin to CPU %u: %d\n",
			    cpu, r);
			return 1;
		}
		memset(&query, 0, sizeof(query));
		test_trace("SYS_AI: post-pin AI_QUERY begin\n");
		r = sys_ai(AI_QUERY, 0, &query);
		test_trace("SYS_AI: post-pin AI_QUERY returned\n");
		if (r != 0 || query.my_cpu != cpu) {
			fprintf(stderr, "SYS_AI CPU %u did not execute request "
			    "(status=%d cpu=%u)\n", cpu, r, query.my_cpu);
			return 1;
		}
		{
			char trace[48];

			(void)snprintf(trace, sizeof(trace),
			    "SYS_AI: CPU %u execution passed\n", cpu);
			test_trace(trace);
		}
		printf("SYS_AI stage: CPU %u execution passed\n", cpu);
	}

	if (ncpus > 1) {
		r = sys_ai(AI_PIN_SELF, (int)bsp_cpu, NULL);
		if (r != 0) {
			fprintf(stderr, "SYS_AI could not return to BSP CPU: %d\n",
			    r);
			return 1;
		}
		memset(&query, 0, sizeof(query));
		r = sys_ai(AI_QUERY, 0, &query);
		if (r != 0 || query.my_cpu != bsp_cpu) {
			fprintf(stderr, "SYS_AI could not verify BSP execution "
			    "(status=%d cpu=%u)\n", r, query.my_cpu);
			return 1;
		}
		test_trace("SYS_AI: returned to BSP CPU\n");
	} else {
		puts("SYS_AI secondary CPU test: SKIP (one CPU available)");
	}

	puts("SYS_AI stage: AI_PIN_SELF begin");
	r = sys_ai(AI_PIN_SELF, (int)query.my_cpu, NULL);
	if (r != 0) {
		fprintf(stderr, "SYS_AI AI_PIN_SELF failed: %d\n", r);
		return 1;
	}
	puts("SYS_AI stage: AI_PIN_SELF complete");
	if (sys_ai(AI_PIN_SELF, -1, NULL) != -EINVAL) {
		fprintf(stderr, "SYS_AI accepted an invalid CPU id\n");
		return 1;
	}
	puts("SYS_AI AI_PIN_SELF: valid and invalid CPU cases passed");
	if (minixai_physical_window_test() != 0)
		return 1;
	if (query.avx)
		puts("AVX context test: delegated to an unprivileged process");
	else
		puts("AVX context test: SKIP (kernel did not enable AVX)");
	return 0;
}
