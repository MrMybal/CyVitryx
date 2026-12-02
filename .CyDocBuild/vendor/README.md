# Pinned CyDoc toolchain

`cydoc-0.2.0-toolchain.tgz` contains the official CyDoc generator and reader from tag `v0.2.0`, commit `dd4e7dd2e0372871ae4540d6fb4d4508b0be5924`. Start with the upstream package:

```sh
git clone --branch v0.2.0 --depth 1 https://github.com/MrMybal/CyDoc.git
cd CyDoc
npm ci
npm run build
npm pack --ignore-scripts
```

For this generation-only package, omit `ai/showcase/example/` and `tools/create-example-docs.py`. These are unused showcase samples and a checkout-specific maintenance helper. Every retained package entry, including all generator tools, compiled JavaScript, declarations and the MIT license, is unchanged from the upstream package. No source parsing or reader code is patched.

This is a locally built package, not the npm registry package with the same name. The consuming workspace records its integrity in `package-lock.json`; use this committed archive for reproducible installs. Package tool versions can produce different archive hashes from equivalent sources.

Archive SHA-256: `2c08ef4d067158a8550e9ed6944b81446592e34f080932bb69e13de504961a5b`.
