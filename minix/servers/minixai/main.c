/*
 * ai_netd -- daemon de rede binario do subsistema minixai.
 *
 * Dois papeis no mesmo binario:
 *
 *   Master (rank 0)  escuta em TCP, aceita Slaves, envia os pesos, treina
 *                    no seu proprio shard, recolhe os gradientes e faz o
 *                    all-reduce (media) antes de aplicar o SGD.
 *   Slave (rank>0)   liga-se ao Master, recebe os pesos, treina no shard
 *                    local e devolve os gradientes.
 *
 * Regras do PROCEDIMENTO-GERAL.md que este ficheiro respeita:
 *
 *   R1  todo o diagnostico vai para /var/run/girotron-ai-netd.log (o
 *       terminal e so eco e pode nao ter leitor).
 *   R3  nenhuma espera e infinita: todas as leituras/escritas tem prazo e
 *       um caminho de saida que registra o que faltou. O daemon nunca
 *       impede o arranque (o rc lanca-o em segundo plano).
 *
 * Uma unica thread: o MINIX 3.3 nao tem pthreads no user space, por isso o
 * laco usa select() com prazo. Nao ha malloc no caminho por pacote: os
 * blocos vao directo para a arena pre-alocada, no deslocamento dst_offset.
 */

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/mman.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

#include <minix/minixai.h>
#include "mamba.h"

/* O MINIX tem MAP_PREALLOC; noutros sistemas o mmap anonimo ja reserva. */
#ifndef MAP_PREALLOC
#define MAP_PREALLOC 0
#endif

/* --------------------------------------------------------------------- *
 * Diagnostico (R1/R2)
 * --------------------------------------------------------------------- */

static int g_log_fd = -1;
static int g_quant = MINIXAI_QUANT_FP32;

/* Os dois valores tem de coincidir com minix/lib/libminixai/mamba.h. */
typedef char minixai_quant_abi_check[(MINIXAI_QUANT_TERNARY == 2 && MINIXAI_QUANT_INT8 == 1) ? 1 : -1];

static void
netd_log(const char *fmt, ...)
{
	char line[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n >= (int)sizeof(line))
		n = (int)sizeof(line) - 1;

	if (g_log_fd >= 0) {
		(void)!write(g_log_fd, line, (size_t)n);
		(void)!write(g_log_fd, "\n", 1);
	}
	/* Eco opcional: nunca e pre-condicao de nada. */
	(void)!write(2, line, (size_t)n);
	(void)!write(2, "\n", 1);
}

static void
publish_status(const char *role, int round, double loss, int peers)
{
	char content[256];
	char tmp[PATH_MAX];
	int fd;
	int n;

	n = snprintf(content, sizeof(content),
	    "role=%s\nround=%d\nloss=%.8f\npeers=%d\nsimd=%s\n",
	    role, round, loss, peers,
	    minixai_simd_name(minixai_simd_level()));
	if (n < 0 || n >= (int)sizeof(content))
		return;

	snprintf(tmp, sizeof(tmp), "%s.tmp", MINIXAI_NETD_STATUS_PATH);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return;
	(void)!write(fd, content, (size_t)n);
	close(fd);
	(void)rename(tmp, MINIXAI_NETD_STATUS_PATH);
}

/* --------------------------------------------------------------------- *
 * Tempo e I/O com prazo
 * --------------------------------------------------------------------- */

static long long
now_ms(void)
{
	struct timeval tv;

	if (gettimeofday(&tv, NULL) != 0)
		return 0;
	return (long long)tv.tv_sec * 1000 + (long long)tv.tv_usec / 1000;
}

static int
set_nonblock(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags < 0)
		return -1;
	return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* Espera por fd ate `deadline` (ms). 1 = pronto, 0 = prazo, -1 = erro. */
static int
wait_fd(int fd, int for_write, long long deadline)
{
	for (;;) {
		fd_set set;
		struct timeval tv;
		long long left = deadline - now_ms();
		int rc;

		if (left <= 0)
			return 0;
		tv.tv_sec = (time_t)(left / 1000);
		tv.tv_usec = (suseconds_t)((left % 1000) * 1000);

		FD_ZERO(&set);
		FD_SET(fd, &set);
		rc = select(fd + 1, for_write ? NULL : &set,
		    for_write ? &set : NULL, NULL, &tv);
		if (rc > 0)
			return 1;
		if (rc == 0)
			return 0;
		if (errno != EINTR)
			return -1;
	}
}

static int
read_exact(int fd, void *buf, size_t len, long long deadline)
{
	unsigned char *p = (unsigned char *)buf;

	while (len > 0) {
		ssize_t n = read(fd, p, len);

		if (n > 0) {
			p += n;
			len -= (size_t)n;
			continue;
		}
		if (n == 0)
			return 0;	/* EOF */
		if (errno == EINTR)
			continue;
		if (errno != EAGAIN && errno != EWOULDBLOCK)
			return -1;
		if (wait_fd(fd, 0, deadline) <= 0)
			return 0;
	}
	return 1;
}

static int
write_exact(int fd, const void *buf, size_t len, long long deadline)
{
	const unsigned char *p = (const unsigned char *)buf;

	while (len > 0) {
		ssize_t n = write(fd, p, len);

		if (n > 0) {
			p += n;
			len -= (size_t)n;
			continue;
		}
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
			return -1;
		if (wait_fd(fd, 1, deadline) <= 0)
			return 0;
	}
	return 1;
}

/* --------------------------------------------------------------------- *
 * Protocolo de fio
 * --------------------------------------------------------------------- */

static void
hdr_init(minixai_wire_hdr_t *h, uint16_t type, uint16_t tensor,
    uint32_t seq, uint64_t off, uint64_t len, uint64_t arg)
{
	memset(h, 0, sizeof(*h));
	h->magic = MINIXAI_WIRE_MAGIC;
	h->version = MINIXAI_WIRE_VERSION;
	h->type = type;
	h->flags = MINIXAI_FLAG_NONE;
	h->tensor_id = tensor;
	/* Preenchido por send_tensor: e o formato dos pesos deste bloco. */
	h->quant_mode = MINIXAI_QUANT_FP32;
	h->seq = seq;
	h->dst_offset = off;
	h->payload_len = len;
	h->arg = arg;
}

static int
send_msg(int fd, const minixai_wire_hdr_t *h, const void *payload,
    long long deadline)
{
	if (write_exact(fd, h, sizeof(*h), deadline) != 1)
		return 0;
	if (h->payload_len > 0 && payload != NULL)
		return write_exact(fd, payload, (size_t)h->payload_len,
		    deadline);
	return 1;
}

static int
recv_msg(int fd, minixai_wire_hdr_t *h, void *dst, size_t dst_len,
    long long deadline)
{
	int rc = read_exact(fd, h, sizeof(*h), deadline);

	if (rc != 1)
		return rc;
	if (h->magic != MINIXAI_WIRE_MAGIC ||
	    h->version != MINIXAI_WIRE_VERSION) {
		netd_log("ai_netd: cabecalho invalido (magic=%08x ver=%u)",
		    (unsigned)h->magic, (unsigned)h->version);
		return -1;
	}
	if (h->payload_len > dst_len) {
		netd_log("ai_netd: payload %lu excede destino %lu",
		    (unsigned long)h->payload_len, (unsigned long)dst_len);
		return -1;
	}
	if (h->payload_len > 0) {
		if (dst == NULL)
			return -1;
		return read_exact(fd, dst, (size_t)h->payload_len, deadline);
	}
	return 1;
}

/* --------------------------------------------------------------------- *
 * Arena de tensores
 * --------------------------------------------------------------------- */

static void *
arena_alloc(size_t bytes)
{
	void *p;

	if (bytes < MINIXAI_ARENA_MIN_BYTES)
		bytes = MINIXAI_ARENA_MIN_BYTES;
	if (bytes > MINIXAI_ARENA_MAX_BYTES)
		return NULL;

	/* MAP_PREALLOC: paginas reservadas agora -- zero page-fault depois. */
	p = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_PREALLOC, -1, 0);
	if (p == MAP_FAILED)
		return NULL;
	return p;
}

static void
publish_arena(const char *role, void *base, size_t bytes, int port)
{
	char content[192];
	char tmp[PATH_MAX];
	int fd;
	int n;

	n = snprintf(content, sizeof(content),
	    "role=%s\nbase=%p\nbytes=%lu\nport=%d\nalignment=4096\n",
	    role, base, (unsigned long)bytes, port);
	if (n < 0 || n >= (int)sizeof(content))
		return;
	snprintf(tmp, sizeof(tmp), "%s.tmp", MINIXAI_ARENA_DESCRIPTOR_PATH);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0444);
	if (fd < 0)
		return;
	(void)!write(fd, content, (size_t)n);
	close(fd);
	(void)rename(tmp, MINIXAI_ARENA_DESCRIPTOR_PATH);
}

/* --------------------------------------------------------------------- *
 * Shard de treino (data parallel)
 * --------------------------------------------------------------------- */

/*
 * Cada no treina num shard diferente da mesma tarefa sintetica -- um mapa
 * linear u -> t com ruido dependente de (rank, ronda). Deterministico, para
 * o resultado ser reproduzivel entre execucoes.
 */
static uint32_t
xorshift(uint32_t *s)
{
	uint32_t x = *s;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*s = x;
	return x;
}

static float
uni(uint32_t *s)
{
	return (float)(xorshift(s) >> 8) / 8388608.0f - 1.0f;
}

static void
make_sample(int rank, int round, int dm, float *u, float *t)
{
	uint32_t st = 0x9E3779B9u ^ (uint32_t)(rank * 7919 + round * 104729);
	int i;

	for (i = 0; i < dm; i++) {
		u[i] = uni(&st);
		t[i] = 0.5f * u[i] + 0.25f * u[(i + 1) % dm] + 0.02f * uni(&st);
	}
}

/* --------------------------------------------------------------------- *
 * Envio/recepcao de um tensor fatiado em blocos
 * --------------------------------------------------------------------- */

#define MINIXAI_CHUNK_BYTES	16384u

static size_t
chunk_of(size_t total_bytes, size_t index)
{
	size_t off = index * (size_t)MINIXAI_CHUNK_BYTES;
	size_t left = total_bytes - off;

	return left > MINIXAI_CHUNK_BYTES ? MINIXAI_CHUNK_BYTES : left;
}

/* Envia `total` bytes da arena, em blocos, como `type`. */
static int
send_tensor(int fd, void *arena, size_t total, uint16_t type, uint32_t seq,
    long long deadline)
{
	size_t off;

	for (off = 0; off < total; off += MINIXAI_CHUNK_BYTES) {
		size_t len = chunk_of(total, off / MINIXAI_CHUNK_BYTES);
		minixai_wire_hdr_t h;

		hdr_init(&h, type, 0, seq, (uint64_t)off, (uint64_t)len, 0);
		h.flags = (off + len >= total) ? MINIXAI_FLAG_LAST :
		    MINIXAI_FLAG_NONE;
		h.quant_mode = (uint16_t)g_quant;
		if (send_msg(fd, &h, (char *)arena + off, deadline) != 1)
			return 0;
	}
	return 1;
}

/* Recebe blocos de `type` para a arena ate ao bloco LAST. */
static int
recv_tensor(int fd, void *arena, size_t total, uint16_t type,
    long long deadline)
{
	for (;;) {
		minixai_wire_hdr_t h;
		char *dst;
		int rc;

		rc = read_exact(fd, &h, sizeof(h), deadline);
		if (rc != 1)
			return rc;
		if (h.magic != MINIXAI_WIRE_MAGIC ||
		    h.version != MINIXAI_WIRE_VERSION ||
		    h.type != type) {
			netd_log("ai_netd: bloco inesperado (magic=%08x "
			    "ver=%u type=%u quer=%u)", (unsigned)h.magic,
			    (unsigned)h.version, (unsigned)h.type,
			    (unsigned)type);
			return -1;
		}
		if (h.dst_offset > total ||
		    h.payload_len > total - h.dst_offset) {
			netd_log("ai_netd: bloco fora da arena "
			    "(off=%lu len=%lu)",
			    (unsigned long)h.dst_offset,
			    (unsigned long)h.payload_len);
			return -1;
		}
		dst = (char *)arena + h.dst_offset;
		if (h.payload_len > 0) {
			rc = read_exact(fd, dst, (size_t)h.payload_len,
			    deadline);
			if (rc != 1)
				return rc;
		}
		if (h.flags & MINIXAI_FLAG_LAST)
			return 1;
	}
}

/* --------------------------------------------------------------------- *
 * Treino local de um shard
 * --------------------------------------------------------------------- */

static double
train_local(minixai_mamba_t *m, int rank, int round, float *u, float *t,
    float *out, float *dy)
{
	const int dm = m->d_model;

	make_sample(rank, round, dm, u, t);
	minixai_mamba_reset_state(m);
	if (minixai_mamba_step(m, u, out) != 0)
		return -1.0;
	minixai_mamba_grad_zero(m);
	return (double)minixai_mamba_backward(m, u, t, dy);
}

/* --------------------------------------------------------------------- *
 * Master
 * --------------------------------------------------------------------- */

static int
listen_on(int port)
{
	struct sockaddr_in sa;
	int one = 1;
	int fd;

	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) {
		netd_log("ai_netd: socket: %s (%d)", strerror(errno), errno);
		return -1;
	}
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_ANY);
	sa.sin_port = htons((uint16_t)port);

	if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		netd_log("ai_netd: bind %d: %s (%d)", port, strerror(errno),
		    errno);
		close(fd);
		return -1;
	}
	if (listen(fd, MINIXAI_MAX_SLAVES) != 0) {
		netd_log("ai_netd: listen: %s (%d)", strerror(errno), errno);
		close(fd);
		return -1;
	}
	set_nonblock(fd);
	return fd;
}

static int
accept_one(int lfd, long long deadline)
{
	for (;;) {
		struct sockaddr_in peer;
		socklen_t plen = sizeof(peer);
		int fd = accept(lfd, (struct sockaddr *)&peer, &plen);

		if (fd >= 0) {
			int one = 1;

			set_nonblock(fd);
			setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one,
			    sizeof(one));
			netd_log("ai_netd: ligacao de %s:%u",
			    inet_ntoa(peer.sin_addr),
			    (unsigned)ntohs(peer.sin_port));
			return fd;
		}
		if (errno != EAGAIN && errno != EWOULDBLOCK &&
		    errno != EINTR) {
			netd_log("ai_netd: accept: %s (%d)", strerror(errno),
			    errno);
			return -1;
		}
		if (wait_fd(lfd, 0, deadline) <= 0)
			return -1;
	}
}

static int
master_run(int port, int nodes, int rounds, float lr, minixai_mamba_t *m,
    void *arena, size_t arena_bytes)
{
	int slaves[MINIXAI_MAX_SLAVES];
	int nslaves = 0;
	int lfd;
	int i, k;
	size_t wc = minixai_mamba_weight_count(m);
	size_t wbytes = wc * sizeof(float);
	minixai_mamba_t *scratch;
	float *u, *t, *out, *dy;
	long long deadline;
	double loss = 0.0;

	if (wbytes > arena_bytes) {
		netd_log("ai_netd: arena %lu < pesos %lu",
		    (unsigned long)arena_bytes, (unsigned long)wbytes);
		return 1;
	}
	scratch = minixai_mamba_create(m->d_model, m->d_state, m->d_conv,
	    m->dt_rank);
	u = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	t = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	out = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	dy = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	if (scratch == NULL || u == NULL || t == NULL || out == NULL ||
	    dy == NULL) {
		netd_log("ai_netd: sem memoria para o master");
		return 1;
	}

	lfd = listen_on(port);
	if (lfd < 0)
		return 1;
	publish_arena("master", arena, arena_bytes, port);
	netd_log("ai_netd: master a escutar na porta %d (espera %d slave(s))",
	    port, nodes - 1);

	deadline = now_ms() + 180000;
	while (nslaves < nodes - 1) {
		int fd = accept_one(lfd, deadline);
		minixai_wire_hdr_t h;
		minixai_hello_t hello;
		minixai_hello_t ack;

		if (fd < 0) {
			netd_log("ai_netd: prazo esgotado a espera de Slaves; "
			    "arranco com %d no(s)", nslaves + 1);
			break;
		}
		if (recv_msg(fd, &h, &hello, sizeof(hello), deadline) != 1 ||
		    h.type != MSG_HELLO) {
			netd_log("ai_netd: HELLO invalido de um Slave");
			close(fd);
			continue;
		}
		memset(&ack, 0, sizeof(ack));
		ack.role = MINIXAI_ROLE_MASTER;
		ack.ncpus = hello.ncpus;
		ack.arena_bytes = (uint32_t)arena_bytes;
		ack.rank = (uint32_t)(nslaves + 1);
		snprintf(ack.host, sizeof(ack.host), "master");
		hdr_init(&h, MSG_HELLO_ACK, 0, 0, 0, sizeof(ack), 0);
		if (send_msg(fd, &h, &ack, deadline) != 1) {
			netd_log("ai_netd: falhou HELLO_ACK");
			close(fd);
			continue;
		}
		slaves[nslaves++] = fd;
		netd_log("ai_netd: slave rank %d registado (%d no(s))",
		    nslaves, nslaves + 1);
	}

	if (nslaves == 0)
		netd_log("ai_netd: SEM slaves; o master treina sozinho");

	for (i = 0; i < rounds; i++) {
		long long rdl = now_ms() + 120000;
		double slave_loss_sum = 0.0;

		if (minixai_mamba_export_weights(m, (float *)arena, wc) != wc) {
			netd_log("ai_netd: export de pesos falhou");
			break;
		}
		for (k = 0; k < nslaves; k++) {
			if (send_tensor(slaves[k], arena, wbytes,
			    MSG_WEIGHTS_CHUNK, (uint32_t)i, rdl) != 1) {
				netd_log("ai_netd: falhou envio de pesos ao "
				    "slave %d", k);
				goto done;
			}
		}
		for (k = 0; k < nslaves; k++) {
			minixai_wire_hdr_t bh;

			hdr_init(&bh, MSG_BARRIER, 0, (uint32_t)i, 0, 0, 0);
			if (send_msg(slaves[k], &bh, NULL, rdl) != 1) {
				netd_log("ai_netd: falhou BARRIER ao slave %d",
				    k);
				goto done;
			}
		}

		loss = train_local(m, 0, i, u, t, out, dy);

		for (k = 0; k < nslaves; k++) {
			minixai_wire_hdr_t dh;
			float sl = 0.0f;

			if (recv_tensor(slaves[k], arena, wbytes,
			    MSG_GRAD_CHUNK, rdl) != 1) {
				netd_log("ai_netd: falhou recepcao de "
				    "gradientes do slave %d", k);
				goto done;
			}
			if (recv_msg(slaves[k], &dh, NULL, 0, rdl) != 1 ||
			    dh.type != MSG_DONE) {
				netd_log("ai_netd: DONE em falta do slave %d",
				    k);
				goto done;
			}
			memcpy(&sl, &dh.arg, sizeof(sl));
			slave_loss_sum += (double)sl;

			if (minixai_mamba_import_grads(scratch,
			    (const float *)arena, wc) != wc) {
				netd_log("ai_netd: import de gradientes falhou");
				goto done;
			}
			minixai_mamba_accumulate_grads(m, scratch, 1.0f);
		}

		minixai_mamba_allreduce_average(m, nslaves + 1);
		minixai_mamba_sgd(m, lr);
		/* Os pesos mudaram: os buffers quantizados do proximo forward
		 * tem de reflectir o SGD (o backward e sempre FP32, STE). */
		if (g_quant != MINIXAI_QUANT_FP32)
			(void)minixai_mamba_requantize(m);

		if (i == 0 || ((i + 1) % 10) == 0) {
			netd_log("ai_netd: ronda %d/%d perda_master=%.6f "
			    "perda_slaves=%.6f simd=%s", i + 1, rounds, loss,
			    nslaves > 0 ? slave_loss_sum / nslaves : 0.0,
			    minixai_simd_name(m->simd));
			publish_status("master", i + 1, loss, nslaves + 1);
		}
	}

done:
	for (i = 0; i < nslaves; i++) {
		minixai_wire_hdr_t qh;

		hdr_init(&qh, MSG_QUIT, 0, 0, 0, 0, 0);
		(void)send_msg(slaves[i], &qh, NULL, now_ms() + 5000);
		close(slaves[i]);
	}
	close(lfd);
	netd_log("ai_netd: master terminou; checksum %016llx",
	    (unsigned long long)minixai_mamba_checksum(m));

	free(u);
	free(t);
	free(out);
	free(dy);
	minixai_mamba_free(scratch);
	return 0;
}

/* --------------------------------------------------------------------- *
 * Slave
 * --------------------------------------------------------------------- */

static int
connect_to(const char *ip, int port, long long deadline)
{
	struct sockaddr_in sa;

	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_port = htons((uint16_t)port);
	if (inet_aton(ip, &sa.sin_addr) == 0) {
		netd_log("ai_netd: endereco invalido: %s", ip);
		return -1;
	}

	for (;;) {
		int one = 1;
		int fd = socket(AF_INET, SOCK_STREAM, 0);

		if (fd < 0) {
			netd_log("ai_netd: socket: %s (%d)", strerror(errno),
			    errno);
			return -1;
		}
		if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
			set_nonblock(fd);
			setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one,
			    sizeof(one));
			return fd;
		}
		if (errno != EINPROGRESS && errno != EAGAIN &&
		    errno != EWOULDBLOCK && errno != ECONNREFUSED &&
		    errno != EINTR) {
			netd_log("ai_netd: connect %s:%d: %s (%d)", ip, port,
			    strerror(errno), errno);
			close(fd);
			return -1;
		}
		close(fd);
		if (now_ms() + 1000 > deadline) {
			netd_log("ai_netd: prazo a tentar ligar a %s:%d", ip,
			    port);
			return -1;
		}
		(void)usleep(500000);
	}
}

static int
slave_run(const char *ip, int port, int rounds, minixai_mamba_t *m,
    void *arena, size_t arena_bytes)
{
	size_t wc = minixai_mamba_weight_count(m);
	size_t wbytes = wc * sizeof(float);
	float *u, *t, *out, *dy;
	long long deadline;
	int fd;
	int round = 0;
	minixai_wire_hdr_t h;
	minixai_hello_t hello, ack;
	int done = 0;

	if (wbytes > arena_bytes) {
		netd_log("ai_netd: arena %lu < pesos %lu",
		    (unsigned long)arena_bytes, (unsigned long)wbytes);
		return 1;
	}
	u = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	t = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	out = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	dy = (float *)malloc(sizeof(float) * (size_t)m->d_model);
	if (u == NULL || t == NULL || out == NULL || dy == NULL) {
		netd_log("ai_netd: sem memoria para o slave");
		return 1;
	}

	deadline = now_ms() + 180000;
	fd = connect_to(ip, port, deadline);
	if (fd < 0)
		return 1;
	publish_arena("slave", arena, arena_bytes, port);

	memset(&hello, 0, sizeof(hello));
	hello.role = MINIXAI_ROLE_SLAVE;
	hello.ncpus = 1;
	hello.arena_bytes = (uint32_t)arena_bytes;
	hello.rank = 0;
	snprintf(hello.host, sizeof(hello.host), "slave");
	hdr_init(&h, MSG_HELLO, 0, 0, 0, sizeof(hello), 0);
	if (send_msg(fd, &h, &hello, deadline) != 1) {
		netd_log("ai_netd: falhou HELLO");
		return 1;
	}
	if (recv_msg(fd, &h, &ack, sizeof(ack), deadline) != 1 ||
	    h.type != MSG_HELLO_ACK) {
		netd_log("ai_netd: falhou HELLO_ACK do master");
		return 1;
	}
	netd_log("ai_netd: slave rank %u ligado a %s:%d (arena %lu B)",
	    (unsigned)ack.rank, ip, port, (unsigned long)arena_bytes);

	while (!done) {
		/* Cabecalho apenas: o payload e lido no ramo respectivo. */
		if (read_exact(fd, &h, sizeof(h), now_ms() + 200000) != 1) {
			netd_log("ai_netd: master fechou ou prazo");
			break;
		}
		if (h.magic != MINIXAI_WIRE_MAGIC ||
		    h.version != MINIXAI_WIRE_VERSION) {
			netd_log("ai_netd: cabecalho invalido do master");
			break;
		}
		switch (h.type) {
		case MSG_WEIGHTS_CHUNK:
			/* O bloco vai directo para arena + dst_offset. */
			{
				char *dst = (char *)arena + h.dst_offset;
				size_t left = wbytes > h.dst_offset ?
				    wbytes - (size_t)h.dst_offset : 0;

				if (h.payload_len > left ||
				    read_exact(fd, dst,
				    (size_t)h.payload_len,
				    now_ms() + 60000) != 1) {
					netd_log("ai_netd: bloco de pesos "
					    "invalido");
					done = 1;
					break;
				}
				/* O formato vem declarado no bloco. */
				if ((h.flags & MINIXAI_FLAG_LAST) &&
				    h.quant_mode != (uint16_t)g_quant)
					netd_log("ai_netd: bloco em modo %u, "
					    "no em modo %d",
					    (unsigned)h.quant_mode, g_quant);
			}
			break;
		case MSG_BARRIER:
		{
			double loss;
			minixai_wire_hdr_t ch;

			if (minixai_mamba_import_weights(m,
			    (const float *)arena, wc) != wc) {
				netd_log("ai_netd: import de pesos falhou");
				done = 1;
				break;
			}
			loss = train_local(m, 1 + round, (int)h.seq, u, t, out,
			    dy);
			if (minixai_mamba_export_grads(m, (float *)arena,
			    wc) != wc) {
				netd_log("ai_netd: export de gradientes "
				    "falhou");
				done = 1;
				break;
			}
			if (send_tensor(fd, arena, wbytes, MSG_GRAD_CHUNK,
			    h.seq, now_ms() + 60000) != 1) {
				netd_log("ai_netd: falhou envio de "
				    "gradientes");
				done = 1;
				break;
			}
			{
				float lf = (float)loss;

				hdr_init(&ch, MSG_DONE, 0, h.seq, 0, 0, 0);
				memcpy(&ch.arg, &lf, sizeof(lf));
			}
			if (send_msg(fd, &ch, NULL,
			    now_ms() + 60000) != 1) {
				netd_log("ai_netd: falhou DONE");
				done = 1;
				break;
			}
			round++;
			if (round == 1 || (round % 10) == 0) {
				netd_log("ai_netd: slave ronda %d perda=%.6f",
				    round, loss);
				publish_status("slave", round, loss, 2);
			}
			break;
		}
		case MSG_QUIT:
			netd_log("ai_netd: QUIT do master apos %d ronda(s)",
			    round);
			done = 1;
			break;
		default:
			netd_log("ai_netd: mensagem inesperada tipo %u",
			    (unsigned)h.type);
			done = 1;
			break;
		}
		(void)rounds;
	}

	close(fd);
	netd_log("ai_netd: slave terminou; checksum %016llx",
	    (unsigned long long)minixai_mamba_checksum(m));
	free(u);
	free(t);
	free(out);
	free(dy);
	return 0;
}

/* --------------------------------------------------------------------- *
 * main
 * --------------------------------------------------------------------- */

static void
usage(void)
{
	fprintf(stderr,
	    "uso: ai_netd --role master|slave [opcoes]\n"
	    "  --role master|slave   papel do no (omissao: master)\n"
	    "  --port N              porta TCP (omissao: %d)\n"
	    "  --master IP           IP do master (obrigatorio no slave)\n"
	    "  --nodes N             numero total de nos (omissao: 2)\n"
	    "  --rounds N            rondas de treino (omissao: 100)\n"
	    "  --lr F                taxa de aprendizagem (omissao: 0.02)\n"
	    "  --dm N --ds N --dc N --dr N  dimensoes do modelo\n",
	    MINIXAI_DEFAULT_PORT);
}

int
main(int argc, char **argv)
{
	const char *role = "master";
	const char *master_ip = "10.0.0.1";
	int port = MINIXAI_DEFAULT_PORT;
	int nodes = 2;
	int rounds = 100;
	int dm = 32, ds = 16, dc = 4, dr = 8;
	float lr = 0.02f;
	minixai_mamba_t *m;
	void *arena;
	size_t arena_bytes;
	int i;
	int rc;

	g_log_fd = open(MINIXAI_NETD_LOG_PATH,
	    O_WRONLY | O_CREAT | O_TRUNC, 0644);

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;

		if (strcmp(a, "--role") == 0 && v != NULL) {
			role = v;
			i++;
		} else if (strcmp(a, "--port") == 0 && v != NULL) {
			port = atoi(v);
			i++;
		} else if (strcmp(a, "--master") == 0 && v != NULL) {
			master_ip = v;
			i++;
		} else if (strcmp(a, "--nodes") == 0 && v != NULL) {
			nodes = atoi(v);
			i++;
		} else if (strcmp(a, "--rounds") == 0 && v != NULL) {
			rounds = atoi(v);
			i++;
		} else if (strcmp(a, "--lr") == 0 && v != NULL) {
			lr = (float)atof(v);
			i++;
		} else if (strcmp(a, "--dm") == 0 && v != NULL) {
			dm = atoi(v);
			i++;
		} else if (strcmp(a, "--ds") == 0 && v != NULL) {
			ds = atoi(v);
			i++;
		} else if (strcmp(a, "--dc") == 0 && v != NULL) {
			dc = atoi(v);
			i++;
		} else if (strcmp(a, "--dr") == 0 && v != NULL) {
			dr = atoi(v);
			i++;
		} else if (strcmp(a, "--quant") == 0 && v != NULL) {
			if (strcmp(v, "ternary") == 0)
				g_quant = MINIXAI_QUANT_TERNARY;
			else if (strcmp(v, "int8") == 0)
				g_quant = MINIXAI_QUANT_INT8;
			else
				g_quant = MINIXAI_QUANT_FP32;
			i++;
		} else {
			usage();
			return 2;
		}
	}
	if (nodes < 1)
		nodes = 1;
	if (nodes > MINIXAI_MAX_SLAVES + 1)
		nodes = MINIXAI_MAX_SLAVES + 1;
	if (rounds < 1)
		rounds = 1;
	if (dc < 1 || dc > 8)
		dc = 4;
	if (dr < 1 || dr > dm)
		dr = (dm >= 8) ? 8 : dm;

	netd_log("ai_netd: arranque role=%s port=%d nodes=%d rounds=%d "
	    "modelo dm=%d ds=%d dc=%d dr=%d lr=%.4f simd=%s quant=%s", role,
	    port, nodes, rounds, dm, ds, dc, dr, (double)lr,
	    minixai_simd_name(minixai_simd_level()), minixai_quant_name(g_quant));

	m = minixai_mamba_create(dm, ds, dc, dr);
	if (m == NULL) {
		netd_log("ai_netd: modelo invalido (dm=%d ds=%d dc=%d dr=%d)",
		    dm, ds, dc, dr);
		return 1;
	}
	/*
	 * Pesos iniciais deterministas e pequenos. Sem isto o modelo nasce a
	 * zero (minixai_mamba_create zera) e a quantizacao nao teria nada
	 * para quantizar nas primeiras rondas.
	 */
	{
		unsigned int seed = 0x1234ABCDu;
		size_t k, wc0 = minixai_mamba_weight_count(m);
		float *w0 = (float *)malloc(sizeof(float) * wc0);

		if (w0 != NULL) {
			for (k = 0; k < wc0; k++) {
				seed = seed * 1103515245u + 12345u;
				w0[k] = ((float)((seed >> 16) & 0x7ff) /
				    1024.0f - 1.0f) * 0.1f;
			}
			(void)minixai_mamba_import_weights(m, w0, wc0);
			free(w0);
		}
	}
	if (minixai_mamba_grad_alloc(m) != 0) {
		netd_log("ai_netd: sem memoria para gradientes");
		minixai_mamba_free(m);
		return 1;
	}
	if (minixai_mamba_set_quant_mode(m, g_quant) != 0) {
		netd_log("ai_netd: modo quant=%d nao suportado; fico em fp32",
		    g_quant);
		g_quant = MINIXAI_QUANT_FP32;
		(void)minixai_mamba_set_quant_mode(m, g_quant);
	}

	arena_bytes = (size_t)minixai_mamba_weight_count(m) * sizeof(float) +
	    4096u;
	arena = arena_alloc(arena_bytes);
	if (arena == NULL) {
		netd_log("ai_netd: falhou arena de %lu bytes",
		    (unsigned long)arena_bytes);
		minixai_mamba_free(m);
		return 1;
	}

	if (strcmp(role, "slave") == 0)
		rc = slave_run(master_ip, port, rounds, m, arena,
		    arena_bytes);
	else
		rc = master_run(port, nodes, rounds, lr, m, arena,
		    arena_bytes);

	(void)munmap(arena, arena_bytes);
	minixai_mamba_free(m);
	if (g_log_fd >= 0)
		close(g_log_fd);
	return rc;
}

