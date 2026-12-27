# TOM — compilateur de bootstrap en C11 (OD-055).
# Cibles :
#   make            construit build/tomc, build/tomlex et build/tomparse
#   make test       mots-clés + lexer + parser + compilateur + lint + fmt + outillage
#   make sanitize   construit avec ASan/UBSan et relance les tests
#   make fuzz       fuzzing lexer/parser et test différentiel du compilateur (python3), sous sanitizers
#   make pdf        régénère docs/pdf/ (exemples vérifiés par tomc ; nécessite reportlab)
#   make conformance  suite complète (make test) + contrôles croisés grammaire/spec/livre/backends
#   make clean

CC      ?= cc
CSTD    := -std=c11
WARN    := -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wno-sign-conversion \
           -Wstrict-prototypes -Wmissing-prototypes
OPT     ?= -O2
CFLAGS  ?= $(OPT) -g
SAN     := -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

LIB     := compiler/common/utf8.c compiler/common/prelude.c compiler/diag/diag.c \
           compiler/lexer/lexer.c compiler/parser/parser.c compiler/resolver/resolver.c \
           compiler/typecheck/typecheck.c compiler/verifier/verifier.c compiler/backend_c11/codegen.c \
           compiler/backend_llvm/llvmgen.c compiler/backend_native/nativegen.c \
           compiler/backend_native/nativegen_arm64.c \
           compiler/lint/lint.c compiler/fmt/fmt.c compiler/common/sha256.c \
           compiler/driver/manifest.c
HDR     := compiler/common/utf8.h compiler/common/prelude.h compiler/diag/diag.h \
           compiler/lexer/lexer.h compiler/parser/parser.h compiler/resolver/resolver.h \
           compiler/typecheck/typecheck.h compiler/verifier/verifier.h compiler/backend_c11/codegen.h \
           compiler/backend_llvm/llvmgen.h compiler/backend_native/nativegen.h \
           compiler/backend_native/nativegen_arm64.h \
           compiler/lint/lint.h compiler/fmt/fmt.h compiler/common/sha256.h \
           compiler/driver/manifest.h

BUILD   ?= build
TOMLEX  := $(BUILD)/tomlex
TOMPARSE:= $(BUILD)/tomparse
TOMC    := $(BUILD)/tomc
EMBED   := $(BUILD)/embed
GEN     := $(BUILD)/gen/embedded.c

.PHONY: all test sanitize fuzz pdf clean conformance

all: $(TOMLEX) $(TOMPARSE) $(TOMC)

$(EMBED): tools/embed.c
	@mkdir -p $(BUILD)
	$(CC) $(CSTD) $(WARN) -O1 -o $@ tools/embed.c

$(GEN): $(EMBED) runtime/tom_runtime.h spec/diagnostics.toml stdlib/text.tom stdlib/collections.tom stdlib/io.tom stdlib/time.tom stdlib/json.tom stdlib/path.tom stdlib/fs.tom stdlib/math.tom stdlib/encoding.tom stdlib/flow.tom
	@mkdir -p $(BUILD)/gen
	$(EMBED) tom_embedded_runtime runtime/tom_runtime.h > $@.tmp
	$(EMBED) tom_embedded_diagnostics spec/diagnostics.toml >> $@.tmp
	$(EMBED) tom_embedded_std_text stdlib/text.tom >> $@.tmp
	$(EMBED) tom_embedded_std_collections stdlib/collections.tom >> $@.tmp
	$(EMBED) tom_embedded_std_io stdlib/io.tom >> $@.tmp
	$(EMBED) tom_embedded_std_time stdlib/time.tom >> $@.tmp
	$(EMBED) tom_embedded_std_json stdlib/json.tom >> $@.tmp
	$(EMBED) tom_embedded_std_path stdlib/path.tom >> $@.tmp
	$(EMBED) tom_embedded_std_fs stdlib/fs.tom >> $@.tmp
	$(EMBED) tom_embedded_std_math stdlib/math.tom >> $@.tmp
	$(EMBED) tom_embedded_std_encoding stdlib/encoding.tom >> $@.tmp
	$(EMBED) tom_embedded_std_flow stdlib/flow.tom >> $@.tmp
	mv $@.tmp $@

$(TOMC): $(LIB) $(HDR) compiler/ir/ir.c compiler/ir/ir.h compiler/ir/optimizer.c compiler/ir/optimizer.h compiler/driver/tomc.c compiler/driver/program.c compiler/driver/embedded.h $(GEN)
	@mkdir -p $(BUILD)
	$(CC) $(CSTD) $(WARN) $(CFLAGS) $(EXTRA) -o $@ $(LIB) compiler/ir/ir.c compiler/ir/optimizer.c compiler/driver/tomc.c compiler/driver/program.c $(GEN)

$(TOMLEX): $(LIB) $(HDR) tools/tomlex.c
	@mkdir -p $(BUILD)
	$(CC) $(CSTD) $(WARN) $(CFLAGS) $(EXTRA) -o $@ $(LIB) tools/tomlex.c

$(TOMPARSE): $(LIB) $(HDR) tools/tomparse.c
	@mkdir -p $(BUILD)
	$(CC) $(CSTD) $(WARN) $(CFLAGS) $(EXTRA) -o $@ $(LIB) tools/tomparse.c

test: $(TOMLEX) $(TOMPARSE) $(TOMC)
	sh scripts/check_keywords.sh
	sh scripts/run_lexer_tests.sh $(TOMLEX)
	sh scripts/run_parser_tests.sh $(TOMPARSE)
	sh scripts/run_compiler_tests.sh $(TOMC)
	sh scripts/run_module_tests.sh $(TOMC)
	sh scripts/run_stdlib_tests.sh $(TOMC)
	sh scripts/run_macos_llvm_tests.sh $(TOMC)
	sh scripts/run_macos_native_arm64_tests.sh $(TOMC)
	sh scripts/check_tomc_test.sh $(TOMC)
	sh scripts/run_contract_tests.sh $(TOMC)
	sh scripts/run_ir_tests.sh $(TOMC)
	sh scripts/run_optimizer_tests.sh $(TOMC)
	sh scripts/run_parity_tests.sh $(TOMC)
	sh scripts/run_zeta_tests.sh $(TOMC)
	sh scripts/run_ffi_tests.sh $(TOMC)
	sh scripts/run_ffi_export_tests.sh $(TOMC)
	sh scripts/run_ffi_zlib_tests.sh $(TOMC)
	sh scripts/run_lint_tests.sh $(TOMC)
	sh scripts/run_fmt_tests.sh $(TOMC) $(TOMPARSE)
	sh scripts/check_tooling.sh $(TOMC)
	sh scripts/check_manifest.sh $(TOMC)
	sh scripts/bootstrap_selfhost.sh $(TOMC)

sanitize:
	$(MAKE) BUILD=build-san EXTRA="$(SAN)" OPT=-O1 test

conformance: test
	sh scripts/run_conformance.sh $(TOMC)

fuzz:
	$(MAKE) BUILD=build-san EXTRA="$(SAN)" OPT=-O1 build-san/tomlex build-san/tomparse
	python3 scripts/fuzz_lexer.py build-san/tomlex
	python3 scripts/fuzz_parser.py build-san/tomparse
	$(MAKE) BUILD=build-san EXTRA="$(SAN)" OPT=-O1 build-san/tomc
	ASAN_OPTIONS=detect_leaks=0 TOM_CC="$(CC) $(SAN)" python3 scripts/fuzz_compiler.py build-san/tomc 500

pdf: $(TOMC)
	python3 scripts/build_pdfs.py $(TOMC)

clean:
	rm -rf build build-san
