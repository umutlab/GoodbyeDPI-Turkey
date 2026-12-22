/* Regression tests for the auto-TTL, DNS conntrack and blacklist fixes.
 * Built and run by the windows-tests job in .github/workflows/build.yml. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "../src/ttltrack.h"
#include "../src/dnsredir.h"
#include "../src/blackwhitelist.h"

static void test_auto_ttl(void)
{
    /* Defaults of --auto-ttl: 1-4-10, --min-ttl 3. */
    /* Server 3 hops away (TTL 125): 3 - 4 used to wrap to 255 and be
     * clamped to 10, so the fake reached the server. */
    int t = tcp_get_auto_ttl(125, 1, 4, 3, 10);
    assert(t >= 1 && t < 3);
    assert(tcp_get_auto_ttl(60, 1, 4, 3, 10) == 2);   /* 4 hops */
    assert(tcp_get_auto_ttl(118, 1, 4, 3, 10) == 6);  /* 10 hops */
    assert(tcp_get_auto_ttl(100, 1, 4, 3, 10) == 10); /* 28 hops, capped */
    assert(tcp_get_auto_ttl(127, 1, 4, 3, 10) == 0);  /* 1 hop: no fake */
    assert(tcp_get_auto_ttl(200, 1, 4, 3, 10) == 0);  /* unknown base TTL */
    /* --min-ttl only mode just needs a non-zero answer. */
    assert(tcp_get_auto_ttl(123, 0, 0, 3, 0) != 0);
    assert(tcp_get_auto_ttl(126, 0, 0, 3, 0) == 0);
}

static void dns_header(char *p, unsigned flags, unsigned an, unsigned ns, unsigned ar)
{
    memset(p, 0, 16);
    p[0] = 0x12; p[1] = 0x34;
    p[2] = (char)(flags >> 8); p[3] = (char)flags;
    p[5] = 1;            /* QDCOUNT */
    p[7] = (char)an;
    p[9] = (char)ns;
    p[11] = (char)ar;
}

static void test_dns(void)
{
    char q[16], r[16];
    uint32_t client[4] = {0x0100007f, 0, 0, 0};
    uint32_t resolver[4] = {0x08080808, 0, 0, 0};
    uint16_t cport = htons(50000), dport = htons(53);
    conntrack_info_t info;

    /* EDNS query: ARCOUNT 1 is still a query. */
    dns_header(q, 0x0100, 0, 0, 1);
    assert(dns_is_dns_packet(q, sizeof(q), 1));
    dns_header(q, 0x0100, 0, 1, 0);           /* NSCOUNT set: not a query */
    assert(!dns_is_dns_packet(q, sizeof(q), 1));
    dns_header(q, 0x0100, 0, 0, 0);
    assert(dns_is_dns_packet(q, sizeof(q), 1));
    assert(!dns_is_dns_packet(q, 15, 1));      /* too short */

    /* Two queries from one socket before any reply: both tracked. */
    assert(dns_handle_outgoing(client, cport, resolver, dport, q, sizeof(q), 0));
    assert(dns_handle_outgoing(client, cport, resolver, dport, q, sizeof(q), 0));

    /* Both replies map back to the original resolver. */
    dns_header(r, 0x8180, 1, 0, 0);
    for (int i = 0; i < 2; i++) {
        memset(&info, 0, sizeof(info));
        assert(dns_handle_incoming(client, cport, r, sizeof(r), &info, 0));
        assert(info.dstip[0] == resolver[0] && info.dstport == dport);
        assert(info.srcport == cport);
    }

    /* One socket, two servers: each reply maps to its own server. */
    uint32_t second[4] = {0x01010101, 0, 0, 0};
    q[1] = 0x35;
    assert(dns_handle_outgoing(client, cport, second, dport, q, sizeof(q), 0));
    assert(dns_handle_incoming(client, cport, r, sizeof(r), &info, 0));
    assert(info.dstip[0] == resolver[0]);
    r[1] = 0x35;
    assert(dns_handle_incoming(client, cport, r, sizeof(r), &info, 0));
    assert(info.dstip[0] == second[0]);
    r[1] = 0x36; /* never asked */
    assert(!dns_handle_incoming(client, cport, r, sizeof(r), &info, 0));
    r[1] = 0x34;

    /* Unknown client port: not ours. */
    assert(!dns_handle_incoming(client, htons(50001), r, sizeof(r), &info, 0));
}

static void test_ttl_tracking(void)
{
    uint32_t server[4] = {0x08080808, 0, 0, 0}, client[4] = {0x0100000a, 0, 0, 0};
    uint16_t sport = htons(80), cport = htons(50000);
    tcp_conntrack_info_t info;

    assert(tcp_handle_incoming(server, client, sport, cport, 0, 55));
    /* Every request on a keep-alive connection finds the TTL. */
    for (int i = 0; i < 2; i++) {
        memset(&info, 0, sizeof(info));
        assert(tcp_handle_outgoing(client, server, cport, sport, &info, 0));
        assert(info.ttl == 55);
    }
    /* Reused ports: the new TTL wins. */
    assert(tcp_handle_incoming(server, client, sport, cport, 0, 120));
    assert(tcp_handle_outgoing(client, server, cport, sport, &info, 0));
    assert(info.ttl == 120);
    assert(!tcp_handle_outgoing(client, server, htons(1), sport, &info, 0));
}

static int check(const char *host)
{
    return blackwhitelist_check_hostname(host, strlen(host));
}

static void test_blacklist(void)
{
    char path[MAX_PATH], dir[MAX_PATH];
    assert(GetTempPathA(sizeof(dir), dir));
    assert(GetTempFileNameA(dir, "bwl", 0, path));
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs("\xEF\xBB\xBF" "Example.COM  \r\n", f);
    fputs("  foo.org\n", f);
    fputs("x\n", f);                       /* too short, skipped */
    fclose(f);

    assert(blackwhitelist_load_list(path));
    remove(path);

    assert(check("example.com"));
    assert(check("EXAMPLE.com"));
    assert(check("www.Example.com:8080"));
    assert(check("example.com."));
    assert(check("a.b.foo.org"));
    assert(!check("other.com"));
    assert(!check("notexample.com"));
    assert(!blackwhitelist_check_hostname(NULL, 0));
    assert(!blackwhitelist_check_hostname("example.com", 0));
}

int main(void)
{
    test_auto_ttl();
    test_dns();
    test_ttl_tracking();
    test_blacklist();
    puts("packet helper tests passed");
    return 0;
}
