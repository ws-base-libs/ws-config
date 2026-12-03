# ws-config

> [!WARNING]
> **Archived / Superseded** — This repository has been superseded by [`ws-config-cpp23`](https://github.com/ws-base-libs/ws-config-cpp23) (`v0.2.0+`).
>
> All features from `ws-config` (`v0.1.0`) — including exception-free `load_json`, recursive `deep_merge`, and declarative JSON-Schema validation with dotted field-path errors — have been amalgamated into [`ws-config-cpp23`](https://github.com/ws-base-libs/ws-config-cpp23) alongside three-tier config merging, Tier-3 whitelist enforcement, and field-level hot-reload diffing. This repository is being archived and retained for historical and pinned-consumer compatibility only.

**JSON config loading, schema validation, and tree merging for C++23.** Three
things, and it stops there.

Header + static library. Dependencies: [nlohmann/json](https://github.com/nlohmann/json)
and [`ws-error`](https://github.com/ws-base-libs/ws-error). Nothing else.

---

## What this is *not*

This library deliberately does **not** know about config tiers, user-override
whitelists, hot reload, or file watching. Those are policy, and policy belongs to
the config *system* that composes this lib. A base library that starts making
product decisions stops being reusable.

## Usage

```cpp
#include <ws/config/config.h>
using ws::core::config::Json;

// 1. Load. Failures are values, never exceptions.
auto doc = ws::core::config::load_json("config/systems/model.json");
if (!doc) { log(doc.error().code, *doc.error().message, *doc.error().source); }

// 2. Validate, with defaults filled in.
auto schema = ws::core::config::load_json("config/systems/model.schema.json");
if (auto r = ws::core::config::validate_schema(*doc, *schema); !r) {
    // r.error().source is the FIELD PATH, e.g. "nested.depth"
    log(r.error().code, *r.error().message, *r.error().source);
}

// 3. Merge layers, strongest last.
Json effective = ws::core::config::deep_merge(deep_merge(code_default, dev_config),
                                              user_config);
```

## API

```cpp
namespace ws::core::config {

enum class ConfigLibErrorCode {
    FileNotFound, ParseFailed, SchemaInvalid,
    TypeMismatch, MissingRequired, EnumViolation, UnknownField,
};
using ConfigLibError = ws::Error<ConfigLibErrorCode>;
using Json = nlohmann::json;

[[nodiscard]] auto load_json(std::filesystem::path const&)
    -> std::expected<Json, ConfigLibError>;

[[nodiscard]] auto validate_schema(Json& doc, Json const& schema)
    -> std::expected<void, ConfigLibError>;

[[nodiscard]] auto deep_merge(Json const& base, Json const& over) -> Json;

}
```

`validate_schema` takes `doc` **by reference** because it applies defaults in
place — the caller reads the effective value from the same object it validated,
with no second step to forget.

## Schema shape

JSON-Schema vocabulary, deliberately the subset a config schema needs:

```json
{
  "type": "object",
  "required": ["model_path"],
  "additionalProperties": false,
  "properties": {
    "model_path": { "type": "string", "default": "/srv/ai/models" },
    "port":       { "type": "integer", "enum": [8080, 9090], "default": 8080 },
    "nested":     { "type": "object",
                    "properties": { "depth": { "type": "integer", "default": 3 } } }
  }
}
```

Supported: `type`, `required`, `properties`, `default`, `enum`, and
`additionalProperties` (as `false`, or as a schema applied to extra values).

**Errors carry a field path.** `source` holds the dotted path (`nested.depth`),
`message` says what is wrong with it. A config error without a field name is a
scavenger hunt.

**Defaults reach nested fields.** A declared default is applied even when its
parent object is absent — the parent is created to hold it, because otherwise
`nested.depth`'s default would be unreachable exactly when it was needed.
Validation does not otherwise invent structure: only ancestors on the path to a
declared default appear.

## Build & test

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

Tests build only when this is the top-level project.

## Layout

```
include/ws/config/config.h   the public header — THIS PATH IS PERMANENT
src/config.cpp               implementation
src/details/                 internal headers
tests/test_config.cpp        standalone suite
```

## Extension points

- **More schema keywords** (`pattern`, `minimum`, `oneOf`) — propose upstream;
  they belong in the validator, not in a wrapper.
- **A different JSON library** — the seam is the `Json` alias. Changing it is a
  versioned change, not a fork.
- **Policy (tiers, whitelists, watching)** — belongs in the system that composes
  this lib. Resist putting it here.

## Licence

To be added by the owning organisation.
