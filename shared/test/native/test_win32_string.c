// Host unit test for the bounded lstrcpyn/GetFullPathName helpers in
// win32-string.c. Run with: tools/check
// (compiled with AddressSanitizer and UndefinedBehaviorSanitizer).
//
// GPL-2.0-or-later.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "win32-string.h"

static void test_lstrcpyn_bounds(void) {
	// The KML lexer copies an undefined token out of a longer script into
	// exactly token length + 1 bytes. ASan guards that boundary.
	char buf[sizeof "Unknown"];
	memset(buf, 'x', sizeof buf);
	assert(win32_lstrcpyn(buf, "Unknown 1\nButton 11\n", sizeof buf) == buf);
	assert(strcmp(buf, "Unknown") == 0);

	win32_lstrcpyn(buf, "abc", sizeof buf);
	assert(strcmp(buf, "abc") == 0);           // short source copied whole

	win32_lstrcpyn(buf, "abcdefg", sizeof buf);
	assert(strcmp(buf, "abcdefg") == 0);       // exact fit

	memset(buf, 'x', sizeof buf);
	win32_lstrcpyn(buf, "abc", 1);
	assert(buf[0] == 0 && buf[1] == 'x');      // room for the terminator only

	memset(buf, 'x', sizeof buf);
	win32_lstrcpyn(buf, "abc", 0);
	assert(buf[0] == 'x');                     // nothing written
	win32_lstrcpyn(buf, "abc", -5);
	assert(buf[0] == 'x');

	// The source need not be terminated within the bound.
	char src[2] = { 'w', 'x' };
	win32_lstrcpyn(buf, src, 3);
	assert(strcmp(buf, "wx") == 0);
}

static void test_full_path(void) {
	char buf[16];
	char *part = NULL;
	assert(win32_full_path("/a/bc/file.e71", sizeof buf, buf, &part, '/') == 14);
	assert(strcmp(buf, "/a/bc/file.e71") == 0 && strcmp(part, "file.e71") == 0);

	memset(buf, 'x', sizeof buf);
	unsigned long need = win32_full_path("/a/very/long/path/name.e71", sizeof buf, buf, &part, '/');
	assert(need == strlen("/a/very/long/path/name.e71") + 1);
	assert(buf[0] == 'x');                     // untouched when too small

	assert(win32_full_path("noslash", sizeof buf, buf, &part, '/') == 7 && part == NULL);
	assert(win32_full_path("abc", 0, NULL, NULL, '/') == 4);
}

int main(void) {
	test_lstrcpyn_bounds();
	test_full_path();
	puts("win32-string: all tests passed");
	return 0;
}
