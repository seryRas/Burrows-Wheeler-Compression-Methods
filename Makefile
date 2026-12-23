CC = gcc
CFLAGS = -O3 -march=native -Wall -Wextra -g -fopenmp

BZIP2_TARGET = bzip2
BZIP3_TARGET = bzip3
BWT_TEST_TARGET = bwt-test
RLE_TEST_TARGET = rle-test
MTF_TEST_TARGET = mtf-test
HUFFMAN_TEST_TARGET = huffman-test
LZP_TEST_TARGET = lzp-test
ARITHMETIC_TEST_TARGET = arithmetic-test
CM_TEST_TARGET = cm-test
BZIP2_TEST_TARGET = bzip2-test
BZIP3_TEST_TARGET = bzip3-test
MT_TEST_TARGET = mt-test

BZIP2_SRCS = bzip2.c bzip2Cli.c mtWriteQueue.c BWT.c rle.c mtf.c bitOperators.c huffmanEncoding.c
BZIP2_OBJS = $(BZIP2_SRCS:.c=.o)

BZIP3_SRCS = bzip3.c bzip3Cli.c mtWriteQueue.c BWT.c rle.c lzp.c arithmeticEncoding.c
BZIP3_OBJS = $(BZIP3_SRCS:.c=.o)

BWT_TEST_OBJS = tests/bwt-test.o BWT.o
RLE_TEST_OBJS = tests/rle-test.o rle.o
MTF_TEST_OBJS = tests/mtf-test.o mtf.o
HUFFMAN_TEST_OBJS = tests/huffman-test.o huffmanEncoding.o bitOperators.o
LZP_TEST_OBJS = tests/lzp-test.o lzp.o
ARITHMETIC_TEST_OBJS = tests/arithmetic-test.o arithmeticEncoding.o
CM_TEST_OBJS = tests/cm-test.o arithmeticEncoding.o
BZIP2_TEST_OBJS = tests/bzip2-test.o bzip2-nomain.o BWT.o rle.o mtf.o bitOperators.o huffmanEncoding.o
BZIP3_TEST_OBJS = tests/bzip3-test.o bzip3-nomain.o BWT.o rle.o lzp.o arithmeticEncoding.o
MT_TEST_OBJS = tests/mt-test.o mtWriteQueue.o bzip2Cli.o bzip3Cli.o

ALL_OBJS = bzip2.o bzip2Cli.o bzip3.o bzip3Cli.o mtWriteQueue.o BWT.o rle.o mtf.o bitOperators.o huffmanEncoding.o lzp.o \
           arithmeticEncoding.o bzip2-nomain.o bzip3-nomain.o \
           tests/bwt-test.o tests/rle-test.o tests/mtf-test.o tests/huffman-test.o \
           tests/lzp-test.o tests/arithmetic-test.o tests/cm-test.o tests/bzip2-test.o tests/bzip3-test.o tests/mt-test.o
ALL_TEST_TARGETS = $(BWT_TEST_TARGET) $(RLE_TEST_TARGET) $(MTF_TEST_TARGET) \
                   $(HUFFMAN_TEST_TARGET) $(LZP_TEST_TARGET) $(ARITHMETIC_TEST_TARGET) \
                   $(CM_TEST_TARGET) $(BZIP2_TEST_TARGET) $(BZIP3_TEST_TARGET) $(MT_TEST_TARGET)
HEADERS = BWT.h bzip2.h bzip3.h mtWriteQueue.h rle.h mtf.h lzp.h arithmeticEncoding.h errors.h huffmanEncoding.h bitOperators.h

.PHONY: all clean test test-bwt test-rle test-mtf test-huffman test-lzp test-arithmetic test-cm test-bzip2 test-bzip3 test-mt

all:
	$(MAKE) $(BZIP2_TARGET)
	$(MAKE) $(BZIP3_TARGET)

$(BZIP2_TARGET): $(BZIP2_OBJS)
	$(CC) $(CFLAGS) -o $(BZIP2_TARGET) $(BZIP2_OBJS)
	rm -f $(BZIP2_OBJS)

$(BZIP3_TARGET): $(BZIP3_OBJS)
	$(CC) $(CFLAGS) -o $(BZIP3_TARGET) $(BZIP3_OBJS)
	rm -f $(BZIP3_OBJS)

%.o: %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

tests/%.o: tests/%.c tests/test-common.h $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

bzip2-nomain.o: bzip2.c $(HEADERS)
	$(CC) $(CFLAGS) -DBZIP2_TEST -c bzip2.c -o $@

bzip3-nomain.o: bzip3.c $(HEADERS)
	$(CC) $(CFLAGS) -DBZIP3_TEST -c bzip3.c -o $@

clean:
	rm -f $(ALL_OBJS) $(BZIP2_TARGET) $(BZIP3_TARGET) $(ALL_TEST_TARGETS)

test:
	$(MAKE) test-bwt
	$(MAKE) test-rle
	$(MAKE) test-mtf
	$(MAKE) test-huffman
	$(MAKE) test-lzp
	$(MAKE) test-arithmetic
	$(MAKE) test-cm
	$(MAKE) test-bzip2
	$(MAKE) test-bzip3
	$(MAKE) test-mt

test-bwt: $(BWT_TEST_TARGET)
	./$(BWT_TEST_TARGET)
	$(MAKE) clean

$(BWT_TEST_TARGET): $(BWT_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(BWT_TEST_TARGET) $(BWT_TEST_OBJS)
	rm -f $(BWT_TEST_OBJS)

test-rle: $(RLE_TEST_TARGET)
	./$(RLE_TEST_TARGET)
	$(MAKE) clean

$(RLE_TEST_TARGET): $(RLE_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(RLE_TEST_TARGET) $(RLE_TEST_OBJS)
	rm -f $(RLE_TEST_OBJS)

test-mtf: $(MTF_TEST_TARGET)
	./$(MTF_TEST_TARGET)
	$(MAKE) clean

$(MTF_TEST_TARGET): $(MTF_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(MTF_TEST_TARGET) $(MTF_TEST_OBJS)
	rm -f $(MTF_TEST_OBJS)

test-huffman: $(HUFFMAN_TEST_TARGET)
	./$(HUFFMAN_TEST_TARGET)
	$(MAKE) clean

$(HUFFMAN_TEST_TARGET): $(HUFFMAN_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(HUFFMAN_TEST_TARGET) $(HUFFMAN_TEST_OBJS)
	rm -f $(HUFFMAN_TEST_OBJS)

test-lzp: $(LZP_TEST_TARGET)
	./$(LZP_TEST_TARGET)
	$(MAKE) clean

$(LZP_TEST_TARGET): $(LZP_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(LZP_TEST_TARGET) $(LZP_TEST_OBJS)
	rm -f $(LZP_TEST_OBJS)

test-arithmetic: $(ARITHMETIC_TEST_TARGET)
	./$(ARITHMETIC_TEST_TARGET)
	$(MAKE) clean

$(ARITHMETIC_TEST_TARGET): $(ARITHMETIC_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(ARITHMETIC_TEST_TARGET) $(ARITHMETIC_TEST_OBJS)
	rm -f $(ARITHMETIC_TEST_OBJS)

test-cm: $(CM_TEST_TARGET)
	./$(CM_TEST_TARGET)
	$(MAKE) clean

$(CM_TEST_TARGET): $(CM_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(CM_TEST_TARGET) $(CM_TEST_OBJS)
	rm -f $(CM_TEST_OBJS)

test-bzip2: $(BZIP2_TEST_TARGET)
	./$(BZIP2_TEST_TARGET)
	$(MAKE) clean

$(BZIP2_TEST_TARGET): $(BZIP2_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(BZIP2_TEST_TARGET) $(BZIP2_TEST_OBJS)
	rm -f $(BZIP2_TEST_OBJS)

test-bzip3: $(BZIP3_TEST_TARGET)
	./$(BZIP3_TEST_TARGET)
	$(MAKE) clean

$(BZIP3_TEST_TARGET): $(BZIP3_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(BZIP3_TEST_TARGET) $(BZIP3_TEST_OBJS)
	rm -f $(BZIP3_TEST_OBJS)

test-mt: $(MT_TEST_TARGET)
	./$(MT_TEST_TARGET)
	$(MAKE) clean

$(MT_TEST_TARGET): $(MT_TEST_OBJS)
	$(CC) $(CFLAGS) -o $(MT_TEST_TARGET) $(MT_TEST_OBJS)
	rm -f $(MT_TEST_OBJS)
