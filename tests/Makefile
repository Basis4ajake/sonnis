# Host tests for Sonnis. Builds the real source files from ../source with the
# PC's own compiler (gcc or clang; devkitARM is NOT needed) under
# AddressSanitizer and UndefinedBehaviorSanitizer and runs them.
#
#   make            build and run everything
#   make fuzz       the parser fuzz loops, 20x longer, from a random seed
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

TESTS = xml http topology ozzy update_ver net logserver_release logserver_dev

.PHONY: all clean run language fuzz release-tool
all: run language release-tool

run: $(addprefix $(B)/test_,$(TESTS))
	@set -e; for t in $^; do ./$$t; done
	@echo "all host tests passed"

# Longer randomized run of the pure parser tests. The seed is printed so a
# failure can be replayed with: make fuzz FUZZ_SEED=<seed>
FUZZ_SCALE ?= 20
fuzz: $(B)/test_xml $(B)/test_http $(B)/test_topology $(B)/test_ozzy
	@seed="$(FUZZ_SEED)"; [ -n "$$seed" ] || seed=$$(od -An -N4 -tu4 /dev/urandom | tr -d ' '); \
	echo "fuzz seed $$seed"; \
	set -e; for t in $^; do FUZZ_SEED=$$seed FUZZ_SCALE=$(FUZZ_SCALE) ./$$t; done

language:
	@sh check_language.sh

# Self-test of tools/verify_release.py (skipped if there is no python3).
release-tool:
	@if command -v python3 >/dev/null; then python3 -I test_verify_release.py; \
	else echo "python3 not found: skipping the verify_release self-test"; fi

COMPILE = $(CC) $(CFLAGS) $(SAN) $(CPPFLAGS)

# Rebuild everything when any header (or this file) changes.
HDRS = $(wildcard $(S)/*.h shim/*.h shim/3ds/*.h) test.h Makefile
$(addprefix $(B)/test_,$(TESTS)): $(HDRS)

$(B)/test_xml: test_xml.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_xml.c $(S)/xml_util.c $(LDLIBS)

$(B)/test_http: test_http.c $(S)/http_parse.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_http.c $(S)/http_parse.c $(S)/xml_util.c $(LDLIBS)

$(B)/test_topology: test_topology.c $(S)/sonos_topology.c $(S)/http_parse.c $(S)/xml_util.c test.h | $(B)
	$(COMPILE) -o $@ test_topology.c $(S)/sonos_topology.c $(S)/http_parse.c $(S)/xml_util.c $(LDLIBS)

$(B)/test_update_ver: test_update_ver.c $(S)/update_ver.c | $(B)
	$(COMPILE) -o $@ test_update_ver.c $(S)/update_ver.c $(LDLIBS)

# ozzy.c is #included by the test (to walk its private table).
$(B)/test_ozzy: test_ozzy.c $(S)/ozzy.c test.h | $(B)
	$(COMPILE) -o $@ test_ozzy.c $(LDLIBS)

# The client code itself, against a fake speaker on 127.0.0.1:1400. shim/
# stands in for libctru.
NET_SRC = $(S)/sonos_http.c $(S)/sonos_player.c $(S)/sonos_library.c $(S)/albumart.c \
          $(S)/settings.c $(S)/ui_theme.c $(S)/netlog.c $(S)/http_parse.c $(S)/xml_util.c shim/shim.c
$(B)/test_net: test_net.c $(NET_SRC) test.h shim/3ds.h | $(B)
	$(COMPILE) -o $@ test_net.c $(NET_SRC) $(LDLIBS)

# The log server, once as in a release build and once as in a dev build.
LOG_SRC = $(S)/logserver.c $(S)/netlog.c $(S)/http_parse.c $(S)/xml_util.c shim/shim.c
$(B)/test_logserver_release: test_logserver.c $(LOG_SRC) test.h shim/3ds.h | $(B)
	$(COMPILE) -DLOGSERVER_PORT=18080 -o $@ test_logserver.c $(LOG_SRC) $(LDLIBS)
$(B)/test_logserver_dev: test_logserver.c $(LOG_SRC) test.h shim/3ds.h | $(B)
	$(COMPILE) -DLOGSERVER_PORT=18081 -DSONNIS_DEV -DSONNIS_SOUND -o $@ test_logserver.c $(LOG_SRC) $(LDLIBS)

$(B):
	@mkdir -p $(B)

clean:
	rm -rf $(B)
