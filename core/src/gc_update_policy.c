/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_update_policy.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char *const source_owners[GC_UPDATE_SOURCE_COUNT] = {
    [GC_UPDATE_SDLEMOS] = "sdlemos",
    [GC_UPDATE_STONEDMODDER] = "StonedModder",
};

const char *gc_update_source_owner(GcUpdateSource source)
{
    return (unsigned)source < GC_UPDATE_SOURCE_COUNT ? source_owners[source] : NULL;
}

const char *gc_update_source_name(GcUpdateSource source)
{
    return source == GC_UPDATE_STONEDMODDER ? "stonedmodder" :
           gc_update_source_owner(source);
}

static void set_error(char *error, size_t error_size, const char *format, ...)
{
    if (!error || !error_size)
        return;
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(error, error_size, format, arguments);
    va_end(arguments);
}

typedef struct {
    unsigned parts[3];
    const char *pre;
    size_t pre_size;
} Version;

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static int is_identifier_char(char c)
{
    return is_digit(c) || (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') || c == '-';
}

static int is_numeric(const char *value, size_t size)
{
    for (size_t i = 0; i < size; ++i) {
        if (!is_digit(value[i]))
            return 0;
    }
    return 1;
}

static int parse_identifiers(const char **value, int prerelease)
{
    for (;;) {
        const char *start = *value;
        while (is_identifier_char(**value))
            ++*value;
        size_t size = (size_t)(*value - start);
        if (!size || (prerelease && size > 1 && *start == '0' &&
                      is_numeric(start, size)))
            return -1;
        if (**value != '.')
            return 0;
        ++*value;
    }
}

static int parse_version(const char *value, Version *version)
{
    if (!value || strlen(value) >= GC_UPDATE_TAG_MAX)
        return -1;
    *version = (Version){0};
    if (*value == 'v' || *value == 'V')
        ++value;
    for (size_t part = 0; part < 3; ++part) {
        if (!is_digit(*value))
            return -1;
        unsigned number = 0;
        while (is_digit(*value)) {
            if (number > 100000u)
                return -1;
            number = number * 10u + (unsigned)(*value++ - '0');
        }
        version->parts[part] = number;
        if (part < 2 && *value++ != '.')
            return -1;
    }
    if (*value == '-') {
        version->pre = ++value;
        if (parse_identifiers(&value, 1) != 0)
            return -1;
        version->pre_size = (size_t)(value - version->pre);
    }
    if (*value == '+') {
        ++value;
        if (parse_identifiers(&value, 0) != 0)
            return -1;
    }
    return *value == '\0' ? 0 : -1;
}

static size_t identifier_size(const char *value, size_t size)
{
    const char *separator = memchr(value, '.', size);
    return separator ? (size_t)(separator - value) : size;
}

static int compare_identifiers(const char *left, size_t left_size,
                               const char *right, size_t right_size)
{
    while (left_size && right_size) {
        size_t left_part = identifier_size(left, left_size);
        size_t right_part = identifier_size(right, right_size);
        int left_numeric = is_numeric(left, left_part);
        int right_numeric = is_numeric(right, right_part);
        if (left_numeric != right_numeric)
            return right_numeric - left_numeric;
        if (left_numeric && left_part != right_part)
            return left_part > right_part ? 1 : -1;
        size_t shorter = left_part < right_part ? left_part : right_part;
        int comparison = memcmp(left, right, shorter);
        if (comparison)
            return comparison > 0 ? 1 : -1;
        if (left_part != right_part)
            return left_part > right_part ? 1 : -1;
        if (left_part == left_size || right_part == right_size)
            return (left_part < left_size) - (right_part < right_size);
        left += left_part + 1;
        right += right_part + 1;
        left_size -= left_part + 1;
        right_size -= right_part + 1;
    }
    return 0;
}

int gc_update_version_compare(const char *left, const char *right,
                              int *comparison)
{
    Version lhs, rhs;
    if (!comparison || parse_version(left, &lhs) || parse_version(right, &rhs))
        return -1;
    for (size_t i = 0; i < 3; ++i) {
        if (lhs.parts[i] != rhs.parts[i]) {
            *comparison = lhs.parts[i] > rhs.parts[i] ? 1 : -1;
            return 0;
        }
    }
    *comparison = lhs.pre && rhs.pre
        ? compare_identifiers(lhs.pre, lhs.pre_size, rhs.pre, rhs.pre_size)
        : (rhs.pre != NULL) - (lhs.pre != NULL);
    return 0;
}

int gc_update_is_app_zip(const char *name)
{
    if (!name)
        return 0;
    size_t length = strlen(name);
    size_t prefix = sizeof(GC_UPDATE_ZIP_PREFIX) - 1;
    size_t suffix = sizeof(GC_UPDATE_ZIP_SUFFIX) - 1;
    if (length <= prefix + suffix || length >= GC_UPDATE_ASSET_MAX)
        return 0;
    if (strncmp(name, GC_UPDATE_ZIP_PREFIX, prefix) != 0)
        return 0;
    if (strcmp(name + length - suffix, GC_UPDATE_ZIP_SUFFIX) != 0)
        return 0;
    for (size_t i = prefix; i < length - suffix; ++i) {
        if (!is_identifier_char(name[i]) && name[i] != '.' && name[i] != '+')
            return 0;
    }
    return 1;
}

int gc_update_info_validate(const GcUpdateInfo *info, char *error,
                            size_t error_size)
{
    const char *owner = info ? gc_update_source_owner(info->source) : NULL;
    Version version;
    char expected[GC_UPDATE_URL_MAX];
    if (!owner || parse_version(info->tag, &version) != 0 ||
        !gc_update_is_app_zip(info->asset_name)) {
        set_error(error, error_size, "release source, tag or app bundle is invalid");
        return -1;
    }
    int length = snprintf(expected, sizeof(expected),
                          "https://github.com/%s/" GC_UPDATE_REPOSITORY
                          "/releases/download/%s/%s",
                          owner, info->tag, info->asset_name);
    if (length < 0 || (size_t)length >= sizeof(expected) ||
        strcmp(info->url, expected) != 0) {
        set_error(error, error_size, "download URL does not match the selected release");
        return -1;
    }
    if (info->size < GC_UPDATE_SIZE_MIN || info->size > GC_UPDATE_SIZE_MAX) {
        set_error(error, error_size, "release size is outside the payload limit");
        return -1;
    }
    if (strlen(info->sha256) != 64) {
        set_error(error, error_size, "release is missing a SHA-256 digest");
        return -1;
    }
    for (size_t i = 0; i < 64; ++i) {
        char c = info->sha256[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            set_error(error, error_size, "release SHA-256 digest is invalid");
            return -1;
        }
    }
    return 0;
}

int gc_update_zip_validate(const void *header, size_t header_size,
                           uint64_t file_size, char *error,
                           size_t error_size)
{
    const unsigned char *bytes = header;
    /* PK\x03\x04: the local file header that opens every non-empty ZIP. */
    if (!bytes || header_size < 4 || file_size < GC_UPDATE_SIZE_MIN ||
        bytes[0] != 'P' || bytes[1] != 'K' || bytes[2] != 0x03 ||
        bytes[3] != 0x04) {
        set_error(error, error_size, "download is not a valid ZIP archive");
        return -1;
    }
    return 0;
}
