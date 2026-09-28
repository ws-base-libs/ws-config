// ws-config — JSON config loading, schema validation, and tree merging.
//
// DELIBERATELY NARROW. This library does three things and stops:
//   load_json(path)         read + parse a JSON file, failures as VALUES
//   validate_schema(d, s)   check a document against a declarative schema,
//                           filling in defaults for absent optional fields
//   deep_merge(base, over)  merge two parsed trees, override winning
//
// It does NOT decide precedence between tiers, does not know what a
// "user_override" whitelist is, and does not watch files. Those are policy, and
// policy belongs to the config SYSTEM that composes this lib — a base library
// that starts making product decisions stops being reusable.
//
// SCHEMA SHAPE. A declarative JSON structure using JSON-Schema vocabulary:
//
//   { "type": "object", "required": ["model_path"], "properties": {
//       "model_path": { "type": "string", "default": "/srv/ai/models" },
//       "port":       { "type": "integer", "enum": [8080, 9090], "default": 8080 },
//       "nested":     { "type": "object", "properties": { ... } } } }
//
// Supported keywords: type, required, properties, default, enum,
// additionalProperties (false, or a schema applied to extra values).
//
// ERROR FIELD PATHS. Every validation failure names the field that is wrong —
// `source` carries the dotted path (`app.model_path`), `message` says what is
// wrong with it. A config error without a field name is a scavenger hunt.
//
// DEPENDENCIES: nlohmann/json and ws-error. Nothing else.

#pragma once

#include <ws/error/error.h>

#include <expected>
#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

namespace ws::core::config {

/// What went wrong. Named enum, per ws-error's contract.
enum class ConfigLibErrorCode {
    FileNotFound,     ///< the path does not exist or cannot be opened
    ParseFailed,      ///< the file is not valid JSON
    SchemaInvalid,    ///< the SCHEMA itself is malformed — a bug in the caller
    TypeMismatch,     ///< a field has the wrong type
    MissingRequired,  ///< a field named in `required` is absent
    EnumViolation,    ///< a field's value is not one of the permitted ones
    UnknownField,     ///< a field appears that the schema does not declare
};

using ConfigLibError = ws::Error<ConfigLibErrorCode>;

using Json = nlohmann::json;

/// Read and parse a JSON file. Parse failures are values, never exceptions —
/// `message` says what is wrong and `source` says where in the text, when the
/// parser gives us a position.
[[nodiscard]] auto load_json(std::filesystem::path const& path)
    -> std::expected<Json, ConfigLibError>;

/// Validate `doc` against `schema`, applying `default` to every absent optional
/// field. Takes `doc` by reference BECAUSE defaults are applied in place — that
/// is the whole point of a default: the caller reads the effective value from
/// the same object it validated, with no second step to forget.
///
/// Fails on the first violation, naming the offending field in `source`.
[[nodiscard]] auto validate_schema(Json& doc, Json const& schema)
    -> std::expected<void, ConfigLibError>;

/// Deep-merge `over` onto `base`. Objects merge recursively; everything else is
/// REPLACED by `over`. `over` wins on conflicts — this is the primitive a config
/// system uses for "code default -> dev config -> user config", where the
/// right-most layer is the strongest.
[[nodiscard]] auto deep_merge(Json const& base, Json const& over) -> Json;

}  // namespace ws::core::config
