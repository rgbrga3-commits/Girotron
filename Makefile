CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
TINYPY_DIR ?= ../tinypy-1.1
TINYPY_BIN ?= tinypy
TINYPY_CFLAGS ?= -O2 -Wall -Wextra -std=gnu99
MINIX_CPPFLAGS ?= -DGIROTRON_MINIX_IPC -Iminix/include

all: girotron

girotron: src/girotron.c
	$(CC) $(CFLAGS) -std=c99 -o girotron src/girotron.c

tinypy: $(TINYPY_DIR)/tinypy/mymain.c $(TINYPY_DIR)/tinypy/bc.c
	$(CC) $(TINYPY_CFLAGS) -o $(TINYPY_BIN) $(TINYPY_DIR)/tinypy/mymain.c -lm

minix-shell: minix/commands/girotron/girotron.c minix/commands/girotron/girotron_ipc_client.c minix/commands/girotron/girotron_desktop.c minix/commands/girotron/girotron_desktop.h minix/include/minix/girotron_ipc.h minix/include/minix/girotron_hdc.h
	$(CC) $(CFLAGS) $(MINIX_CPPFLAGS) -Iminix/commands/girotron -std=c99 -o girotron-minix minix/commands/girotron/girotron.c minix/commands/girotron/girotron_ipc_client.c minix/commands/girotron/girotron_desktop.c

test-hdc-store: minix/servers/girotron/store.c minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_store.c minix/include/minix/girotron_hdc.h minix/include/minix/girotron_hdc_raw.h
	$(CC) $(CFLAGS) -std=c99 -Iminix/include -o test-girotron-hdc-store minix/servers/girotron/store.c minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_store.c
	./test-girotron-hdc-store

test-hdc-raw: minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_raw.c minix/include/minix/girotron_hdc_raw.h
	$(CC) $(CFLAGS) -std=c99 -Iminix/include -Iminix/include/minix -o test-girotron-hdc-raw minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_raw.c
	./test-girotron-hdc-raw

test-hdc-store-raw: minix/servers/girotron/store.c minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_store_raw.c minix/include/minix/girotron_hdc.h minix/include/minix/girotron_hdc_raw.h
	$(CC) $(CFLAGS) -std=c99 -Iminix/include -o test-girotron-hdc-store-raw minix/servers/girotron/store.c minix/servers/girotron/girotron_hdc_raw.c tests/test_girotron_hdc_store_raw.c
	./test-girotron-hdc-store-raw

test-hdc-region: minix/servers/girotron/girotron_hdc_raw.c minix/servers/girotron/girotron_hdc_region.c tests/test_girotron_hdc_region.c minix/include/minix/girotron_hdc_region.h minix/include/minix/girotron_hdc_raw.h
	$(CC) $(CFLAGS) -std=c99 -Iminix/include -o test-girotron-hdc-region minix/servers/girotron/girotron_hdc_raw.c minix/servers/girotron/girotron_hdc_region.c tests/test_girotron_hdc_region.c
	./test-girotron-hdc-region

clean:
	rm -f girotron girotron-minix tinypy test-girotron-hdc-store test-girotron-hdc-raw test-girotron-hdc-store-raw test-girotron-hdc-region

.PHONY: all clean tinypy minix-shell test-hdc-store test-hdc-raw test-hdc-store-raw test-hdc-region
