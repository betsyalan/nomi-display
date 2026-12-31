#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "nomi/storage.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

static int test_app_id_rules(void)
{
    const char *valid[] = {"a", "today", "app_1", "a23456789012345678901234"};
    const char *invalid[] = {NULL, "", "Today", "1app", "app-id", "app.id", "app/id",
                             "a234567890123456789012345"};
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
        TEST_ASSERT(core_storage_app_id_valid(valid[i]));
    }
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        TEST_ASSERT(!core_storage_app_id_valid(invalid[i]));
    }
    return 0;
}

static int test_rel_path_accepts_valid_boundaries(void)
{
    const char *valid[] = {"file", "a/b", "a/b/c/d", "A-z_0.9", "..name", ".hidden",
                           "myconfig.json"};
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
        TEST_ASSERT(core_storage_rel_path_valid(valid[i]));
    }
    char seg64[65];
    memset(seg64, 'a', 64);
    seg64[64] = '\0';
    TEST_ASSERT(core_storage_rel_path_valid(seg64));
    char s40[41];
    char s37[38];
    memset(s40, 'a', 40);
    s40[40] = '\0';
    memset(s37, 'b', 37);
    s37[37] = '\0';
    char path160[161];
    int written = snprintf(path160, sizeof path160, "%s/%s/%s/%s", s40, s40, s40, s37);
    TEST_ASSERT(written == 160);
    TEST_ASSERT(core_storage_rel_path_valid(path160));
    return 0;
}

static int test_rel_path_rejects_bad_syntax(void)
{
    const char *invalid[] = {NULL, "", "/a", "a/", "a//b", ".", "..", "a/./b",
                             "a/../b", "a/b/c/d/e", "a b", "a\\b", "a$b", "a:b"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        TEST_ASSERT(!core_storage_rel_path_valid(invalid[i]));
    }
    char seg65[66];
    memset(seg65, 'a', 65);
    seg65[65] = '\0';
    TEST_ASSERT(!core_storage_rel_path_valid(seg65));
    return 0;
}

static int test_rel_path_rejects_reserved_and_length(void)
{
    const char *reserved[] = {"config.json", "a/config.json", "a/config.json/b",
                              "config.json/x"};
    for (size_t i = 0; i < sizeof(reserved) / sizeof(reserved[0]); ++i) {
        TEST_ASSERT(!core_storage_rel_path_valid(reserved[i]));
    }
    char s64[65];
    char s29[30];
    memset(s64, 'a', 64);
    s64[64] = '\0';
    memset(s29, 'b', 29);
    s29[29] = '\0';
    char path161[162];
    int written = snprintf(path161, sizeof path161, "%s/%s/%s/d", s64, s64, s29);
    TEST_ASSERT(written == 161);
    TEST_ASSERT(!core_storage_rel_path_valid(path161));
    return 0;
}

static int test_build_paths(void)
{
    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    char area[CORE_STORAGE_MANAGED_PATH_MAX];
    char tiny[8];
    char tiny_area[8];
    char sentinel[8] = "ABCDEFG";
    TEST_ASSERT(core_storage_build_area_path("today", CORE_STORAGE_AREA_STATE, area,
                                             sizeof area) == ESP_OK);
    TEST_ASSERT(strcmp(area, "/data/apps/today/state") == 0);
    TEST_ASSERT(core_storage_build_area_path("custom", CORE_STORAGE_AREA_CACHE, area,
                                             sizeof area) == ESP_OK);
    TEST_ASSERT(strcmp(area, "/data/apps/custom/cache") == 0);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a/b.txt",
                                            path, sizeof path) == ESP_OK);
    TEST_ASSERT(strcmp(path, "/data/apps/today/state/a/b.txt") == 0);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_CACHE, "f", path,
                                            sizeof path) == ESP_OK);
    TEST_ASSERT(strcmp(path, "/data/apps/today/cache/f") == 0);
    TEST_ASSERT(core_storage_build_area_path(NULL, CORE_STORAGE_AREA_STATE, path,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_area_path("today", (core_storage_area_t)7, path,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_area_path("today", CORE_STORAGE_AREA_STATE, NULL,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "bad path",
                                            path, sizeof path) == ESP_ERR_NOMI_VALIDATION);
    memcpy(tiny, sentinel, sizeof sentinel);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a", tiny,
                                            sizeof tiny) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(memcmp(tiny, sentinel, sizeof sentinel) == 0);
    memcpy(tiny_area, sentinel, sizeof sentinel);
    TEST_ASSERT(core_storage_build_area_path("today", CORE_STORAGE_AREA_STATE, tiny_area,
                                             sizeof tiny_area) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(memcmp(tiny_area, sentinel, sizeof sentinel) == 0);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a", NULL,
                                            0) == ESP_ERR_NOMI_VALIDATION);
    char config_path[CORE_STORAGE_MANAGED_PATH_MAX];
    TEST_ASSERT(core_storage_build_app_config_path("today", config_path,
                                                   sizeof config_path) == ESP_OK);
    TEST_ASSERT(strcmp(config_path, "/data/apps/today/config.json") == 0);
    char config_sentinel[4] = "XYZ";
    TEST_ASSERT(core_storage_build_app_config_path("today", config_sentinel,
                                                   sizeof config_sentinel)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(memcmp(config_sentinel, "XYZ", 3) == 0);
    TEST_ASSERT(core_storage_build_app_config_path("bad id", config_path,
                                                   sizeof config_path)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_app_id_rules", test_app_id_rules},
        {"test_rel_path_accepts_valid_boundaries", test_rel_path_accepts_valid_boundaries},
        {"test_rel_path_rejects_bad_syntax", test_rel_path_rejects_bad_syntax},
        {"test_rel_path_rejects_reserved_and_length",
         test_rel_path_rejects_reserved_and_length},
        {"test_build_paths", test_build_paths},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_storage_path\n");
    return 0;
}
