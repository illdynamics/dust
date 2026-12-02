#include <dust/manifest.h>

#include <stdlib.h>

#include "test_harness.h"

static int test_full_manifest(void) {
    static const char text[] =
        "[package]\n"
        "name = \"demo_app\"\n"
        "version = \"0.1.0-alpha\"\n"
        "edition = \"2026\"\n"
        "profile = \"alloc\"\n"
        "\n"
        "[targets]\n"
        "main = \"src/main.dust\"\n"
        "tests = [\"tests/a.dust\", \"tests/b.dust\"]\n";
    DustManifest m;
    DustManifestError e;
    CHECK(dust_manifest_parse("dust.toml", text, sizeof(text) - 1, &m, &e));
    CHECK_STR_EQ(m.name, "demo_app");
    CHECK_STR_EQ(m.version, "0.1.0-alpha");
    CHECK_STR_EQ(m.edition, "2026");
    CHECK_STR_EQ(m.profile, "alloc");
    CHECK_STR_EQ(m.main_path, "src/main.dust");
    CHECK_SIZE_EQ(m.test_count, 2);
    CHECK_STR_EQ(m.test_paths[0], "tests/a.dust");
    CHECK_STR_EQ(m.test_paths[1], "tests/b.dust");
    dust_manifest_free(&m);
    return 0;
}

static int test_minimal_crlf_bom(void) {
    static const char text[] =
        "\xEF\xBB\xBF[package]\r\n"
        "name = \"mini\"\r\n"
        "version = \"0.0.1\"\r\n"
        "\r\n"
        "[targets]\r\n"
        "main = \"src/main.dust\"\r\n";
    DustManifest m;
    DustManifestError e;
    CHECK(dust_manifest_parse("dust.toml", text, sizeof(text) - 1, &m, &e));
    CHECK_STR_EQ(m.name, "mini");
    CHECK_STR_EQ(m.version, "0.0.1");
    CHECK(m.edition == NULL);
    CHECK_STR_EQ(m.profile, "host");
    CHECK_STR_EQ(m.main_path, "src/main.dust");
    CHECK_SIZE_EQ(m.test_count, 0);
    dust_manifest_free(&m);
    return 0;
}

static int test_comments_and_unknowns(void) {
    static const char text[] =
        "# leading comment\n"
        "[package]\n"
        "name = \"unknowns_ok\"\n"
        "version = \"1.0.0\"\n"
        "future_field = \"reserved\" # trailing comment\n"
        "\n"
        "[targets]\n"
        "main = \"src/main.dust\"\n"
        "bogus_number = 42\n"
        "\n"
        "[workspace]\n"
        "members = [\"one\", \"two\"]\n";
    DustManifest m;
    DustManifestError e;
    CHECK(dust_manifest_parse("dust.toml", text, sizeof(text) - 1, &m, &e));
    CHECK_STR_EQ(m.name, "unknowns_ok");
    CHECK_STR_EQ(m.profile, "host");
    CHECK_STR_EQ(m.main_path, "src/main.dust");
    dust_manifest_free(&m);
    return 0;
}

static int test_invalid_name(void) {
    static const char text[] =
        "[package]\nname = \"9bad\"\nversion = \"1\"\n"
        "[targets]\nmain = \"src/main.dust\"\n";
    DustManifest m;
    DustManifestError e;
    CHECK(!dust_manifest_parse("dust.toml", text, sizeof(text) - 1, &m, &e));
    CHECK_INT_EQ(e.kind, DUST_MANIFEST_ERR_PARSE);
    CHECK(e.message[0] != '\0');
    dust_manifest_free(&m);
    return 0;
}

static int test_missing_required(void) {
    static const char text[] =
        "[package]\nname = \"no_version\"\n"
        "[targets]\nmain = \"src/main.dust\"\n";
    DustManifest m;
    DustManifestError e;
    CHECK(!dust_manifest_parse("dust.toml", text, sizeof(text) - 1, &m, &e));
    CHECK_INT_EQ(e.line, 1);
    CHECK_INT_EQ(e.column, 1);
    dust_manifest_free(&m);
    return 0;
}

static int test_unsafe_paths(void) {
    static const char absolute[] =
        "[package]\nname = \"abs\"\nversion = \"1\"\n"
        "[targets]\nmain = \"/etc/passwd\"\n";
    static const char dotdot[] =
        "[package]\nname = \"dotdot\"\nversion = \"1\"\n"
        "[targets]\nmain = \"../escape.dust\"\n";
    DustManifest m;
    DustManifestError e;
    CHECK(!dust_manifest_parse("dust.toml", absolute, sizeof(absolute) - 1,
                               &m, &e));
    dust_manifest_free(&m);
    CHECK(!dust_manifest_parse("dust.toml", dotdot, sizeof(dotdot) - 1, &m,
                               &e));
    dust_manifest_free(&m);
    return 0;
}

static int test_duplicate_and_bad_syntax(void) {
    static const char dup[] =
        "[package]\nname = \"a\"\nname = \"b\"\nversion = \"1\"\n"
        "[targets]\nmain = \"src/main.dust\"\n";
    static const char escape[] =
        "[package]\nname = \"bad\\qescape\"\nversion = \"1\"\n"
        "[targets]\nmain = \"src/main.dust\"\n";
    static const char array[] =
        "[package]\nname = \"arr\"\nversion = \"1\"\n"
        "[targets]\nmain = \"src/main.dust\"\ntests = [\"a.dust\",]\n";
    DustManifest m;
    DustManifestError e;
    CHECK(!dust_manifest_parse("dust.toml", dup, sizeof(dup) - 1, &m, &e));
    dust_manifest_free(&m);
    CHECK(!dust_manifest_parse("dust.toml", escape, sizeof(escape) - 1, &m,
                               &e));
    CHECK_INT_EQ(e.line, 2);
    dust_manifest_free(&m);
    CHECK(!dust_manifest_parse("dust.toml", array, sizeof(array) - 1, &m, &e));
    CHECK_INT_EQ(e.line, 6);
    dust_manifest_free(&m);
    return 0;
}

static int test_resolve_path(void) {
    char *abs = dust_manifest_resolve_path("/x/dust/dust.toml",
                                           "src/main.dust");
    char *rel = dust_manifest_resolve_path("dust.toml", "tests/a.dust");
    CHECK(abs != NULL);
    CHECK(rel != NULL);
    CHECK_STR_EQ(abs, "/x/dust/src/main.dust");
    CHECK_STR_EQ(rel, "tests/a.dust");
    free(abs);
    free(rel);
    CHECK(dust_manifest_resolve_path("dust.toml", "/abs.dust") == NULL);
    CHECK(dust_manifest_resolve_path("dust.toml", "../escape.dust") == NULL);
    CHECK(dust_manifest_resolve_path("dust.toml", "a//b.dust") == NULL);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "full_manifest", test_full_manifest },
        { "minimal_crlf_bom", test_minimal_crlf_bom },
        { "comments_and_unknowns", test_comments_and_unknowns },
        { "invalid_name", test_invalid_name },
        { "missing_required", test_missing_required },
        { "unsafe_paths", test_unsafe_paths },
        { "duplicate_and_bad_syntax", test_duplicate_and_bad_syntax },
        { "resolve_path", test_resolve_path }
    };
    return dust_run_tests("test_manifest", tests,
                          sizeof(tests) / sizeof(tests[0]));
}
