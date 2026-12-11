/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_autocompat.h"
#include <stdio.h>
#include <string.h>

static int read_profile(const char *path, GcAutoProfile *profile)
{
    FILE *input = fopen(path, "rb");
    if (!input) {
        fputs("Nao foi possivel abrir o perfil.\n", stderr);
        return 2;
    }
    char text[GC_AUTOCOMPAT_TEXT_MAX];
    const size_t size = fread(text, 1, sizeof text, input);
    const int read_error = ferror(input);
    if (fclose(input) != 0 || read_error) {
        fputs("Falha na leitura do perfil.\n", stderr);
        return 2;
    }
    if (size == sizeof text || gc_autocompat_parse(text, size, profile) != 0) {
        fputs("Perfil rejeitado pelo formato AutoCompat.\n", stderr);
        return 1;
    }
    return 0;
}

static int compare_profiles(const GcAutoProfile *first, const GcAutoProfile *second)
{
    if (!gc_autocompat_same(&first->key, &second->key)) {
        puts("different-controller");
        return 4;
    }
    char first_text[GC_AUTOCOMPAT_TEXT_MAX], second_text[GC_AUTOCOMPAT_TEXT_MAX];
    if (gc_autocompat_serialize(first, first_text, sizeof first_text) < 0 ||
        gc_autocompat_serialize(second, second_text, sizeof second_text) < 0) {
        fputs("Falha ao preparar os mapas para comparacao.\n", stderr);
        return 1;
    }
    const char *first_map = strstr(first_text, "\nhid.");
    const char *second_map = strstr(second_text, "\nhid.");
    if (!first_map || !second_map) return 1;
    if (strcmp(first_map, second_map) != 0) {
        puts("mapping-conflict");
        return 3;
    }
    puts("same-mapping");
    return 0;
}

int main(int argc, char **argv)
{
    const int compare = argc == 4 && strcmp(argv[1], "--compare") == 0;
    if (argc != 2 && !compare) {
        fputs("Uso: review-profile arquivo.profile | --compare primeiro.profile segundo.profile\n", stderr);
        return 2;
    }
    GcAutoProfile profile;
    const int result = read_profile(argv[compare ? 2 : 1], &profile);
    if (result != 0) return result;
    if (compare) {
        GcAutoProfile second;
        const int second_result = read_profile(argv[3], &second);
        return second_result == 0 ? compare_profiles(&profile, &second) : second_result;
    }
    const GcAutoKey *key = &profile.key;
    printf("%s %04x:%04x interface=%u report=%u/%u descriptor=",
           key->transport == GC_AUTO_USB ? "usb" : "bt-classic",
           (unsigned)key->vid, (unsigned)key->pid, (unsigned)key->interface_number,
           (unsigned)key->report_id, (unsigned)key->report_length);
    for (size_t i = 0; i < sizeof key->descriptor; ++i) printf("%02x", (unsigned)key->descriptor[i]);
    puts("");
    return 0;
}
