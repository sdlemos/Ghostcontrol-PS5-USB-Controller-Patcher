/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "gc_title_pause.h"
#include "gc_file_safety.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int gc_title_id(const char *raw, char out[GC_TITLE_ID_SIZE])
{
    if (!raw || strlen(raw) != GC_TITLE_ID_SIZE - 1) return -1;
    for (size_t i = 0; i < GC_TITLE_ID_SIZE - 1; ++i) {
        unsigned char c = raw[i];
        if (i < 4) {
            if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
            if (c < 'A' || c > 'Z') return -1;
        } else if (c < '0' || c > '9') return -1;
        out[i] = (char)c;
    }
    out[GC_TITLE_ID_SIZE - 1] = 0;
    return 0;
}

static int rule_path(char *path, size_t capacity, const char *root)
{
    if (!root || root[0] != '/') return -1;
    int n = snprintf(path, capacity, "%s/title-output-pause.txt", root);
    return n >= 0 && (size_t)n < capacity ? 0 : -1;
}

static size_t find_title(const GcTitlePause *rules, const char *title)
{
    size_t index = 0;
    while (index < rules->count && strcmp(rules->title[index], title)) ++index;
    return index;
}

int gc_title_pause_load(GcTitlePause *rules, const char *root)
{
    char path[512];
    if (!rules || rule_path(path, sizeof path, root)) return -1;
    int fd = gc_open_private_regular(path, O_RDONLY, 0);
    if (fd < 0) return errno == ENOENT ? (*rules = (GcTitlePause){0}, 0) : -1;
    char bytes[GC_TITLE_PAUSE_MAX * (GC_TITLE_ID_SIZE + 1) + 1];
    size_t used = 0;
    while (used < sizeof bytes) {
        ssize_t n = read(fd, bytes + used, sizeof bytes - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { close(fd); return -1; }
        if (!n) break;
        used += (size_t)n;
    }
    if (close(fd) || used == sizeof bytes || memchr(bytes, 0, used)) return -1;
    GcTitlePause parsed = {0};
    size_t offset = 0;
    while (offset < used) {
        const char *start = bytes + offset;
        const char *lf = memchr(start, '\n', used - offset);
        size_t width = lf ? (size_t)(lf - start) : used - offset;
        offset += width + (lf ? 1u : 0u);
        if (width && start[width - 1] == '\r') --width;
        if (width != GC_TITLE_ID_SIZE - 1 || parsed.count == GC_TITLE_PAUSE_MAX) return -1;
        char token[GC_TITLE_ID_SIZE] = {0}, canonical[GC_TITLE_ID_SIZE];
        memcpy(token, start, width);
        if (gc_title_id(token, canonical) || !strcmp(canonical, "PPSA62838") ||
            find_title(&parsed, canonical) != parsed.count)
            return -1;
        memcpy(parsed.title[parsed.count++], canonical, sizeof canonical);
    }
    *rules = parsed;
    return 0;
}

int gc_title_pause_matches(const GcTitlePause *rules, const char *raw)
{
    char title[GC_TITLE_ID_SIZE];
    return rules && gc_title_id(raw, title) == 0 && find_title(rules, title) < rules->count;
}

int gc_title_pause_update(GcTitlePause *rules, const char *root, const char *raw, int add)
{
    char title[GC_TITLE_ID_SIZE], path[512];
    if (!rules || rule_path(path, sizeof path, root) || gc_title_id(raw, title)) return -1;
    if (!strcmp(title, "PPSA62838")) return -1;  /* Never pause the Toolbox itself. */
    GcTitlePause next = *rules;
    size_t index = find_title(&next, title);
    if (add) {
        if (index < next.count) return 0;
        if (next.count == GC_TITLE_PAUSE_MAX) return -1;
        memcpy(next.title[next.count++], title, sizeof title);
    } else {
        if (index == next.count) return 0;
        --next.count;
        if (index < next.count)
            memmove(next.title + index, next.title + index + 1, (next.count - index) * sizeof title);
    }
    char content[GC_TITLE_PAUSE_MAX * GC_TITLE_ID_SIZE];
    for (size_t i = 0; i < next.count; ++i) {
        memcpy(content + i * GC_TITLE_ID_SIZE, next.title[i], GC_TITLE_ID_SIZE - 1);
        content[(i + 1) * GC_TITLE_ID_SIZE - 1] = '\n';
    }
    if (gc_replace_private_regular(path, content, next.count * GC_TITLE_ID_SIZE)) return -1;
    *rules = next;
    return 0;
}
