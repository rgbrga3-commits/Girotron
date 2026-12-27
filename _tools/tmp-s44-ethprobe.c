/* S44 (2026-12-22): sonda minima do /dev/eth0 e /dev/ip0 do inet legado.
 * Repete os passos do dhcpd (open + NWIOGETHSTAT) para ver onde falha.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <minix/syslib.h>
#include <minix/com.h>
#include <machine/archtypes.h>
#include <machine/pci.h>
#include <net/gen/in.h>
#include <net/gen/ether.h>
#include <net/gen/eth_io.h>
#include <net/gen/ip_io.h>

static void show(const char *what, int r)
{
	printf("ethprobe: %s r=%d errno=%d (%s)\n", what, r, errno,
	    strerror(errno));
	fflush(stdout);
}

/* S44G: o tsc_calibrate() dos drivers (e1000/fxp/ti1225/ahci) pede
 * sys_getcpuinfo() com um buffer de CONFIG_MAX_CPUS=1 entradas (16 bytes) do
 * lado do utilizador, mas o kernel (CONFIG_SMP, CONFIG_MAX_CPUS=4) copia
 * sizeof(cpu_info) = 4 entradas = 64 bytes -> 48 bytes de escrita fora do
 * buffer, na pilha do chamador.  Aqui ve-se o estrago num canario.
 */
struct cpuing {
	struct cpu_info ci;
	unsigned int canary[4];
};

static void cpuinfo_test(void)
{
	static struct cpuing bx;
	int i, r;

	for (i = 0; i < 4; i++)
		bx.canary[i] = 0xA5A5A5A5u;
	bx.ci.freq = 0;
	errno = 0;
	r = sys_getinfo(GET_CPUINFO, &bx.ci, 0, 0, 0);
	printf("ethprobe: GET_CPUINFO r=%d errno=%d freq=%u canary=%08x %08x"
	    " %08x %08x\n", r, errno, (unsigned) bx.ci.freq,
	    bx.canary[0], bx.canary[1], bx.canary[2], bx.canary[3]);
	printf("ethprobe: GET_CPUINFO sizeof(cpu_info)=%u\n",
	    (unsigned) sizeof(struct cpu_info));
	fflush(stdout);
}

/* S44M (2026-12-22): o DL_CONF de TODOS os drivers de rede (rtl8139, e1000)
 * fica pendurado no primeiro pci_*(): pci_init() -> ipc_sendrec ao servico
 * pci (BUSC_PCI_INIT).  Aqui faz-se o mesmo caminho, passo a passo, a
 * escrever no serial: se ficar preso, o passo anterior diz onde.
 */
static void pci_test(void)
{
	int devind, r, n;
	u16_t vid, did;
	char *name;

	printf("ethprobe: pci: a chamar pci_init()\n");
	fflush(stdout);
	pci_init();
	printf("ethprobe: pci: pci_init() ok\n");
	fflush(stdout);

	n = 0;
	r = pci_first_dev(&devind, &vid, &did);
	printf("ethprobe: pci_first_dev r=%d\n", r);
	fflush(stdout);
	while (r == 1 && n < 40) {
		name = pci_dev_name(vid, did);
		printf("ethprobe: pci[%d] %04x:%04x %s slot=%s\n", n,
		    (unsigned) vid, (unsigned) did, name ? name : "?",
		    pci_slot_name(devind) ? pci_slot_name(devind) : "?");
		fflush(stdout);
		n++;
		r = pci_next_dev(&devind, &vid, &did);
	}
	printf("ethprobe: pci: fim (%d dispositivos, r=%d)\n", n, r);
	fflush(stdout);
}

int main(int argc, char **argv)
{
	int fd, r;
	nwio_ethstat_t st;
	nwio_ipconf_t ipc;
	char *logname;

	/* S44N: como servico o stdout vai para o console do RS (invisivel no
	 * serial); com ETHPROBE_LOG=<ficheiro> a saida vai para esse ficheiro
	 * (o servico tem de ter `vfs` na lista ipc).  Sem buffer para o que ja'
	 * foi escrito aparecer mesmo que o processo fique preso depois.
	 *
	 * S44O: `service ... -args X=Y` passa X=Y em argv (r_args -> r_argv em
	 * rs/manager.c), NAO no ambiente -- o getenv("ETHPROBE_LOG") era NULL na
	 * primeira tentativa (S44N: o log nunca foi criado, o `service up`
	 * devolveu 215 porque o ethprobe morreu no pci_init sem saida visivel).
	 * Aqui aceita-se o primeiro argv, com ou sem o prefixo "ETHPROBE_LOG=".
	 */
	setvbuf(stdout, NULL, _IONBF, 0);
	logname = getenv("ETHPROBE_LOG");
	if ((logname == NULL || logname[0] == '\0') && argc > 1)
		logname = argv[1];
	if (logname != NULL && strncmp(logname, "ETHPROBE_LOG=", 13) == 0)
		logname += 13;
	if (logname != NULL && logname[0] != '\0') {
		if (freopen(logname, "w", stdout) == NULL)
			logname = NULL;
	}
	if (logname == NULL || logname[0] == '\0')
		printf("ethprobe: sem log; saida no stdout do servico\n");

	printf("ethprobe: inicio\n");
	fflush(stdout);
	cpuinfo_test();
	pci_test();
	errno = 0;
	fd = open("/dev/eth0", O_RDWR);
	show("open /dev/eth0", fd);
	if (fd >= 0) {
		errno = 0;
		memset(&st, 0, sizeof(st));
		r = ioctl(fd, NWIOGETHSTAT, &st);
		show("ioctl NWIOGETHSTAT", r);
		if (r == 0)
			printf("ethprobe: mac %02x:%02x:%02x:%02x:%02x:%02x\n",
			    st.nwes_addr.ea_addr[0], st.nwes_addr.ea_addr[1],
			    st.nwes_addr.ea_addr[2], st.nwes_addr.ea_addr[3],
			    st.nwes_addr.ea_addr[4], st.nwes_addr.ea_addr[5]);
		close(fd);
	}
	errno = 0;
	fd = open("/dev/ip0", O_RDWR);
	show("open /dev/ip0", fd);
	if (fd >= 0) {
		errno = 0;
		r = ioctl(fd, NWIOGIPCONF, &ipc);
		show("ioctl NWIOGIPCONF", r);
		if (r == 0)
			printf("ethprobe: ip flags=0x%lx addr=0x%08lx mask=0x%08lx mtu=%u\n",
			    (unsigned long) ipc.nwic_flags,
			    (unsigned long) ipc.nwic_ipaddr,
			    (unsigned long) ipc.nwic_netmask,
			    (unsigned) ipc.nwic_mtu);
		close(fd);
	}
	errno = 0;
	fd = open("/dev/udp0", O_RDWR);
	show("open /dev/udp0", fd);
	if (fd >= 0)
		close(fd);
	printf("ethprobe: fim\n");
	fflush(stdout);
	return 0;
}
