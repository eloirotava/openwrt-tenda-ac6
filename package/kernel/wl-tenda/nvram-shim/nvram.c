// SPDX-License-Identifier: GPL-2.0
/*
 * libnvram.so substituta para o nas/eapd de fabrica (uClibc) no OpenWrt:
 * a da Tenda le /dev/nvram, que o 6.12 nao tem.  Esta le "chave=valor" de
 * NVRAM_FILE uma vez; set/unset ficam so na memoria, commit nao grava.
 *
 * Compila com o gcc do SDK (musl) mas liga contra a libc.so.0 da Tenda:
 * so usa funcoes C basicas, que tem a mesma ABI (EABI) nas duas libc.
 */
#include <stddef.h>

#define NVRAM_FILE	"/tmp/nvram.txt"
/* se existir, cada nvram_get vai para NVRAM_LOG ("nome=valor" ou "nome?") */
#define NVRAM_DEBUG	"/tmp/nvram.debug"
#define NVRAM_LOG	"/tmp/nvram.log"
#define NVRAM_MAX	32768

extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, unsigned long n);
extern int close(int fd);
extern long write(int fd, const void *buf, unsigned long n);
extern void *malloc(unsigned long n);
extern void free(void *p);
extern int strcmp(const char *a, const char *b);
extern unsigned long strlen(const char *s);
extern void *memcpy(void *d, const void *s, unsigned long n);

struct nv {
	struct nv	*next;
	char		*name;
	char		*value;
};

static struct nv *nv_list;
static int nv_loaded;
static int nv_logfd = -1;

static void nv_log(const char *name, const char *value)
{
	if (nv_logfd < 0)
		return;
	write(nv_logfd, name, strlen(name));
	if (value) {
		write(nv_logfd, "=", 1);
		write(nv_logfd, value, strlen(value));
	} else {
		write(nv_logfd, "?", 1);
	}
	write(nv_logfd, "\n", 1);
}

static char *nv_dup(const char *s, unsigned long n)
{
	char *d = malloc(n + 1);

	if (d) {
		memcpy(d, s, n);
		d[n] = 0;
	}
	return d;
}

static struct nv *nv_find(const char *name)
{
	struct nv *e;

	for (e = nv_list; e; e = e->next)
		if (!strcmp(e->name, name))
			return e;
	return NULL;
}

static int nv_put(const char *name, unsigned long nlen, const char *val,
	unsigned long vlen)
{
	struct nv *e;
	char *n = nv_dup(name, nlen), *v = nv_dup(val, vlen);

	if (!n || !v)
		goto err;
	e = nv_find(n);
	if (e) {
		free(e->value);
		e->value = v;
		free(n);
		return 0;
	}
	e = malloc(sizeof(*e));
	if (!e)
		goto err;
	e->name = n;
	e->value = v;
	e->next = nv_list;
	nv_list = e;
	return 0;
err:
	free(n);
	free(v);
	return -1;
}

static void nv_load(void)
{
	char *buf, *p, *end, *eq, *nl;
	long n, tot = 0;
	int fd;

	nv_loaded = 1;
	fd = open(NVRAM_DEBUG, 0);
	if (fd >= 0) {
		close(fd);
		/* O_WRONLY | O_CREAT | O_APPEND (ARM) */
		nv_logfd = open(NVRAM_LOG, 01 | 0100 | 02000, 0644);
	}
	fd = open(NVRAM_FILE, 0);
	if (fd < 0)
		return;
	buf = malloc(NVRAM_MAX);
	if (!buf) {
		close(fd);
		return;
	}
	while (tot < NVRAM_MAX && (n = read(fd, buf + tot, NVRAM_MAX - tot)) > 0)
		tot += n;
	close(fd);

	for (p = buf, end = buf + tot; p < end; p = nl + 1) {
		for (nl = p; nl < end && *nl != '\n'; nl++)
			;
		for (eq = p; eq < nl && *eq != '='; eq++)
			;
		if (eq > p && eq < nl && *p != '#')
			nv_put(p, eq - p, eq + 1, nl - eq - 1);
	}
	free(buf);
}

int nvram_init(void *unused)
{
	if (!nv_loaded)
		nv_load();
	return 0;
}

char *nvram_get(const char *name)
{
	struct nv *e;

	if (!nv_loaded)
		nv_load();
	e = name ? nv_find(name) : NULL;
	if (name)
		nv_log(name, e ? e->value : NULL);
	return e ? e->value : NULL;
}

int nvram_set(const char *name, const char *value)
{
	if (!nv_loaded)
		nv_load();
	if (!name)
		return -1;
	if (!value)
		value = "";
	return nv_put(name, strlen(name), value, strlen(value));
}

int nvram_unset(const char *name)
{
	struct nv **pp, *e;

	if (!nv_loaded)
		nv_load();
	for (pp = &nv_list; (e = *pp); pp = &e->next) {
		if (!strcmp(e->name, name)) {
			*pp = e->next;
			free(e->name);
			free(e->value);
			free(e);
			break;
		}
	}
	return 0;
}

/* "nome=valor\0...\0\0", como a original */
int nvram_getall(char *buf, int count)
{
	struct nv *e;
	unsigned long nl, vl;
	int len = 0;

	if (!nv_loaded)
		nv_load();
	if (count < 2)
		return -1;
	for (e = nv_list; e; e = e->next) {
		nl = strlen(e->name);
		vl = strlen(e->value);
		if (len + nl + vl + 3 > (unsigned long)count)
			break;
		memcpy(buf + len, e->name, nl);
		buf[len + nl] = '=';
		memcpy(buf + len + nl + 1, e->value, vl);
		len += nl + vl + 2;
		buf[len - 1] = 0;
	}
	buf[len] = 0;
	return 0;
}

int nvram_commit(void)
{
	return 0;
}

int nvram_get_bitflag(const char *name, int bit)
{
	const char *v = nvram_get(name);
	unsigned long n = 0;

	for (; v && *v >= '0' && *v <= '9'; v++)
		n = n * 10 + (*v - '0');
	return (n >> bit) & 1;
}

int nvram_set_bitflag(const char *name, int bit, int value)
{
	return 0;
}
