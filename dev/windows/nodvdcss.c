/* SPDX-FileCopyrightText: 2026 Panero contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * In place of libdvdcss, which reads copy-protected DVDs and which Panero does not
 * ship: MSYS2's libdvdread, which libmpv loads when it starts, asks for these names.
 * Panero Player plays files, no discs; here nothing opens. */
void *dvdcss_open(const char *target) { (void)target; return 0; }
void *dvdcss_open_stream(void *stream, void *callbacks) { (void)stream; (void)callbacks; return 0; }
int dvdcss_close(void *dvd) { (void)dvd; return -1; }
int dvdcss_seek(void *dvd, int blocks, int flags) { (void)dvd; (void)blocks; (void)flags; return -1; }
int dvdcss_read(void *dvd, void *buffer, int blocks, int flags) { (void)dvd; (void)buffer; (void)blocks; (void)flags; return -1; }
int dvdcpxm_init(void *dvd, unsigned char *key) { (void)dvd; (void)key; return -1; }
int dvdcpxm_read(void *dvd, void *buffer, int blocks, int flags) { (void)dvd; (void)buffer; (void)blocks; (void)flags; return -1; }
