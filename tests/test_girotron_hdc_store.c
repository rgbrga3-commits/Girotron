#define _POSIX_C_SOURCE 200809L

#include <minix/girotron_hdc.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char path[] = "/tmp/girotron-hdc-test-XXXXXX";
    char output[GIROTRON_HDC_MAX_TEXT + 1];
    girotron_hdc_store_t store;
    int descriptor;
    int similarity;
    FILE *file;

    descriptor = mkstemp(path);
    assert(descriptor >= 0);
    assert(close(descriptor) == 0);
    assert(unlink(path) == 0);

    assert(girotron_hdc_store_init(&store, path) == 0);
    assert(store.count == 0);
    assert(girotron_hdc_store_recall(&store, "MINIX", 5, output,
                                     sizeof(output), &similarity) == ENOENT);
    assert(girotron_hdc_store_learn(&store, "", 0) == EINVAL);
    assert(girotron_hdc_store_learn(&store, "MINIX service IPC", 17) == 0);
    assert(store.count == 1);
    assert(girotron_hdc_store_recall(&store, "minix SERVICE ipc", 17,
                                     output, sizeof(output),
                                     &similarity) == 0);
    assert(strcmp(output, "MINIX service IPC") == 0);
    assert(similarity == 100);
    girotron_hdc_store_destroy(&store);

    file = fopen(path, "a");
    assert(file != NULL);
    assert(fputs("12:deadbeef:unfinished", file) >= 0);
    assert(fclose(file) == 0);

    assert(girotron_hdc_store_init(&store, path) == 0);
    assert(store.count == 1);
    assert(girotron_hdc_store_learn(&store, "fault recovery", 14) == 0);
    assert(store.count == 2);
    girotron_hdc_store_destroy(&store);

    assert(girotron_hdc_store_init(&store, path) == 0);
    assert(store.count == 2);
    assert(girotron_hdc_store_recall(&store, "fault recovery", 14,
                                     output, sizeof(output),
                                     &similarity) == 0);
    assert(strcmp(output, "fault recovery") == 0);
    girotron_hdc_store_destroy(&store);

    file = fopen(path, "a");
    assert(file != NULL);
    assert(fputs("invalid record\n", file) >= 0);
    assert(fclose(file) == 0);
    assert(girotron_hdc_store_init(&store, path) == EINVAL);
    assert(unlink(path) == 0);

    puts("girotron_hdc_store: ok");
    return 0;
}
