---
id: documents
title: Documents, templates and host editing
description: Save an interface, load it into a widget tree and expose editor operations.
section: Development
order: 60
revision: 2
previous: materials-animation
next: input-world
---

## Save and load an interface {#codecs}

`UiDocument` stores a schema version, name, theme and a declarative tree of `UiDocNode` values. Nodes describe layout, inline style, material defaults, content, identifiers and children. `JsonUiDocCodec` encodes deterministic `.cyui` JSON; `BinaryUiDocCodec` provides a compact format with a magic header, schema version and XXH64 integrity check. The current schema is `kUiDocSchemaVersion` = 2, which adds each node's transform and line height; version 1 files still load (identity transform), and newer versions are rejected. XXH64 detects corruption, not tampering: both decoders treat input as untrusted, cap nesting at `kUiDocMaxDepth` (128) and validate every count before allocating. Floats are written locale-independently in shortest round-trip form; NaN and infinities are written as the strings `"NaN"`, `"Infinity"` and `"-Infinity"`.

Capture a live tree and encode it with the JSON codec:

```cpp
auto document = cyvitryx::captureDocument(
    ui.tree(), ui.tree().root(), &ui.materials(), "Hud");
cyvitryx::JsonUiDocCodec codec;
auto encoded = codec.encodeToString(document);
```

Check the returned `Result` before accessing its value. To load data, decode into a `UiDocument`, check the returned `Status`, then call `instantiateDocument` with the destination tree, intended parent and material library. File I/O, asset lookup and application-specific error presentation belong to the host. A binary integrity hash detects corruption; it is not an authenticity signature.

## Reuse a template {#templates}

`UiTemplateRegistry` stores reusable interface templates. Slots and overrides let a host populate a common structure with different content. Use stable `idKey` values where data bindings, editor selection or animation targets must survive document reloads. Resolve new runtime handles after replacing a subtree; destroyed handles must not be reused.

## Embed editing tools {#editor}

`EditorApi` exposes inspection, property editing, hit testing, layout gizmos and document reload operations. Build the host's selection and property panels around these interfaces. Keep the model, undo policy, file dialogs and persistence in the host application.

The API supplies editing operations rather than a standalone visual editor. A custom `IUiDocCodec` can integrate another asset pipeline, including an independently supplied CyKive integration; the interface does not add a CyKive dependency to Core.

See [public interfaces](doc:api#interfaces) and [widget identity](doc:widgets#tree).
