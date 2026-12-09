# Host tests for Sonnis. Builds the real source files from ../source with the
# PC's own compiler (gcc or clang; devkitARM is NOT needed) under
# AddressSanitizer and UndefinedBehaviorSanitizer and runs them.
#
#   make            build and run everything
#   make CC=clang   same, with clang
#   make SAN=       without sanitizers (for a quick look with a debugger)
#   make clean
#
# See ../docs/TESTING.md for what each test covers.

CC      ?= cc
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS  ?= -std=gnu11 -g -O1 -fno-omit-frame-pointer -Wall -Wextra -Werror -Wno-unused-parameter
CPPFLAGS = -Ishim -I../source -DAPP_VERSION=\"test\"
LDLIBS   = -lpthread -lm
B        = build
S        = ../source

# Abort on the first sanitizer report and treat leaks as failures.
export ASAN_OPTIONS  = abort_on_error=1:detect_leaks=1
export UBSAN_OPTIONS = print_stacktrace=1:halt_on_error=1

TESTS = xml http topology

.PHONY: all clean run language
all: run language

run: $(addprefix $(B)/test_,$(TESTS))
	@set -e; for t in $^; do ./$$t; done
	@echo "all host tests passed"

language:
	@sh check_language.sh

COMPILE = $(CC) $(CFLAGS) $(SAN) $(CPPFLAGS)

$(B)/test_xml: test_xml.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_xml.c $(S)/xml_util.c $(LDLIBS)

$(B)/test_http: test_http.c $(S)/http_parse.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_http.c $(S)/http_parse.c $(S)/xml_util.c $(LDLIBS)

$(B)/test_topology: test_topology.c $(S)/sonos_topology.c $(S)/http_parse.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_topology.c $(S)/sonos_topology.c $(S)/http_parse.c $(S)/xml_util.c $(LDLIBS)

$(B):
	@mkdir -p $(B)

clean:
	rm -rf $(B)
