/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _DEFAULT_SOURCE
#include "gc_update.h"

#include <curl/curl.h>
#include <json-c/json.h>
#include <openssl/evp.h>

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define GC_UPDATE_API "https://api.github.com/repos/"
#define GC_UPDATE_USER_AGENT "Ghostcontrol-Toolbox"
#define GC_UPDATE_STAGE "Ghostcontrol-Toolbox-app.zip"
#define GC_UPDATE_JSON_LIMIT (2u * 1024u * 1024u)

extern const unsigned char gc_ca_bundle_start[];
extern const unsigned char gc_ca_bundle_end[];

typedef struct {
    unsigned char *data;
    size_t size;
    size_t limit;
} MemoryBuffer;

typedef struct {
    int fd;
    uint64_t size;
    uint64_t limit;
    int failure;
} FileBuffer;

static pthread_once_t g_curl_once = PTHREAD_ONCE_INIT;
static CURLcode g_curl_init_result = CURLE_FAILED_INIT;

static void curl_initialize(void)
{
    g_curl_init_result = curl_global_init(CURL_GLOBAL_DEFAULT);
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

static int write_all(int fd, const void *data, size_t length)
{
    const unsigned char *bytes = data;
    while (length) {
        ssize_t written = write(fd, bytes, length);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0) {
            if (!written)
                errno = EIO;
            return -1;
        }
        bytes += written;
        length -= (size_t)written;
    }
    return 0;
}

static size_t memory_write(char *data, size_t unit, size_t count, void *context)
{
    MemoryBuffer *buffer = context;
    if (!unit || count > (buffer->limit - buffer->size) / unit)
        return 0;
    size_t bytes = unit * count;
    if (!bytes)
        return 0;
    unsigned char *grown = realloc(buffer->data, buffer->size + bytes + 1);
    if (!grown)
        return 0;
    buffer->data = grown;
    memcpy(buffer->data + buffer->size, data, bytes);
    buffer->size += bytes;
    buffer->data[buffer->size] = '\0';
    return bytes;
}

static size_t file_write(char *data, size_t unit, size_t count, void *context)
{
    FileBuffer *file = context;
    if (!unit || count > (file->limit - file->size) / unit) {
        file->failure = EFBIG;
        return 0;
    }
    size_t bytes = unit * count;
    if (!bytes)
        return 0;
    if (write_all(file->fd, data, bytes) != 0) {
        file->failure = errno ? errno : EIO;
        return 0;
    }
    file->size += bytes;
    return bytes;
}

static CURL *curl_create(const char *url, long timeout, long redirects,
                         char *error, size_t error_size)
{
    pthread_once(&g_curl_once, curl_initialize);
    if (g_curl_init_result != CURLE_OK) {
        set_error(error, error_size, "curl initialization failed");
        return NULL;
    }
    CURL *curl = curl_easy_init();
    if (!curl) {
        set_error(error, error_size, "cannot allocate HTTPS request");
        return NULL;
    }
    struct curl_blob ca_bundle = {
        .data = (void *)(uintptr_t)gc_ca_bundle_start,
        .len = (size_t)(gc_ca_bundle_end - gc_ca_bundle_start),
        .flags = CURL_BLOB_NOCOPY,
    };
    CURLcode result = curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &ca_bundle);
    if (result != CURLE_OK) {
        set_error(error, error_size, "cannot load embedded CA bundle: %s",
                  curl_easy_strerror(result));
        curl_easy_cleanup(curl);
        return NULL;
    }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, GC_UPDATE_USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, redirects != 0 ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, redirects);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    return curl;
}

static void transfer_error(const char *operation, CURLcode result, long status,
                           char *error, size_t error_size)
{
    if (status && status != 200)
        set_error(error, error_size, "%s failed: HTTP %ld", operation, status);
    else
        set_error(error, error_size, "%s failed: %s",
                  operation, curl_easy_strerror(result));
}

static int http_json(const char *url, MemoryBuffer *buffer,
                     char *error, size_t error_size)
{
    CURL *curl = curl_create(url, 12L, 0L, error, error_size);
    if (!curl)
        return -1;
    struct curl_slist *headers =
        curl_slist_append(NULL, "Accept: application/vnd.github+json");
    struct curl_slist *versioned = headers
        ? curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28") : NULL;
    if (!versioned) {
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        set_error(error, error_size, "cannot allocate GitHub request headers");
        return -1;
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, versioned);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, memory_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, buffer);
    CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    curl_slist_free_all(versioned);
    if (result != CURLE_OK || status != 200) {
        transfer_error("GitHub release check", result, status, error, error_size);
        return -1;
    }
    return 0;
}

static int copy_json_string(json_object *object, const char *key,
                            char *output, size_t output_size)
{
    json_object *value = NULL;
    if (!json_object_is_type(object, json_type_object) ||
        !json_object_object_get_ex(object, key, &value) ||
        !json_object_is_type(value, json_type_string))
        return -1;
    const char *text = json_object_get_string(value);
    size_t size = (size_t)json_object_get_string_len(value);
    if (!text || size >= output_size || memchr(text, '\0', size))
        return -1;
    memcpy(output, text, size + 1);
    return 0;
}

static int release_info(json_object *release, int include_prereleases,
                        GcUpdateInfo *info, char *error, size_t error_size)
{
    json_object *value = NULL;
    int comparison;
    if (!json_object_is_type(release, json_type_object) ||
        (json_object_object_get_ex(release, "draft", &value) &&
         json_object_get_boolean(value)) ||
        (!include_prereleases &&
         json_object_object_get_ex(release, "prerelease", &value) &&
         json_object_get_boolean(value)) ||
        copy_json_string(release, "tag_name", info->tag, sizeof(info->tag)) != 0 ||
        gc_update_version_compare(info->tag, info->tag, &comparison) != 0 ||
        !json_object_object_get_ex(release, "assets", &value) ||
        !json_object_is_type(value, json_type_array))
        return 0;

    int found_zip = 0;
    size_t count = json_object_array_length(value);
    for (size_t i = 0; i < count; ++i) {
        json_object *asset = json_object_array_get_idx(value, i);
        if (copy_json_string(asset, "name", info->asset_name,
                             sizeof(info->asset_name)) != 0 ||
            !gc_update_is_app_zip(info->asset_name))
            continue;

        found_zip = 1;
        json_object *size = NULL;
        char digest[7 + GC_UPDATE_DIGEST_MAX];
        if (copy_json_string(asset, "browser_download_url", info->url,
                             sizeof(info->url)) != 0 ||
            copy_json_string(asset, "digest", digest, sizeof(digest)) != 0 ||
            strncmp(digest, "sha256:", 7) != 0 || strlen(digest + 7) != 64 ||
            !json_object_object_get_ex(asset, "size", &size) ||
            !json_object_is_type(size, json_type_int)) {
            set_error(error, error_size, "app ZIP metadata is incomplete for %s", info->tag);
            continue;
        }
        memcpy(info->sha256, digest + 7, sizeof(info->sha256));
        info->size = (uint64_t)json_object_get_int64(size);
        if (gc_update_info_validate(info, error, error_size) == 0)
            return 1;
    }
    return found_zip ? -1 : 0;
}

static int select_release(json_object *releases, GcUpdateSource source,
                          const char *current_version, int include_prereleases,
                          GcUpdateInfo *info, char *error, size_t error_size)
{
    GcUpdateInfo best = { .source = source };
    char invalid_tag[GC_UPDATE_TAG_MAX] = "";
    char invalid_error[160] = "";
    size_t count = json_object_array_length(releases);
    for (size_t i = 0; i < count; ++i) {
        GcUpdateInfo candidate = { .source = source };
        char probe_error[sizeof(invalid_error)] = "";
        int result = release_info(json_object_array_get_idx(releases, i),
                                  include_prereleases, &candidate, probe_error,
                                  sizeof(probe_error));
        int comparison;
        if (result > 0 &&
            (!best.tag[0] ||
             (gc_update_version_compare(candidate.tag, best.tag, &comparison) == 0 &&
              comparison > 0))) {
            best = candidate;
        } else if (result < 0 &&
                   (!invalid_tag[0] ||
                    (gc_update_version_compare(candidate.tag, invalid_tag, &comparison) == 0 &&
                     comparison > 0))) {
            memcpy(invalid_tag, candidate.tag, sizeof(invalid_tag));
            memcpy(invalid_error, probe_error, sizeof(invalid_error));
        }
    }
    int comparison;
    if (invalid_tag[0] &&
        (!best.tag[0] ||
         (gc_update_version_compare(invalid_tag, best.tag, &comparison) == 0 &&
          comparison > 0))) {
        set_error(error, error_size, "%s", invalid_error);
        return -1;
    }
    if (best.tag[0]) {
        if (gc_update_version_compare(best.tag, current_version, &comparison) != 0) {
            set_error(error, error_size, "installed app version is invalid");
            return -1;
        }
        best.available = comparison > 0;
    }
    *info = best;
    return 0;
}

int gc_update_check_source(GcUpdateSource source, const char *current_version,
                           int include_prereleases, GcUpdateInfo *info,
                           char *error, size_t error_size)
{
    const char *owner = gc_update_source_owner(source);
    if (!current_version || !info || !owner) {
        set_error(error, error_size, "update source or installed version is missing");
        return -1;
    }
    *info = (GcUpdateInfo){ .source = source };
    if (error && error_size)
        error[0] = '\0';

    char url[256];
    snprintf(url, sizeof(url), GC_UPDATE_API "%s/" GC_UPDATE_REPOSITORY
             "/releases?per_page=30", owner);
    MemoryBuffer buffer = {NULL, 0, GC_UPDATE_JSON_LIMIT};
    if (http_json(url, &buffer, error, error_size) != 0) {
        free(buffer.data);
        return -1;
    }
    json_object *root = buffer.data ? json_tokener_parse((const char *)buffer.data) : NULL;
    free(buffer.data);
    if (!json_object_is_type(root, json_type_array)) {
        json_object_put(root);
        set_error(error, error_size, "GitHub returned invalid release JSON");
        return -1;
    }
    int result = select_release(root, source, current_version, include_prereleases,
                                info, error, error_size);
    json_object_put(root);
    return result;
}

int gc_update_check(const char *current_version, int include_prereleases,
                    GcUpdateInfo *info, char *error, size_t error_size)
{
    int result = gc_update_check_source(GC_UPDATE_STONEDMODDER, current_version,
                                       include_prereleases, info, error, error_size);
    if (result == 0 && !info->tag[0]) {
        set_error(error, error_size, "no compatible app ZIP found for this channel");
        return -1;
    }
    return result;
}

static int sha256_file(int fd, uint64_t expected_size, char digest[65])
{
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    if (!context || EVP_DigestInit_ex(context, EVP_sha256(), NULL) != 1) {
        EVP_MD_CTX_free(context);
        return -1;
    }
    unsigned char buffer[16384];
    uint64_t total = 0;
    for (;;) {
        ssize_t count = read(fd, buffer, sizeof(buffer));
        if (!count)
            break;
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0 || (uint64_t)count > expected_size - total ||
            EVP_DigestUpdate(context, buffer, (size_t)count) != 1) {
            EVP_MD_CTX_free(context);
            return -1;
        }
        total += (uint64_t)count;
    }
    unsigned char bytes[EVP_MAX_MD_SIZE];
    unsigned length = 0;
    int result = EVP_DigestFinal_ex(context, bytes, &length);
    EVP_MD_CTX_free(context);
    if (result != 1 || length != 32 || total != expected_size)
        return -1;
    for (size_t i = 0; i < 32; ++i)
        snprintf(digest + i * 2, 3, "%02x", bytes[i]);
    return 0;
}

static int validate_download(const char *path, const GcUpdateInfo *info,
                             char *error, size_t error_size)
{
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        set_error(error, error_size, "cannot open staged update: %s", strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        (uint64_t)st.st_size != info->size) {
        close(fd);
        set_error(error, error_size, "staged update has an unexpected type or size");
        return -1;
    }
    unsigned char header[4];
    ssize_t count;
    do {
        count = pread(fd, header, sizeof(header), 0);
    } while (count < 0 && errno == EINTR);
    if (gc_update_zip_validate(header, count > 0 ? (size_t)count : 0, info->size,
                               error, error_size) != 0) {
        close(fd);
        return -1;
    }
    char digest[65];
    int result = sha256_file(fd, info->size, digest);
    close(fd);
    if (result != 0 || strcmp(digest, info->sha256) != 0) {
        set_error(error, error_size, "download SHA-256 or size mismatch");
        return -1;
    }
    return 0;
}

int gc_update_verify_staged(const char *root, const GcUpdateInfo *info,
                            char *error, size_t error_size)
{
    if (gc_update_info_validate(info, error, error_size) != 0)
        return -1;
    char path[512];
    if (!root || snprintf(path, sizeof(path), "%s/updates/" GC_UPDATE_STAGE, root) >=
                 (int)sizeof(path)) {
        set_error(error, error_size, "invalid update directory path");
        return -1;
    }
    return validate_download(path, info, error, error_size);
}

static int write_metadata(const char *root, const GcUpdateInfo *info)
{
    char path[512], temporary[544], text[1024];
    if (snprintf(path, sizeof(path), "%s/updates/installed.ini", root) >=
            (int)sizeof(path) ||
        snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path) >=
            (int)sizeof(temporary))
        return -1;
    int length = snprintf(text, sizeof(text),
                          "schema=2\nsource=%s\ntag=%s\nasset=%s\nsize=%llu\nsha256=%s\n",
                          gc_update_source_name(info->source), info->tag, info->asset_name,
                          (unsigned long long)info->size, info->sha256);
    if (length < 0 || (size_t)length >= sizeof(text))
        return -1;
    int fd = mkstemp(temporary);
    if (fd < 0)
        return -1;
    int written = write_all(fd, text, (size_t)length) == 0 && fsync(fd) == 0;
    int closed = close(fd);
    if (!written || closed != 0 || rename(temporary, path) != 0) {
        unlink(temporary);
        return -1;
    }
    return 0;
}

static int ensure_update_directory(const char *path, char *error, size_t error_size)
{
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        set_error(error, error_size, "cannot create update directory: %s", strerror(errno));
        return -1;
    }
    struct stat directory;
    if (lstat(path, &directory) != 0 || !S_ISDIR(directory.st_mode)) {
        set_error(error, error_size, "update path is not a directory");
        return -1;
    }
    return 0;
}

int gc_update_download(const char *root, const GcUpdateInfo *info,
                       char *error, size_t error_size)
{
    if (error && error_size)
        error[0] = '\0';
    if (gc_update_info_validate(info, error, error_size) != 0)
        return -1;
    char staged[544], current[512], previous[544], updates[512];
    if (!root || snprintf(updates, sizeof(updates), "%s/updates", root) >=
                 (int)sizeof(updates) ||
        snprintf(staged, sizeof(staged), "%s/" GC_UPDATE_STAGE ".download.XXXXXX",
                 updates) >= (int)sizeof(staged) ||
        snprintf(current, sizeof(current), "%s/" GC_UPDATE_STAGE,
                 updates) >= (int)sizeof(current) ||
        snprintf(previous, sizeof(previous), "%s.previous", current) >=
                 (int)sizeof(previous)) {
        set_error(error, error_size, "invalid update directory path");
        return -1;
    }
    if (ensure_update_directory(root, error, error_size) != 0 ||
        ensure_update_directory(updates, error, error_size) != 0)
        return -1;
    int fd = mkstemp(staged);
    if (fd < 0) {
        set_error(error, error_size, "cannot create update staging file: %s",
                  strerror(errno));
        return -1;
    }
    FileBuffer file = {fd, 0, info->size, 0};
    CURL *curl = curl_create(info->url, 180L, 5L, error, error_size);
    if (!curl) {
        close(fd);
        unlink(staged);
        return -1;
    }
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, file_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &file);
    curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)info->size);
    CURLcode transfer = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    int sync_error = fsync(fd) == 0 ? 0 : errno;
    int close_error = close(fd) == 0 ? 0 : errno;

    if (file.failure)
        set_error(error, error_size, "cannot write update ZIP: %s", strerror(file.failure));
    else if (transfer != CURLE_OK || status != 200)
        transfer_error("GitHub ZIP download", transfer, status, error, error_size);
    else if (file.size != info->size)
        set_error(error, error_size, "incomplete ZIP: received %llu of %llu bytes",
                  (unsigned long long)file.size, (unsigned long long)info->size);
    else if (sync_error || close_error)
        set_error(error, error_size, "cannot save update ZIP: %s",
                  strerror(sync_error ? sync_error : close_error));

    if (file.failure || transfer != CURLE_OK || status != 200 ||
        file.size != info->size || sync_error || close_error ||
        validate_download(staged, info, error, error_size) != 0) {
        unlink(staged);
        return -1;
    }

    struct stat current_info;
    int had_current = lstat(current, &current_info) == 0;
    if (had_current && (!S_ISREG(current_info.st_mode) ||
                        S_ISLNK(current_info.st_mode))) {
        unlink(staged);
        set_error(error, error_size, "current update path is not a regular file");
        return -1;
    }
    if (had_current) {
        unlink(previous);
        if (rename(current, previous) != 0) {
            unlink(staged);
            set_error(error, error_size, "cannot create update rollback: %s",
                      strerror(errno));
            return -1;
        }
    }
    if (rename(staged, current) != 0) {
        if (had_current)
            (void)rename(previous, current);
        unlink(staged);
        set_error(error, error_size, "cannot activate downloaded update: %s",
                  strerror(errno));
        return -1;
    }
    if (write_metadata(root, info) != 0) {
        unlink(current);
        if (had_current)
            (void)rename(previous, current);
        set_error(error, error_size, "cannot commit update metadata");
        return -1;
    }
    return 0;
}

int gc_update_rollback(const char *root, char *error, size_t error_size)
{
    char current[512], previous[544], failed[544];
    if (!root ||
        snprintf(current, sizeof(current),
                 "%s/updates/" GC_UPDATE_STAGE, root) >=
            (int)sizeof(current) ||
        snprintf(previous, sizeof(previous), "%s.previous", current) >=
            (int)sizeof(previous) ||
        snprintf(failed, sizeof(failed), "%s.failed", current) >=
            (int)sizeof(failed))
        return -1;
    struct stat info;
    if (lstat(previous, &info) != 0 || !S_ISREG(info.st_mode) ||
        S_ISLNK(info.st_mode)) {
        set_error(error, error_size, "no verified previous update is available");
        return -1;
    }
    unlink(failed);
    if (rename(current, failed) != 0 || rename(previous, current) != 0) {
        (void)rename(failed, current);
        set_error(error, error_size, "update rollback failed: %s", strerror(errno));
        return -1;
    }
    unlink(failed);
    return 0;
}
