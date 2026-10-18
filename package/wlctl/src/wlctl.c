// SPDX-License-Identifier: GPL-2.0
/*
 * wlctl - subconjunto do utilitario "wl" da Broadcom para o handler do
 * netifd (/lib/netifd/wireless/broadcom.sh) do Tenda AC6.  O wl de fabrica
 * (uClibc, 750 KB) nao cabe na flash de 8 MB junto com o resto; aqui so os
 * comandos que o handler usa, direto nos ioctls do driver (SIOCDEVPRIVATE
 * com wl_ioctl_t, como o wl original).
 *
 * Uso: wl -i <ifname> <comando> [argumento]
 *   up | down | isup
 *   ap|infra|auth|closed|wsec|wpa_auth|eap <n>
 *   ssid <ssid> | chanspec <ch>[l|u|/80] | country <cc>
 *   txpwr1 -o -d <dBm> | <iovar inteiro> <n> (ex.: pktc 0, mbss 1)
 *   ssid -C <n> <ssid>         cria/renomeia o BSS extra n (netdev wlX.n)
 *   bss -C <n> up|down         liga/desliga o BSS extra n
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <net/if.h>
#include <linux/sockios.h>

/* wlioctl_defs.h do wl 9.10 */
#define WLC_UP			2
#define WLC_DOWN		3
#define WLC_SET_INFRA		20
#define WLC_SET_AUTH		22
#define WLC_SET_SSID		26
#define WLC_SET_CLOSED		68
#define WLC_SET_AP		118
#define WLC_SET_EAP_RESTRICT	120
#define WLC_SET_WSEC		134
#define WLC_GET_UP		162
#define WLC_SET_WPA_AUTH	165
#define WLC_SET_VAR		263

/* bcmwifi_channels.h (chanspec de 16 bits do d11ac) */
#define CS_BAND_2G		0x0000
#define CS_BAND_5G		0xc000
#define CS_BW_20		0x1000
#define CS_BW_40		0x1800
#define CS_BW_80		0x2000
#define CS_SB_SHIFT		8

#define TXPWR_OVERRIDE		(1u << 31)

struct wl_ioctl {
	unsigned int cmd;
	void *buf;
	unsigned int len;
	uint8_t set;
	unsigned int used;
	unsigned int needed;
};

static const char *ifname;

static int wl_ioctl(int cmd, void *buf, unsigned int len, int set)
{
	struct wl_ioctl ioc = { .cmd = cmd, .buf = buf, .len = len, .set = set };
	struct ifreq ifr;
	int s, ret;

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
	ifr.ifr_data = (void *)&ioc;
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		return -1;
	ret = ioctl(s, SIOCDEVPRIVATE, &ifr);
	close(s);
	return ret;
}

static int set_int(int cmd, int32_t v)
{
	return wl_ioctl(cmd, &v, sizeof(v), 1);
}

/* iovar: "nome\0" seguido do valor, num so buffer */
static int set_var(const char *name, const void *val, unsigned int vlen)
{
	char buf[256];
	unsigned int n = strlen(name) + 1;

	if (n + vlen > sizeof(buf))
		return -1;
	memcpy(buf, name, n);
	memcpy(buf + n, val, vlen);
	return wl_ioctl(WLC_SET_VAR, buf, n + vlen, 1);
}

/* "6", "6l"/"6u" (40 MHz, primario abaixo/acima), "36/80" */
static int parse_chanspec(const char *s, uint32_t *cs)
{
	char *end;
	long ch = strtol(s, &end, 10);
	uint32_t band;
	int center, sb;

	if (ch <= 0 || ch > 200)
		return -1;
	band = ch <= 14 ? CS_BAND_2G : CS_BAND_5G;
	if (!*end) {
		*cs = band | CS_BW_20 | ch;
	} else if (!strcmp(end, "l") || !strcmp(end, "u")) {
		center = *end == 'l' ? ch + 2 : ch - 2;
		sb = *end == 'l' ? 0 : 1;
		*cs = band | CS_BW_40 | (sb << CS_SB_SHIFT) | center;
	} else if (!strcmp(end, "/80") && band == CS_BAND_5G) {
		/* blocos de 80 MHz: 36-48, 52-64, 100-112, 116-128, 132-144, 149-161 */
		int base = ch >= 149 ? 149 : 36 + ((ch - 36) / 16) * 16;

		center = base + 6;
		sb = (ch - base) / 4;
		if (sb < 0 || sb > 3)
			return -1;
		*cs = band | CS_BW_80 | (sb << CS_SB_SHIFT) | center;
	} else {
		return -1;
	}
	return 0;
}

static int usage(void)
{
	fprintf(stderr, "uso: wl -i <ifname> <comando> [argumento]\n");
	return 1;
}

int main(int argc, char **argv)
{
	static const struct { const char *name; int cmd; } ints[] = {
		{ "ap", WLC_SET_AP }, { "infra", WLC_SET_INFRA },
		{ "auth", WLC_SET_AUTH }, { "closed", WLC_SET_CLOSED },
		{ "wsec", WLC_SET_WSEC }, { "wpa_auth", WLC_SET_WPA_AUTH },
		{ "eap", WLC_SET_EAP_RESTRICT },
	};
	const char *cmd, *arg;
	unsigned int i;
	int32_t v;
	int ret;

	if (argc < 4 || strcmp(argv[1], "-i"))
		return usage();
	ifname = argv[2];
	cmd = argv[3];
	arg = argc > 4 ? argv[4] : NULL;

	if ((!strcmp(cmd, "ssid") || !strcmp(cmd, "bss")) && arg && !strcmp(arg, "-C")) {
		int32_t idx;

		if (argc < 7)
			return usage();
		idx = atoi(argv[5]);
		if (!strcmp(cmd, "ssid")) {
			/* "bsscfg:ssid\0" + indice + wlc_ssid_t: cria o bsscfg */
			struct { int32_t idx; uint32_t len; char ssid[32]; } b = { .idx = idx };

			b.len = strlen(argv[6]) > 32 ? 32 : strlen(argv[6]);
			memcpy(b.ssid, argv[6], b.len);
			ret = set_var("bsscfg:ssid", &b, sizeof(b));
		} else {
			/* "bss" leva {indice, valor} no dado, SEM o prefixo bsscfg:
			 * (com ele o driver responde BCME_BUFTOOSHORT) */
			int32_t b[2] = { idx, !strcmp(argv[6], "up") };

			ret = set_var("bss", b, sizeof(b));
		}
	} else if (!strcmp(cmd, "up") || !strcmp(cmd, "down")) {
		v = 0;
		ret = wl_ioctl(!strcmp(cmd, "up") ? WLC_UP : WLC_DOWN, &v, sizeof(v), 1);
	} else if (!strcmp(cmd, "isup")) {
		v = 0;
		ret = wl_ioctl(WLC_GET_UP, &v, sizeof(v), 0);
		if (!ret)
			printf("%d\n", v);
	} else if (!strcmp(cmd, "ssid") && arg) {
		struct { uint32_t len; char ssid[32]; } s = { 0 };

		s.len = strlen(arg) > 32 ? 32 : strlen(arg);
		memcpy(s.ssid, arg, s.len);
		ret = wl_ioctl(WLC_SET_SSID, &s, sizeof(s), 1);
	} else if (!strcmp(cmd, "chanspec") && arg) {
		uint32_t cs;

		if (parse_chanspec(arg, &cs)) {
			fprintf(stderr, "chanspec invalido: %s\n", arg);
			return 1;
		}
		ret = set_var("chanspec", &cs, sizeof(cs));
	} else if (!strcmp(cmd, "country") && arg) {
		struct { char abbrev[4]; int32_t rev; char ccode[4]; } c = { .rev = -1 };

		strncpy(c.abbrev, arg, 3);
		strncpy(c.ccode, arg, 3);
		ret = set_var("country", &c, sizeof(c));
	} else if (!strcmp(cmd, "txpwr1") && argc == 7 && !strcmp(argv[4], "-o") &&
		   !strcmp(argv[5], "-d")) {
		/* quartos de dBm, bit 31 = override */
		uint32_t q = (uint32_t)(atoi(argv[6]) * 4) | TXPWR_OVERRIDE;

		ret = set_var("qtxpower", &q, sizeof(q));
	} else if (arg) {
		for (i = 0; i < sizeof(ints) / sizeof(ints[0]); i++)
			if (!strcmp(cmd, ints[i].name))
				break;
		v = atoi(arg);
		ret = i < sizeof(ints) / sizeof(ints[0]) ?
			set_int(ints[i].cmd, v) : set_var(cmd, &v, sizeof(v));
	} else {
		return usage();
	}

	if (ret) {
		perror(cmd);
		return 1;
	}
	return 0;
}
