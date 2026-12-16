/*
 * Blacklist for GoodbyeDPI HTTP DPI circumvention tricks
 *
 * This is a simple domain hash table.
 * Domain records are added from a text file, where every
 * domain is separated with a new line.
 */
#include <windows.h>
#include <stdio.h>
#include "goodbyedpi.h"
#include "utils/uthash.h"
#include "utils/getline.h"

// Domain record structure using uthash for hash table implementation
typedef struct blackwhitelist_record {
    const char *host;         // Domain hostname
    UT_hash_handle hh;        // Makes this structure hashable
} blackwhitelist_record_t;

static blackwhitelist_record_t *blackwhitelist = NULL;

/* Lowercase in place: DNS names are case-insensitive, and the HTTP Host
 * header may use any case ("Example.com" must match "example.com"). */
static void lowercase_ascii(char *s) {
    for (; *s; s++) {
        if (*s >= 'A' && *s <= 'Z')
            *s = (char)(*s - 'A' + 'a');
    }
}

/**
 * Check if a hostname exists in the blackwhitelist
 */
static int check_get_hostname(const char *host) {
    blackwhitelist_record_t *tmp_record = NULL;
    if (!blackwhitelist) return FALSE;

    HASH_FIND_STR(blackwhitelist, host, tmp_record);
    if (tmp_record) {
        debug("check_get_hostname found host\n");
        return TRUE;
    }
    debug("check_get_hostname host not found\n");
    return FALSE;
}

/**
 * Add a hostname to the blackwhitelist if it doesn't already exist
 */
static int add_hostname(const char *host) {
    if (!host)
        return FALSE;

    blackwhitelist_record_t *tmp_record = malloc(sizeof(blackwhitelist_record_t));
    char *host_c = NULL;
    if (!tmp_record)
        return FALSE;

    if (!check_get_hostname(host)) {
        host_c = strdup(host);
        if (!host_c) {
            free(tmp_record);
            return FALSE;
        }
        tmp_record->host = host_c;
        HASH_ADD_KEYPTR(hh, blackwhitelist, tmp_record->host,
                        strlen(tmp_record->host), tmp_record);
        debug("Added host %s\n", host_c);
        return TRUE;
    }
    debug("Not added host %s\n", host);
    free(tmp_record);
    if (host_c)
        free(host_c);
    return FALSE;
}

/**
 * Load a list of hostnames from a file into the blackwhitelist
 */
int blackwhitelist_load_list(const char *filename) {
    char *line = NULL;
    size_t linelen = 0;
    int cnt = 0;
    ssize_t read;

    FILE *fp = fopen(filename, "r");
    if (!fp) return FALSE;

    while ((read = getline(&line, &linelen, fp)) != -1) {
        char *host = line;
        size_t len;

        /* Skip a UTF-8 BOM (Notepad adds one), surrounding whitespace and
         * the line ending (\n or \r\n). */
        if ((unsigned char)host[0] == 0xEF && (unsigned char)host[1] == 0xBB &&
            (unsigned char)host[2] == 0xBF)
            host += 3;
        host += strspn(host, " \t");
        len = strcspn(host, "\r\n");
        while (len > 0 && (host[len - 1] == ' ' || host[len - 1] == '\t'))
            len--;
        host[len] = '\0';
        lowercase_ascii(host);
        memmove(line, host, len + 1);

        if (strlen(line) > HOST_MAXLEN) {
            printf("WARNING: host %s exceeds maximum host length and has not been added\n",
                line);
            continue;
        }
        if (strlen(line) < 2) {
            printf("WARNING: host %s is less than 2 characters, skipping\n", line);
            continue;
        }
        if (add_hostname(line))
            cnt++;
    }
    free(line);
    fclose(fp);
    if (!blackwhitelist) return FALSE;
    printf("Loaded %d hosts from file %s\n", cnt, filename);
    return TRUE;
}

/**
 * Check if a hostname or any of its parent domains are in the blackwhitelist
 * Example: checks sub.domain.com, domain.com, and com
 */
int blackwhitelist_check_hostname(const char *host_addr, size_t host_len) {
    char current_host[HOST_MAXLEN + 1];
    char *tokenized_host = NULL;

    if (!host_addr || !host_len || host_len > HOST_MAXLEN) return FALSE;
    memcpy(current_host, host_addr, host_len);
    current_host[host_len] = '\0';

    /* Normalize the HTTP Host value: "Example.COM:8080." -> "example.com".
     * Without this, case, a port or a trailing dot bypassed the list.
     * A bracketed IPv6 literal is left alone. */
    if (current_host[0] != '[') {
        char *colon = strchr(current_host, ':');
        if (colon)
            *colon = '\0';
    }
    size_t cur_len = strlen(current_host);
    if (cur_len > 0 && current_host[cur_len - 1] == '.')
        current_host[cur_len - 1] = '\0';
    lowercase_ascii(current_host);

    if (check_get_hostname(current_host))
            return TRUE;

    tokenized_host = strchr(current_host, '.');
    while (tokenized_host != NULL && tokenized_host < (current_host + HOST_MAXLEN)) {
        if (check_get_hostname(tokenized_host + 1))
            return TRUE;
        tokenized_host = strchr(tokenized_host + 1, '.');
    }

    debug("____blackwhitelist_check_hostname FALSE: host %s\n", current_host);
    return FALSE;
}
