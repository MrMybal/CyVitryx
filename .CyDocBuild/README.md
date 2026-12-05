# CyVitryx documentation toolchain

The public library manual is generated with **CyDoc 0.2.0**, independently of the CyVitryx **0.2.0** library version. Its English and French inputs are in `manual/en` and `manual/fr`. Edit those inputs and regenerate; do not edit the generated `Documentation/DocData` files.

From this directory, with Node.js 22 or later:

```sh
npm ci
npm run build
npm run check
```

Both commands write `../Documentation`. Open `../Documentation/Documentation.html` directly in a browser. Distribute that file, `DocAI.md` and the complete `DocData` directory together. Reading does not require Node.js or a server.

The archive under `vendor/` pins the official CyDoc source tag; it is not the unrelated npm registry package. `package-lock.json` records its integrity and dependencies. The build rejects other CyDoc versions, copies full legal notices from this repository and copies the source sidecar `DocAI.md` after generation. No optional media reader is enabled for this text and diagram manual.

Keep temporary previews and verification captures under ignored `internal/`; build caches and `node_modules/` are also ignored. They are not documentation content or distribution files.
