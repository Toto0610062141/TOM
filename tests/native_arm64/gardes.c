/* Gardes du parseur IR de nativegen_arm64, sous des formes qu'une source
 * TOM valide ne produit pas. Ce harnais appelle directement le générateur. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "compiler/backend_native/nativegen_arm64.h"

static int failures = 0;

static void expect_generation(const char *name, TomIrModule *module, bool expected) {
    FILE *out = tmpfile();
    if (!out) {
        perror("tmpfile");
        failures++;
        return;
    }
    bool actual = tom_nativegen_arm64(out, module, "gardes.tom", 1, 1);
    if (fclose(out) != 0) {
        perror("fclose");
        failures++;
        return;
    }
    if (actual != expected) {
        fprintf(stderr, "FAIL %s : génération %s, attendue %s\n", name,
                actual ? "acceptée" : "refusée", expected ? "acceptée" : "refusée");
        failures++;
    } else {
        printf("PASS %s\n", name);
    }
}

static void test_control(void) {
    TomIrInstr instrs[] = {
        {.text = "%t1 = const 42 : Int"},
        {.text = "ret %t1"}
    };
    TomIrBlock block = {.label = "entry", .instrs = instrs, .count = 2};
    TomIrFunc func = {
        .name = "tom_f_main", .header = "def @tom_f_main() -> Int:",
        .blocks = &block, .nblocks = 1
    };
    TomIrModule module;
    memset(&module, 0, sizeof module);
    module.source_name = "gardes.tom";
    module.entry = "tom_f_main";
    module.funcs = &func;
    module.nfuncs = 1;
    expect_generation("control_valide", &module, true);
}

static void test_trailing_comma(void) {
    TomIrInstr main_instrs[] = {
        {.text = "%t1 = const 0 : Int"},
        {.text = "ret %t1"}
    };
    TomIrBlock main_block = {.label = "entry", .instrs = main_instrs, .count = 2};
    TomIrInstr bad_instrs[] = {{.text = "ret %a0"}};
    TomIrBlock bad_block = {.label = "entry", .instrs = bad_instrs, .count = 1};
    TomIrFunc funcs[] = {
        {
            .name = "tom_f_main", .header = "def @tom_f_main() -> Int:",
            .blocks = &main_block, .nblocks = 1
        },
        {
            .name = "bad", .header = "def @bad(%a0: Int,) -> Int:",
            .blocks = &bad_block, .nblocks = 1
        }
    };
    TomIrModule module;
    memset(&module, 0, sizeof module);
    module.source_name = "gardes.tom";
    module.entry = "tom_f_main";
    module.funcs = funcs;
    module.nfuncs = 2;
    expect_generation("virgule_finale_refusee", &module, false);
}

static void test_arity_mismatch(void) {
    TomIrInstr main_instrs[] = {
        {.text = "%t1 = const 1 : Int"},
        {.text = "%t2 = call @cible(%t1) : Int @1:1"},
        {.text = "ret %t2"}
    };
    TomIrBlock main_block = {.label = "entry", .instrs = main_instrs, .count = 3};
    TomIrInstr target_instrs[] = {
        {.text = "%t1 = const 0 : Int"},
        {.text = "ret %t1"}
    };
    TomIrBlock target_block = {.label = "entry", .instrs = target_instrs, .count = 2};
    TomIrFunc funcs[] = {
        {
            .name = "tom_f_main", .header = "def @tom_f_main() -> Int:",
            .blocks = &main_block, .nblocks = 1
        },
        {
            .name = "cible", .header = "def @cible() -> Int:",
            .blocks = &target_block, .nblocks = 1
        }
    };
    TomIrModule module;
    memset(&module, 0, sizeof module);
    module.source_name = "gardes.tom";
    module.entry = "tom_f_main";
    module.funcs = funcs;
    module.nfuncs = 2;
    expect_generation("arite_invalide_refusee", &module, false);
}

int main(void) {
    test_control();
    test_trailing_comma();
    test_arity_mismatch();
    if (failures) {
        fprintf(stderr, "gardes IR : %d FAIL\n", failures);
        return 1;
    }
    puts("gardes IR : 3 PASS, 0 FAIL");
    return 0;
}
