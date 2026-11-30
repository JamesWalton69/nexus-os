/* Host-side unit tests for NEXUS OS lib/ (string, printf). */
#include <stdio.h>
#include <string.h>
#include "../lib/string.h"
#include "../lib/printf.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

int main(void) {
    char buf[256];

    /* string */
    CHECK(strlen("") == 0, "strlen empty");
    CHECK(strlen("nexus") == 5, "strlen");
    CHECK(strcmp("abc", "abd") < 0, "strcmp lt");
    CHECK(strcmp("abc", "abc") == 0, "strcmp eq");
    CHECK(strncmp("abcde", "abcXY", 3) == 0, "strncmp");
    CHECK(strchr("hello", 'l') == &("hello"[2]), "strchr");

    memset(buf, 'x', sizeof(buf));
    memcpy(buf, "kernel", 7);
    CHECK(memcmp(buf, "kernel", 7) == 0, "memcpy");

    /* printf */
    CHECK(snprintf(buf, sizeof(buf), "%d", -42) == 3 && strcmp(buf, "-42") == 0, "d");
    CHECK(snprintf(buf, sizeof(buf), "%u", 3000000000u) == 10 && strcmp(buf, "3000000000") == 0, "u");
    CHECK(snprintf(buf, sizeof(buf), "%x", 0xdeadbeef) == 8 && strcmp(buf, "deadbeef") == 0, "x");
    CHECK(snprintf(buf, sizeof(buf), "%X", 0xabcdef) == 6 && strcmp(buf, "ABCDEF") == 0, "X");
    CHECK(snprintf(buf, sizeof(buf), "%p", (void *)0x1234) == 16 && strncmp(buf, "0x00000000001234", 16) == 0, "p");
    CHECK(snprintf(buf, sizeof(buf), "%s", "hello world") == 11 && strcmp(buf, "hello world") == 0, "s");
    CHECK(snprintf(buf, sizeof(buf), "%c%c", 'A', 'B') == 2 && strcmp(buf, "AB") == 0, "c");
    CHECK(snprintf(buf, sizeof(buf), "%04d", 7) == 4 && strcmp(buf, "0007") == 0, "zero-pad");
    CHECK(snprintf(buf, sizeof(buf), "%lld", -1234567890123LL) == 14 && strcmp(buf, "-1234567890123") == 0, "lld");
    CHECK(snprintf(buf, sizeof(buf), "%llu", 18446744073709551615ULL) == 20, "llu");
    CHECK(snprintf(buf, sizeof(buf), "%llx", 0xffffffffffffffffULL) == 16, "llx");
    CHECK(snprintf(buf, sizeof(buf), "100%%") == 4 && strcmp(buf, "100%") == 0, "percent");
    CHECK(snprintf(buf, sizeof(buf), "%o", 8) == 2 && strcmp(buf, "10") == 0, "octal");
    CHECK(snprintf(buf, sizeof(buf), "%b", 5) == 3 && strcmp(buf, "101") == 0, "binary");
    CHECK(snprintf(buf, sizeof(buf), "%#x", 0xabc) == 5 && strcmp(buf, "0xabc") == 0, "alt x");

    /* truncation */
    snprintf(buf, 5, "0123456789");
    CHECK(strcmp(buf, "0123") == 0, "truncate");

    if (failures == 0) printf("ALL PASS (%s)\n", "lib/string, lib/printf");
    else printf("%d FAILURES\n", failures);
    return failures ? 1 : 0;
}
