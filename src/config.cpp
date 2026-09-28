// ws-config — implementation.
#include <ws/config/config.h>

#include <fstream>

namespace ws::core::config {
namespace {

auto fail(ConfigLibErrorCode code, std::string message, std::string path)
    -> std::expected<void, ConfigLibError> {
    return std::unexpected(ConfigLibError{
        .code    = code,
        .message = std::move(message),
        .source  = std::move(path),
    });
}

/// The JSON type name a schema's `type` keyword expects.
auto type_name(Json const& value) -> char const* {
    if (value.is_object())    return "object";
    if (value.is_array())     return "array";
    if (value.is_string())    return "string";
    if (value.is_boolean())   return "boolean";
    if (value.is_number_integer()) return "integer";
    if (value.is_number())    return "number";
    if (value.is_null())      return "null";
    return "unknown";
}

auto type_matches(std::string const& want, Json const& value) -> bool {
    if (want == "object")  return value.is_object();
    if (want == "array")   return value.is_array();
    if (want == "string")  return value.is_string();
    if (want == "boolean") return value.is_boolean();
    if (want == "number")  return value.is_number();
    if (want == "integer") return value.is_number_integer();
    if (want == "null")    return value.is_null();
    return false;
}

auto apply_defaults(Json& doc, Json const& schema) -> bool {
    if (!doc.is_object() || !schema.is_object()) {
        return true;
    }
    auto props = schema.find("properties");
    if (props == schema.end()) {
        return true;
    }
    for (auto const& [name, sub] : props->items()) {
        if (!doc.contains(name)) {
            if (sub.contains("default")) {
                doc[name] = sub.at("default");
            } else if (sub.is_object() && sub.contains("properties")) {
                Json probe = Json::object();
                if (!apply_defaults(probe, sub)) {
                    return false;
                }
                if (!probe.empty()) {
                    doc[name] = std::move(probe);
                }
            }
        } else if (doc[name].is_object() && sub.is_object()) {
            if (!apply_defaults(doc[name], sub)) {
                return false;
            }
        }
    }
    return true;
}

/// Validate one node. `where` is the dotted path so errors can point at a field.
auto validate_node(Json& doc, Json const& schema, std::string const& where)
    -> std::expected<void, ConfigLibError> {
    if (!schema.is_object()) {
        return fail(ConfigLibErrorCode::SchemaInvalid,
                    "schema node must be a JSON object", where);
    }

    // ---- type -------------------------------------------------------------
    if (auto it = schema.find("type"); it != schema.end()) {
        if (!it->is_string()) {
            return fail(ConfigLibErrorCode::SchemaInvalid, "'type' must be a string", where);
        }
        if (!type_matches(it->get<std::string>(), doc)) {
            return fail(ConfigLibErrorCode::TypeMismatch,
                        std::string{"expected "} + it->get<std::string>() + ", got " +
                            type_name(doc),
                        where);
        }
    }

    // ---- enum -------------------------------------------------------------
    if (auto it = schema.find("enum"); it != schema.end()) {
        if (!it->is_array()) {
            return fail(ConfigLibErrorCode::SchemaInvalid, "'enum' must be an array", where);
        }
        bool allowed = false;
        for (auto const& option : *it) {
            if (option == doc) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            return fail(ConfigLibErrorCode::EnumViolation,
                        "value is not one of the permitted options", where);
        }
    }

    // ---- objects: required, properties, additionalProperties ---------------
    if (doc.is_object()) {
        if (auto it = schema.find("required"); it != schema.end()) {
            if (!it->is_array()) {
                return fail(ConfigLibErrorCode::SchemaInvalid, "'required' must be an array",
                            where);
            }
            for (auto const& name : *it) {
                if (!doc.contains(name.get<std::string>())) {
                    std::string const field = where.empty() ? name.get<std::string>()
                                                           : where + "." + name.get<std::string>();
                    return fail(ConfigLibErrorCode::MissingRequired,
                                "required field is missing", field);
                }
            }
        }

        // Apply defaults BEFORE validating children, so a defaulted field is
        // validated exactly like one the caller supplied.
        //
        // A defaulted field is applied even when its PARENT object is absent —
        // the parent is created to hold it. Otherwise `nested.depth`'s default
        // would be unreachable whenever `nested` was omitted, which is exactly
        // the case a default exists to handle. Validation does not otherwise
        // invent structure: only ancestors on the path to a declared default
        // appear.
        if (auto props = schema.find("properties"); props != schema.end()) {
            for (auto const& [name, sub] : props->items()) {
                if (!doc.contains(name)) {
                    if (sub.contains("default")) {
                        doc[name] = sub.at("default");
                    } else if (sub.is_object() && sub.contains("properties")) {
                        // Recurse to see whether anything below wants a default;
                        // create the object only if it does.
                        Json probe = Json::object();
                        auto r = apply_defaults(probe, sub);
                        if (r && !probe.empty()) {
                            doc[name] = std::move(probe);
                        }
                    }
                } else if (doc[name].is_object() && sub.is_object()) {
                    apply_defaults(doc[name], sub);
                }
            }
        }

        if (auto props = schema.find("properties"); props != schema.end()) {
            for (auto const& key : doc.items()) {
                auto const& name = key.key();
                auto        sub  = props->find(name);
                std::string const field = where.empty() ? name : where + "." + name;
                if (sub != props->end()) {
                    if (auto r = validate_node(doc[name], *sub, field); !r) {
                        return r;
                    }
                } else if (auto ap = schema.find("additionalProperties");
                           ap != schema.end() && ap->is_object()) {
                    if (auto r = validate_node(doc[name], *ap, field); !r) {
                        return r;
                    }
                } else if (ap != schema.end() && ap->is_boolean() && !ap->get<bool>()) {
                    return fail(ConfigLibErrorCode::UnknownField, "unknown field", field);
                }
            }
        }
    }

    return {};
}

}  // namespace

auto load_json(std::filesystem::path const& path) -> std::expected<Json, ConfigLibError> {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::unexpected(ConfigLibError{
            .code    = ConfigLibErrorCode::FileNotFound,
            .message = std::string{"no such file"}.append(": ").append(path.string()),
            .source  = path.string(),
        });
    }
    std::ifstream in{path};
    if (!in) {
        return std::unexpected(ConfigLibError{
            .code    = ConfigLibErrorCode::FileNotFound,
            .message = std::string{"cannot open file"}.append(": ").append(path.string()),
            .source  = path.string(),
        });
    }

    Json doc = Json::parse(in, nullptr, /*allow_exceptions=*/false, /*ignore_comments=*/true);
    if (doc.is_discarded()) {
        return std::unexpected(ConfigLibError{
            .code    = ConfigLibErrorCode::ParseFailed,
            .message = std::string{"not valid JSON: "}.append(path.string()),
            .source  = path.string(),
        });
    }
    return doc;
}

auto validate_schema(Json& doc, Json const& schema) -> std::expected<void, ConfigLibError> {
    return validate_node(doc, schema, {});
}

auto deep_merge(Json const& base, Json const& over) -> Json {
    if (!base.is_object() || !over.is_object()) {
        return over;   // non-objects: the override wins outright
    }
    Json out = base;
    for (auto const& [key, value] : over.items()) {
        auto it = out.find(key);
        if (it != out.end() && it->is_object() && value.is_object()) {
            *it = deep_merge(*it, value);
        } else {
            out[key] = value;
        }
    }
    return out;
}

}  // namespace ws::core::config
