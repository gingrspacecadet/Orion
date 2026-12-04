#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include "da.h"

typedef struct {
    DIR *dir;
    char *name;
} ReadyDir;

typedef da_type(ReadyDir) dirs;

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s dir/\n", argv[0]);
        return 1;
    }

    dirs dirs = {0};

    ReadyDir root = { .dir = opendir(argv[1]), .name = argv[1] };

    da_push(&dirs, root);

    while (dirs.len != 0) {
        ReadyDir rd;
        da_pop(&dirs, &rd);
        if (rd.name) chdir(rd.name);

        struct dirent *ent;
        while ((ent = readdir(rd.dir))) {
            if (strcmp(ent->d_name, "..") == 0) continue;
    
            char resolved[PATH_MAX];
            memset(resolved, 0, sizeof(resolved));
    
            if (!realpath(ent->d_name, resolved)) {
                fprintf(stderr, "%s: realpath: %s on file '%s'\n", argv[0], strerror(errno), ent->d_name);
                return 1;
            }
    
            printf("%s -> %s\n", ent->d_name, resolved);
    
            struct stat st;
            if (stat(resolved, &st) == -1) {
                perror("stat");
                return 1;
            }
    
            if (S_ISDIR(st.st_mode) && strcmp(ent->d_name, ".") != 0) {
                ReadyDir nrd = {
                    .dir = opendir(resolved),
                    .name = strdup(resolved),
                };
                da_push(&dirs, nrd);
            }
        }
    }
}
