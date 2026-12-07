#include <sys/stat.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include "da.h"

struct dirent d;

typedef struct {
    DIR *dir;
    char *name;
} ReadyDir;

typedef da_type(ReadyDir) dirs;

// superblock, record table, bitmap, data blocks, backup superblock (last block)

#define OFS_MAGIC   0x4F465300
#define BLOCK_SIZE  4096

typedef struct {
    uint32_t magic;     // "OFS\0"
    uint32_t version;   // major8 minor8 patch8 null8
    uint32_t block_cap;
    uint32_t record_cap;
    uint8_t _pad[4080];
} __attribute__((packed)) Superblock;

typedef enum {
    DIRENT_TYPE_ERROR,
    DIRENT_TYPE_FILE,
    DIRENT_TYPE_DIR,
} DirentType;

typedef struct {
    DirentType type;
    uint32_t size;          // In bytes
    uint32_t first_block;   // LBA
    uint8_t _pad[4];
} __attribute__((packed)) FileRecord;

typedef struct {
    uint32_t id;            // Index into FileRecord table
    uint8_t name[256];      // Max len 255
} Dirent;

typedef da_type(Dirent) Directory;

#define ROUND(N, D) ((((N) + (D) - 1) / (D)) * (D))

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s dir/\n", argv[0]);
        return 1;
    }

    char cwd[PATH_MAX];
    getcwd(cwd, PATH_MAX);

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
    
            // printf("%s -> %s\n", ent->d_name, resolved);
    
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

        da_push(&records, (FileRecord){
            .type = DIRENT_TYPE_DIR,
            .size = sizeof(Dirent) * entries.len,
        });

        for (size_t i = 0; i < entries.len; i++) {
            __auto_type entry = entries.data[i];

            Dirent d = {
                .id = records.len,
            };
            strcpy((char *)d.name, entry.entry.d_name);
            
            da_reserve(&data, data.len + sizeof(Dirent));
            memcpy(&data.data[data.len], &d, sizeof(Dirent));
            data.len += sizeof(Dirent);

            data.len = ROUND(data.len, BLOCK_SIZE);

            if (!S_ISDIR(entry.st.st_mode)) {
                da_push(&records, (FileRecord){
                    .type = DIRENT_TYPE_FILE,
                    .size = entry.st.st_size,
                    .first_block = data.len,
                });

                int fd = openat(dirfd(rd.dir), entry.entry.d_name, O_RDONLY);
                if (fd == -1) {
                    perror("openat");
                    return 1;
                }

                da_reserve(&data, data.len + ROUND(entry.st.st_size, BLOCK_SIZE));
                read(fd, &data.data[data.len], entry.st.st_size);
                data.len += ROUND(entry.st.st_size, BLOCK_SIZE);
            }
        }
    }

    chdir(cwd);
    
    if (argc != 3) return 0;
    
    Superblock sb = {
        .magic = OFS_MAGIC,
        .version = 0x01000000,
        .block_cap = ROUND(data.len / BLOCK_SIZE, BLOCK_SIZE),
        .record_cap = ROUND(records.len, BLOCK_SIZE),
    };

    FILE *out = fopen(argv[2], "wb");
    fwrite(&sb, sizeof(Superblock), 1, out);
    fwrite(records.data, sizeof(FileRecord), records.len, out);
    
    // Pad to block boundary
    uint8_t tmp = 0;
    uint8_t *tmps = malloc(UINT16_MAX);
    memset(tmps, tmp, UINT16_MAX);
    fwrite(tmps, sizeof(uint8_t), (sb.record_cap - records.len) * sizeof(FileRecord), out);

    // Construct the bitmap
    size_t data_blocks = data.len / BLOCK_SIZE;
    tmp = 0b11111111;
    memset(tmps, tmp, UINT16_MAX);
    fwrite(tmps, sizeof(uint8_t), (data_blocks + 7) / 8, out);

    tmp = (1 << (data_blocks % 8)) - 1;
    fwrite(&tmp, sizeof(uint8_t), 1, out);

    tmp = 0;
    memset(tmps, tmp, UINT16_MAX);
    fwrite(tmps, sizeof(uint8_t), ROUND(data_blocks, BLOCK_SIZE) - data_blocks, out);

    // Write the data
    fwrite(data.data, sizeof(uint8_t), data.len, out);

    // Write the backup superblock
    fwrite(&sb, sizeof(Superblock), 1, out);

    fclose(out);

    return 0;
}
