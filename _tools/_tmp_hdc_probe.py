"""Sondagem profunda do HDC e do usb_storage (traços visiveis no tty00).

- servers/girotron/main.c: registra cada pedido IPC com o estado do dispositivo
  cru, para distinguir "o pedido nao chegou" (cliente IPC) de "chegou e foi
  recusado" (servidor).
- drivers/usb/usb_storage/usb_storage.c: escreve no /dev/tty00 as tentativas de
  TEST UNIT READY (o timeout/sleep que explica o disco nao ficar pronto) e o
  resultado da verificacao de erro, porque o MASS_MSG do driver nao chega ao
  serial.
"""
from pathlib import Path

BASE = Path("/root/minix-src/minix")

SERVER = BASE / "servers/girotron/main.c"
STORAGE = BASE / "drivers/usb/usb_storage/usb_storage.c"

SERVER_OLD = """    *reply = *request;
    get_payload(request, &payload);
    switch (request->m_type) {
    case GIROTRON_HDC_IPC_LEARN_BEGIN:
"""
SERVER_NEW = """    *reply = *request;
    get_payload(request, &payload);
    fprintf(stderr,
        "GIROTRON_HDC_IPC_TRACE: request type=%d raw_error=%d device=%s "
        "formatted=%d records=%d\\n",
        (int)request->m_type, raw_device_error,
        raw_device_path[0] != '\\0' ? raw_device_path : "(unset)",
        (int)store.raw_formatted,
        store.records == NULL ? -1 : (int)store.count);
    switch (request->m_type) {
    case GIROTRON_HDC_IPC_LEARN_BEGIN:
"""

TRACE_HELPER = """
/*===========================================================================*
 *    mass_trace_value                                                       *
 *===========================================================================*/
/*
 * Trace a labelled value on the serial line. MASS_MSG output does not reach
 * the serial port of a product boot, so the SCSI retry/timeout path writes
 * straight to /dev/tty00, the same way the usbd trace does.
 */
static void
mass_trace_value(const char *label, unsigned int value)
{
\tstatic const char prefix[] = "USBD-TRACE: ";
\tstatic const char hexdigits[] = "0123456789abcdef";
\tchar text[96];
\tint length = 0;
\tint index;
\tint fd;

\tfor (index = 0; prefix[index] != '\\0'; index++)
\t\ttext[length++] = prefix[index];
\tfor (index = 0; label[index] != '\\0' && length < 78; index++)
\t\ttext[length++] = label[index];
\ttext[length++] = '=';
\ttext[length++] = '0';
\ttext[length++] = 'x';
\tfor (index = 7; index >= 0; index--) {
\t\ttext[length + index] = hexdigits[value & 0xfu];
\t\tvalue >>= 4;
\t}
\tlength += 8;
\ttext[length++] = '\\n';
\tfd = open("/dev/tty00", O_WRONLY);
\tif (fd < 0)
\t\treturn;
\t(void)write(fd, text, (size_t)length);
\t(void)close(fd);
}

"""

STORAGE_OLD = """\tfor (repeat = 0; repeat < MAX_TEST_RETRIES; repeat++) {

\t\t/* SCSI TEST UNIT READY OUT stage */
\t\tif (mass_storage_send_scsi_cbw_out(SCSI_TEST_UNIT_READY, NULL))
\t\t\treturn EIO;
"""
STORAGE_NEW = """\tfor (repeat = 0; repeat < MAX_TEST_RETRIES; repeat++) {

\t\tmass_trace_value("usb_storage: test unit ready attempt",
\t\t\t(unsigned int)(repeat + 1));

\t\t/* SCSI TEST UNIT READY OUT stage */
\t\tif (mass_storage_send_scsi_cbw_out(SCSI_TEST_UNIT_READY, NULL)) {
\t\t\tmass_trace_value("usb_storage: CBW OUT failed", EIO);
\t\t\treturn EIO;
\t\t}
"""


def replace_once(path, old, new, label):
    text = path.read_text()
    count = text.count(old)
    if count != 1:
        print("{}: padrao {} ocorrencias".format(label, count))
        return False
    path.write_text(text.replace(old, new, 1))
    print("{}: aplicado".format(label))
    return True


def main():
    if not replace_once(SERVER, SERVER_OLD, SERVER_NEW, "hdc ipc trace"):
        return 1
    # Includes e ajudante de traco no driver de armazenamento.
    text = STORAGE.read_text()
    marker = "#include <time.h>\t\t\t/* nanosleep */\n"
    if text.count(marker) != 1:
        print("usb_storage: include de time nao encontrado")
        return 1
    text = text.replace(
        marker,
        "#include <time.h>\t\t\t/* nanosleep */\n"
        "#include <fcntl.h>\t\t\t/* open, O_WRONLY */\n"
        "#include <unistd.h>\t\t\t/* write, close */\n", 1)
    STORAGE.write_text(text)
    if not replace_once(STORAGE, STORAGE_OLD, STORAGE_NEW, "storage retry trace"):
        return 1
    # Ajudante logo depois dos includes, para estar definido antes do uso.
    text = STORAGE.read_text()
    include_anchor = "#include <unistd.h>\t\t\t/* write, close */\n"
    if text.count(include_anchor) != 1:
        print("usb_storage: include de unistd nao encontrado para ancorar")
        return 1
    text = text.replace(include_anchor, include_anchor + TRACE_HELPER, 1)
    STORAGE.write_text(text)
    print("usb_storage: ajudante de traco inserido")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
