#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <dirent.h>
#include "da.h"

struct dirent d;

typedef struct {
    DIR *dir;
    char *name;
} ReadyDir;

typedef da_type(ReadyDir) dirs;

// superblock, record table, bitmap, data blocks, backup superblock (last block)

typedef struct {
    uint32_t magic;     // "OFS\0"
    uint32_t version;   // major8 minor8 patch8 null8
    uint32_t block_count;
    uint32_t record_cap;
} Superblock;

typedef enum {
    DIRENT_TYPE_ERROR,
    DIRENT_TYPE_FILE,
    DIRENT_TYPE_DIR,
} DirentType;

typedef struct {
    DirentType type;
    uint32_t size;          // In bytes
    uint32_t first_block;   // LBA
} FileRecord;

typedef struct {
    uint32_t id;            // Index into FileRecord table
    uint8_t name[256];      // Max len 255
} Dirent;

typedef da_type(Dirent) Directory;

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s dir/\n", argv[0]);
        return 1;
    }

    da_type(FileRecord) records = {0};
    da_type(uint8_t) data = {0};

    dirs dirs = {0};

    ReadyDir root = { .dir = opendir(argv[1]), .name = argv[1] };

    da_push(&dirs, root);

    while (dirs.len != 0) {
        ReadyDir rd;
        da_pop(&dirs, &rd);
        if (rd.name) chdir(rd.name);

        da_type(struct {struct dirent entry; struct stat st;}) entries = {0};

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

            da_push(&entries, {*ent, st});
        }

        {
            da_push(&records, (FileRecord){
                .type = DIRENT_TYPE_DIR,
                .size = sizeof(Dirent) * entries.len,
            });

            da_foreach(entry, entries, {
                Dirent d = {
                    .id = records.len,
                };
                strcpy(d.name, entry.entry.d_name);
                
                da_reserve(&data, data.len + sizeof(Dirent));
                memcpy(&data.data[data.len], &d, sizeof(Dirent));
                data.len += sizeof(Dirent);

                if (!S_ISDIR(entry.st.st_mode)) {
                    FileRecord entry_record = {
                        .type = DIRENT_TYPE_FILE,
                        .size = entry.st.st_size,
                    };
                }
            });
        }
    }
}
