// ws-config — standalone suite.
//
// Covers the six cases the brief names: happy paths, type mismatches WITH FIELD
// PATHS, required-missing, defaults applied, enum violations, merge precedence.
#include <ws/config/config.h>

#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

namespace {

using ws::core::config::ConfigLibErrorCode;
using ws::core::config::Json;
namespace fs = std::filesystem;

auto write_file(char const* name, std::string const& body) -> std::string {
    fs::path p = fs::path{"build"} / name;
    fs::create_directories(p.parent_path());
    std::ofstream{p} << body;
    return p.string();
}

auto sample_schema() -> Json {
    return Json::parse(R"({
        "type": "object",
        "required": ["model_path"],
        "additionalProperties": false,
        "properties": {
            "model_path": { "type": "string", "default": "/srv/ai/models" },
            "port":       { "type": "integer", "enum": [8080, 9090], "default": 8080 },
            "log_level":  { "type": "string", "default": "info" },
            "nested": {
                "type": "object",
                "properties": { "depth": { "type": "integer", "default": 3 } }
            }
        }
    })");
}

}  // namespace

// --- happy paths -------------------------------------------------------------
TEST(Config, LoadParsesAValidFile) {
    auto const path = write_file("ok.json", R"({"a": 1, "b": "two"})");
    auto doc = ws::core::config::load_json(path);
    ASSERT_TRUE(doc.has_value()) << doc.error().message.value_or("");
    EXPECT_EQ(doc->at("a"), 1);
    EXPECT_EQ(doc->at("b"), "two");
}

TEST(Config, ValidateAcceptsAWellFormedDocument) {
    Json doc = Json::parse(R"({"model_path": "/m", "port": 8080})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    EXPECT_TRUE(r.has_value()) << (r ? "" : r.error().message.value_or(""));
}

TEST(Config, LoadReportsAMissingFileAsAValue) {
    auto doc = ws::core::config::load_json("build/definitely-absent.json");
    ASSERT_FALSE(doc.has_value());
    EXPECT_EQ(doc.error().code, ConfigLibErrorCode::FileNotFound);
    EXPECT_TRUE(doc.error().source.has_value());
}

TEST(Config, LoadReportsMalformedJsonAsAValue) {
    auto const path = write_file("broken.json", R"({"a": )");
    auto doc = ws::core::config::load_json(path);
    ASSERT_FALSE(doc.has_value());
    EXPECT_EQ(doc.error().code, ConfigLibErrorCode::ParseFailed);
}

// --- type mismatches, WITH FIELD PATHS ---------------------------------------
TEST(Config, TypeMismatchNamesTheFieldPath) {
    Json doc = Json::parse(R"({"model_path": "/m", "nested": {"depth": "deep"}})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ConfigLibErrorCode::TypeMismatch);
    // The whole point: the error says WHICH field.
    EXPECT_EQ(r.error().source.value_or(""), "nested.depth");
    EXPECT_NE(r.error().message->find("expected integer"), std::string::npos);
}

TEST(Config, TopLevelTypeMismatchUsesTheFieldAlone) {
    Json doc = Json::parse(R"({"model_path": 42})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ConfigLibErrorCode::TypeMismatch);
    EXPECT_EQ(r.error().source.value_or(""), "model_path");
}

// --- required-missing --------------------------------------------------------
TEST(Config, RequiredFieldMissingNamesTheField) {
    Json doc = Json::parse(R"({"port": 8080})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ConfigLibErrorCode::MissingRequired);
    EXPECT_EQ(r.error().source.value_or(""), "model_path");
}

// --- defaults applied --------------------------------------------------------
TEST(Config, DefaultsAreAppliedForAbsentFields) {
    Json doc = Json::parse(R"({"model_path": "/m"})");
    ASSERT_TRUE(ws::core::config::validate_schema(doc, sample_schema()).has_value());

    EXPECT_EQ(doc.at("port"), 8080);            // top-level default
    EXPECT_EQ(doc.at("log_level"), "info");     // untouched by the caller
    ASSERT_TRUE(doc.contains("nested"));
    EXPECT_EQ(doc.at("nested").at("depth"), 3); // nested default
}

TEST(Config, CallerSuppliedValuesBeatDefaults) {
    Json doc = Json::parse(R"({"model_path": "/m", "port": 9090, "log_level": "debug"})");
    ASSERT_TRUE(ws::core::config::validate_schema(doc, sample_schema()).has_value());
    EXPECT_EQ(doc.at("port"), 9090);
    EXPECT_EQ(doc.at("log_level"), "debug");
}

// --- enum violations ---------------------------------------------------------
TEST(Config, EnumViolationNamesTheField) {
    Json doc = Json::parse(R"({"model_path": "/m", "port": 1234})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ConfigLibErrorCode::EnumViolation);
    EXPECT_EQ(r.error().source.value_or(""), "port");
}

// --- unknown fields ----------------------------------------------------------
TEST(Config, UnknownFieldIsRejectedWhenForbidden) {
    Json doc = Json::parse(R"({"model_path": "/m", "nonsense": true})");
    auto r = ws::core::config::validate_schema(doc, sample_schema());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ConfigLibErrorCode::UnknownField);
    EXPECT_EQ(r.error().source.value_or(""), "nonsense");
}

// --- merge precedence --------------------------------------------------------
TEST(Config, DeepMergeOverrideWins) {
    Json const base     = Json::parse(R"({"a": 1, "nested": {"x": 1, "y": 2}})");
    Json const override = Json::parse(R"({"a": 9, "nested": {"y": 20, "z": 30}})");
    Json const merged   = ws::core::config::deep_merge(base, override);

    EXPECT_EQ(merged.at("a"), 9);              // replaced
    EXPECT_EQ(merged.at("nested").at("x"), 1); // kept — only present in base
    EXPECT_EQ(merged.at("nested").at("y"), 20);// replaced
    EXPECT_EQ(merged.at("nested").at("z"), 30);// added
}

TEST(Config, DeepMergeReplacesNonObjectsOutright) {
    Json const base     = Json::parse(R"({"list": [1, 2, 3]})");
    Json const override = Json::parse(R"({"list": [9]})");
    Json const merged   = ws::core::config::deep_merge(base, override);
    EXPECT_EQ(merged.at("list").size(), 1u);   // arrays are replaced, not concatenated
    EXPECT_EQ(merged.at("list").at(0), 9);
}

TEST(Config, DeepMergeIsTheTierPrimitive) {
    // code default -> dev config -> user config: the right-most layer wins.
    Json const tier0 = Json::parse(R"({"port": 8080, "log_level": "info", "threads": 4})");
    Json const tier1 = Json::parse(R"({"log_level": "debug", "threads": 8})");
    Json const tier2 = Json::parse(R"({"port": 9090})");
    auto const effective =
        ws::core::config::deep_merge(ws::core::config::deep_merge(tier0, tier1), tier2);
    EXPECT_EQ(effective.at("port"), 9090);      // user wins
    EXPECT_EQ(effective.at("log_level"), "debug"); // dev beats code
    EXPECT_EQ(effective.at("threads"), 8);      // dev beats code
}
