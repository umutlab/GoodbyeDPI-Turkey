/*	$NetBSD: getdelim.c,v 1.2 2015/12/25 20:12:46 joerg Exp $	*/
/*	NetBSD-src: getline.c,v 1.2 2014/09/16 17:23:50 christos Exp 	*/

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Christos Zoulas.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "getline.h"

#if !HAVE_GETDELIM

// Implementation of getdelim for systems that don't provide it
// Reads characters from stream into buffer until delimiter is found
ssize_t
getdelim(char **buf, size_t *bufsiz, int delimiter, FILE *fp)
{
    size_t used = 0;
    if (*buf == NULL)
        *bufsiz = 0;

    for (;;) {
        int c = fgetc(fp);
        if (c == EOF) {
            if (ferror(fp) || used == 0)
                return -1;
            break;
        }

        // Reserve space for both the next byte and the terminating NUL.
        if (used == (size_t)INTPTR_MAX) {
            errno = EOVERFLOW;
            return -1;
        }
        if (*bufsiz - used < 2) {
            size_t capacity = *bufsiz ? *bufsiz : BUFSIZ;
            while (capacity < used + 2) {
                if (capacity > SIZE_MAX / 2) {
                    errno = EOVERFLOW;
                    return -1;
                }
                capacity *= 2;
            }
            char *next = realloc(*buf, capacity);
            if (!next)
                return -1;
            *buf = next;
            *bufsiz = capacity;
        }
        (*buf)[used++] = (char)c;
        if (c == (unsigned char)delimiter)
            break;
    }
    (*buf)[used] = '\0';
    return (ssize_t)used;
}

#endif

#if !HAVE_GETLINE

// Implementation of getline for systems that don't provide it
// Wrapper around getdelim that uses newline as delimiter
ssize_t
getline(char **buf, size_t *bufsiz, FILE *fp)
{
    return getdelim(buf, bufsiz, '\n', fp);
}

#endif
