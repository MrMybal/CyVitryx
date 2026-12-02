import { readFile, mkdir, copyFile, readdir } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { resolve, join } from 'node:path';
import { execFileSync } from 'node:child_process';

const workspace = fileURLToPath(new URL('../', import.meta.url));
const root = resolve(workspace, '..');
const cydoc = join(workspace, 'node_modules', 'cydoc');
const version = JSON.parse(await readFile(join(cydoc, 'package.json'), 'utf8')).version;
if (version !== '0.2.0') throw new Error(`CyDoc 0.2.0 required; found ${version}`);
const mode = process.argv[2] || 'build';
if (!['build', 'check'].includes(mode)) throw new Error('Expected build or check');
const licenses = join(workspace, 'assets', 'licenses');
await mkdir(licenses, { recursive: true });
await copyFile(join(root, 'LICENSE'), join(licenses, 'CyVitryx.LICENSE.txt'));
await copyFile(join(cydoc, 'LICENSE'), join(licenses, 'CyDoc.LICENSE.txt'));
for (const name of await readdir(join(root, 'third_party', 'licenses'))) {
  await copyFile(join(root, 'third_party', 'licenses', name), join(licenses, name));
}
execFileSync(process.execPath, [join(cydoc, 'tools', 'cli.mjs'), mode, join(workspace, 'cydoc.config.json')], {
  cwd: workspace, stdio: 'inherit'
});
await copyFile(join(workspace, 'DocAI.md'), join(root, 'Documentation', 'DocAI.md'));
