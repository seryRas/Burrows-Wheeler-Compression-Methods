#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include "bzip2.h"

static void printUsage(const char* progName) {
    fprintf(stderr, "Usage: %s [-d] <file_path> [block_size_kb]\n", progName);
    fprintf(stderr, "  -d : Decompress file\n");
}

errors parseBzip2Cli(int argc, char** argv, bzip2CliArgs* args) {
    args->decompress = false;
    args->showHelp = false;
    args->filePath = NULL;
    args->blockSize = BZIP2_DEFAULT_BLOCK_SIZE;

    const char* blockSizeStr = NULL;

    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            for (int j = 1; argv[i][j] != '\0'; j++) {
                if (argv[i][j] == 'd') {
                    args->decompress = true;
                } else if (argv[i][j] == 'h') {
                    printUsage(argv[0]);
                    args->showHelp = true;
                    return success;
                } else {
                    fprintf(stderr, "Unknown option: -%c\n", argv[i][j]);
                    printUsage(argv[0]);
                    return configError;
                }
            }
        } else {
            if (!args->filePath) {
                args->filePath = argv[i];
            } else if (!blockSizeStr) {
                blockSizeStr = argv[i];
            } else {
                fprintf(stderr, "Unexpected extra argument: %s\n", argv[i]);
                printUsage(argv[0]);
                return configError;
            }
        }
    }

    if (!args->filePath) {
        printUsage(argv[0]);
        return configError;
    }

    if (blockSizeStr) {
        char* endptr;
        long long kb = strtoll(blockSizeStr, &endptr, 10);

        if (endptr == blockSizeStr || *endptr != '\0') {
            fprintf(stderr, "Invalid block size. Must be a valid number.\n");
            return configError;
        }

        if (kb <= 0) {
            fprintf(stderr, "Invalid block size. Must be > 0.\n");
            return configError;
        }

        if (kb > (long long)(UINT_MAX / 1024)) {
            fprintf(stderr, "Block size too large. Maximum is %u KB.\n",
                    UINT_MAX / 1024);
            return sizeTooBig;
        }

        args->blockSize = (unsigned int)(kb * 1024);
    }

    return success;
}
