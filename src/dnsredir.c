/*
 * DNS UDP Connection Tracker for GoodbyeDPI
 *
 * This is a simple connection tracker for DNS UDP data.
 * It's not a proper one. The caveats as follows:
 *    * Uses source IP address, port and DNS transaction ID as a hash key;
 *    * Records live for DNS_CLEANUP_INTERVAL_SEC, not just one reply;
 *    * Does not properly parse DNS request and response, only checks some bytes;
 *
 * But anyway, it works fine for DNS.
 */

#include <windows.h>
#include <time.h>
#include <stdio.h>
#include "goodbyedpi.h"
#include "dnsredir.h"
#include "utils/uthash.h"

// Key format: '4'/'6' (IPv4/IPv6) + srcip[16] + srcport[2] + DNS transaction ID[2]
// The ID keeps queries sent from one socket to different servers apart.
#define UDP_CONNRECORD_KEY_LEN 21
#define UDP_CONNRECORD_TXID_OFFSET 19

// Clean up old DNS connection records every 30 seconds
#define DNS_CLEANUP_INTERVAL_SEC 30

/* HACK!
 * uthash uses strlen() for HASH_FIND_STR.
 * We have null bytes in our key, so we can't use strlen()
 * And since it's always UDP_CONNRECORD_KEY_LEN bytes long,
 * we don't need to use any string function to determine length.
 */
#undef uthash_strlen
#define uthash_strlen(s) UDP_CONNRECORD_KEY_LEN

// DNS connection tracking record structure
typedef struct udp_connrecord {
    char key[UDP_CONNRECORD_KEY_LEN]; // Lookup key
    time_t time;         // Time when record was added
    uint32_t dstip[4];   // Destination IP (can be IPv4 or IPv6)
    uint16_t dstport;    // Destination port
    UT_hash_handle hh;   // Makes this structure hashable with uthash
} udp_connrecord_t;

static time_t last_cleanup = 0;
static udp_connrecord_t *conntrack = NULL;

/**
 * Flush DNS resolver cache in Windows
 * Ensures redirected DNS changes take effect immediately
 */
void flush_dns_cache() {
    INT_PTR WINAPI (*DnsFlushResolverCache)();

    HMODULE dnsapi = LoadLibrary("dnsapi.dll");
    if (dnsapi == NULL)
    {
        printf("Can't load dnsapi.dll to flush DNS cache!\n");
        exit(EXIT_FAILURE);
    }

    DnsFlushResolverCache = GetProcAddress(dnsapi, "DnsFlushResolverCache");
    if (DnsFlushResolverCache == NULL || !DnsFlushResolverCache())
        printf("Can't flush DNS cache!");
    FreeLibrary(dnsapi);
}

/**
 * Fill key data structure with connection information
 */
inline static void fill_key_data(char *key, const uint8_t is_ipv6, const uint32_t srcip[4],
                          const uint16_t srcport)
{
    if (is_ipv6) {
        *(uint8_t*)(key) = '6';
        ipv6_copy_addr((uint32_t*)(key + sizeof(uint8_t)), srcip);
    }
    else {
        *(uint8_t*)(key) = '4';
        ipv4_copy_addr((uint32_t*)(key + sizeof(uint8_t)), srcip);
    }

    *(uint16_t*)(key + sizeof(uint8_t) + sizeof(uint32_t) * 4) = srcport;
}

/**
 * Extract connection information from key data
 */
inline static void fill_data_from_key(uint8_t *is_ipv6, uint32_t srcip[4], uint16_t *srcport,
                                      const char *key)
{
    if (key[0] == '6') {
        *is_ipv6 = 1;
        ipv6_copy_addr(srcip, (uint32_t*)(key + sizeof(uint8_t)));
    }
    else {
        *is_ipv6 = 0;
        ipv4_copy_addr(srcip, (uint32_t*)(key + sizeof(uint8_t)));
    }
    *srcport = *(uint16_t*)(key + sizeof(uint8_t) + sizeof(uint32_t) * 4);
}

/**
 * Construct a connection tracking key from connection parameters
 */
inline static void construct_key(const uint32_t srcip[4], const uint16_t srcport,
                                 const char *packet_data,
                                 char *key, const uint8_t is_ipv6)
{
    debug("Construct key enter\n");
    if (key) {
        debug("Constructing key\n");
        fill_key_data(key, is_ipv6, srcip, srcport);
        memcpy(key + UDP_CONNRECORD_TXID_OFFSET, packet_data, 2);
    }
    debug("Construct key end\n");
}

/**
 * Extract connection info from key and record for use in the application
 */
inline static void deconstruct_key(const char *key, const udp_connrecord_t *connrecord,
                                   conntrack_info_t *conn_info)
{
    debug("Deconstruct key enter\n");
    if (key && conn_info) {
        debug("Deconstructing key\n");
        fill_data_from_key(&conn_info->is_ipv6, conn_info->srcip,
                           &conn_info->srcport, key);

        if (conn_info->is_ipv6)
            ipv6_copy_addr(conn_info->dstip, connrecord->dstip);
        else
            ipv4_copy_addr(conn_info->dstip, connrecord->dstip);

        conn_info->dstport = connrecord->dstport;
    }
    debug("Deconstruct key end\n");
}

/**
 * Check if a connection exists in the tracking table
 */
static int check_get_udp_conntrack_key(const char *key, udp_connrecord_t **connrecord) {
    udp_connrecord_t *tmp_connrecord = NULL;
    if (!conntrack) return FALSE;

    HASH_FIND_STR(conntrack, key, tmp_connrecord);
    if (tmp_connrecord) {
        if (connrecord)
            *connrecord = tmp_connrecord;
        debug("check_get_udp_conntrack_key found key\n");
        return TRUE;
    }
    debug("check_get_udp_conntrack_key key not found\n");
    return FALSE;
}

/**
 * Add a new DNS connection to the tracking table
 */
static int add_udp_conntrack(const uint32_t srcip[4], const uint16_t srcport,
                             const uint32_t dstip[4], const uint16_t dstport,
                             const char *packet_data,
                             const uint8_t is_ipv6
                            )
{
    if (!(srcip && srcport && dstip && dstport))
        return FALSE;

    udp_connrecord_t *tmp_connrecord = malloc(sizeof(udp_connrecord_t));
    udp_connrecord_t *existing = NULL;
    if (!tmp_connrecord)
        return FALSE;
    construct_key(srcip, srcport, packet_data, tmp_connrecord->key, is_ipv6);

    /* Resolvers often send several queries (A and AAAA) from one socket
     * before the first reply. Refresh the record instead of failing, which
     * made the caller drop the second query. */
    if (check_get_udp_conntrack_key(tmp_connrecord->key, &existing) && existing) {
        existing->time = time(NULL);
        if (is_ipv6)
            ipv6_copy_addr(existing->dstip, dstip);
        else
            ipv4_copy_addr(existing->dstip, dstip);
        existing->dstport = dstport;
        free(tmp_connrecord);
        debug("Refreshed UDP conntrack\n");
        return TRUE;
    }

    tmp_connrecord->time = time(NULL);
    if (is_ipv6)
        ipv6_copy_addr(tmp_connrecord->dstip, dstip);
    else
        ipv4_copy_addr(tmp_connrecord->dstip, dstip);
    tmp_connrecord->dstport = dstport;
    HASH_ADD_STR(conntrack, key, tmp_connrecord);
    debug("Added UDP conntrack\n");
    return TRUE;
}

/**
 * Periodically clean up old DNS connection records
 */
static void dns_cleanup() {
    udp_connrecord_t *tmp_connrecord, *tmp_connrecord2 = NULL;

    if (last_cleanup == 0) {
        last_cleanup = time(NULL);
        return;
    }

    if (difftime(time(NULL), last_cleanup) >= DNS_CLEANUP_INTERVAL_SEC) {
        last_cleanup = time(NULL);

        HASH_ITER(hh, conntrack, tmp_connrecord, tmp_connrecord2) {
            if (difftime(last_cleanup, tmp_connrecord->time) >= DNS_CLEANUP_INTERVAL_SEC) {
                HASH_DEL(conntrack, tmp_connrecord);
                free(tmp_connrecord);
            }
        }
    }
}

/**
 * Check if a packet looks like a DNS request/response
 */
static uint16_t read_be16(const char *p) {
    const unsigned char *u = (const unsigned char *)p;
    return (uint16_t)((u[0] << 8) | u[1]);
}

int dns_is_dns_packet(const char *packet_data, const UINT packet_dataLen, const int outgoing) {
    if (packet_dataLen < 16) return FALSE;

    const uint16_t flags = read_be16(packet_data + 2);

    /* A query carries no answer and no authority records. ARCOUNT is not
     * checked: EDNS queries carry an OPT record there. */
    if (outgoing && (flags & 0xFA00) == 0 &&
        read_be16(packet_data + 6) == 0 &&   /* ANCOUNT */
        read_be16(packet_data + 8) == 0) {   /* NSCOUNT */
        return TRUE;
    }
    else if (!outgoing && (flags & 0xF800) == 0x8000) {
        return TRUE;
    }
    return FALSE;
}

/**
 * Handle outgoing DNS requests
 * Tracks them for later correlation with responses
 */
int dns_handle_outgoing(const uint32_t srcip[4], const uint16_t srcport,
                        const uint32_t dstip[4], const uint16_t dstport,
                        const char *packet_data, const UINT packet_dataLen,
                        const uint8_t is_ipv6)
{
    if (packet_dataLen < 16)
        return FALSE;

    dns_cleanup();

    if (dns_is_dns_packet(packet_data, packet_dataLen, 1)) {
        /* Looks like DNS request */
        debug("trying to add srcport = %hu, dstport = %hu\n", ntohs(srcport), ntohs(dstport));
        return add_udp_conntrack(srcip, srcport, dstip, dstport, packet_data, is_ipv6);
    }
    debug("____dns_handle_outgoing FALSE: srcport = %hu, dstport = %hu\n", ntohs(srcport), ntohs(dstport));
    return FALSE;
}

/**
 * Handle incoming DNS responses
 * Correlates them with tracked requests and provides redirection info
 */
int dns_handle_incoming(const uint32_t srcip[4], const uint16_t srcport,
                        const char *packet_data, const UINT packet_dataLen,
                        conntrack_info_t *conn_info, const uint8_t is_ipv6)
{
    char key[UDP_CONNRECORD_KEY_LEN];
    udp_connrecord_t *tmp_connrecord = NULL;

    if (packet_dataLen < 16 || !conn_info)
        return FALSE;

    dns_cleanup();

    if (dns_is_dns_packet(packet_data, packet_dataLen, 0)) {
        /* Looks like DNS response */
        construct_key(srcip, srcport, packet_data, key, is_ipv6);
        if (check_get_udp_conntrack_key(key, &tmp_connrecord) && tmp_connrecord) {
            /* Connection exists in conntrack, moving on.
             * The record stays until dns_cleanup() expires it, so replies
             * to further queries from the same socket are mapped too. */
            deconstruct_key(key, tmp_connrecord, conn_info);
            return TRUE;
        }
    }
    debug("____dns_handle_incoming FALSE: srcport = %hu\n", ntohs(srcport));
    return FALSE;
}
