/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gc_autocompat.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fputs("Uso: review-profile arquivo.profile\n", stderr);
        return 2;
    }
    FILE *input = fopen(argv[1], "rb");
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
    GcAutoProfile profile;
    if (size == sizeof text || gc_autocompat_parse(text, size, &profile) != 0) {
        fputs("Perfil rejeitado pelo formato AutoCompat.\n", stderr);
        return 1;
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
