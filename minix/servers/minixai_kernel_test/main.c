#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <minix/com.h>
#include <minix/endpoint.h>
#include <minix/ipc.h>
#include <minix/sef.h>

#include "kernel_test.h"

#define TEST_LOG_PATH "/var/run/girotron-ai-kernel-test.log"
#define TEST_STATUS_PATH "/var/run/girotron-ai-kernel-test.status"

static int
redirect_test_output(void)
{
	int fd;

	fd = open(TEST_LOG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return -1;
	if (dup2(fd, STDOUT_FILENO) < 0 || dup2(fd, STDERR_FILENO) < 0) {
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

static int
publish_result(int result)
{
	static const char *const paths[] = {
		TEST_STATUS_PATH ".tmp",
		TEST_STATUS_PATH
	};
	const char *status = result == 0 ? "PASS\n" : "FAIL\n";
	int fd, ok = 0;
	size_t len = strlen(status);

	fd = open(paths[0], O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return -1;
	if (write(fd, status, len) == (ssize_t)len)
		ok = 1;
	if (close(fd) != 0)
		ok = 0;
	if (!ok || rename(paths[0], paths[1]) != 0) {
		unlink(paths[0]);
		return -1;
	}
	return 0;
}

int
main(void)
{
	message m;
	int result, ipc_status;

	(void)unlink(TEST_STATUS_PATH);
	if (redirect_test_output() != 0)
		return 1;
	(void)setvbuf(stdout, NULL, _IONBF, 0);
	(void)setvbuf(stderr, NULL, _IONBF, 0);

	puts("SYS_AI kernel test service entering SEF startup");
	sef_startup();
	puts("SYS_AI kernel test service started");
	result = minixai_kernel_test();
	if (fflush(stdout) != 0 || fflush(stderr) != 0)
		result = 1;
	if (publish_result(result) != 0) {
		fprintf(stderr, "cannot publish SYS_AI test result\n");
		(void)fflush(stderr);
	}

	for (;;) {
		int r = sef_receive_status(ANY, &m, &ipc_status);

		if (r != 0) {
			fprintf(stderr, "sef_receive_status failed: %d\n", r);
			(void)fflush(stderr);
			sleep(1);
			continue;
		}
		if (IS_SEF_PING_REQUEST(&m, ipc_status))
			sef_cb_ping_reply_pong(m.m_source);
	}
}
