#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include "bzip2.h"

static void printUsage(const char* progName) {
    fprintf(stderr, "Usage: %s [-d] [-j <threads>] <file_path> [block_size_kb]\n",
            progName);
    fprintf(stderr, "  -d           : Decompress file\n");
    fprintf(stderr,
            "  -j <threads> : Number of threads (default: all available)\n");
}

static errors parseThreadAmount(const char* valStr,
                                unsigned int* threadAmount) {
    if (!valStr || valStr[0] == '\0') {
        fprintf(stderr, "Missing value for -j. Must be a positive number.\n");
        return configError;
    }

    errno = 0;
    char* endptr = NULL;
    long long parsed = strtoll(valStr, &endptr, 10);
    if (errno != 0 || endptr == valStr || *endptr != '\0' || parsed <= 0 ||
        parsed > 1024) {
        fprintf(stderr, "Invalid thread count '%s'. Must be 1-1024.\n", valStr);
        return configError;
    }

    *threadAmount = (unsigned int)parsed;
    return success;
}

errors parseBzip2Cli(int argc, char** argv, bzip2CliArgs* args) {
    args->decompress = false;
    args->showHelp = false;
    args->filePath = NULL;
    args->blockSize = BZIP2_DEFAULT_BLOCK_SIZE;
    args->threadAmount = 0;

    const char* blockSizeStr = NULL;

    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            for (int j = 1; argv[i][j] != '\0'; j++) {
                if (argv[i][j] == 'd') {
                    args->decompress = true;
                } else if (argv[i][j] == 'j') {
                    const char* valStr = NULL;
                    if (argv[i][j + 1] != '\0') {
                        valStr = argv[i] + j + 1;
                    } else if (i + 1 < argc) {
                        valStr = argv[++i];
                    }
                    errors status =
                        parseThreadAmount(valStr, &args->threadAmount);
                    if (status != success) return status;
                    break;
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
