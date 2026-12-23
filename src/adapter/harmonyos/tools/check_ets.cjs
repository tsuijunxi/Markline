#!/usr/bin/env node
// Uses the SDK's compiler fork and declarations; no stub platform types.
const fs = require('fs');
const path = require('path');

function main() {
  if (process.argv.length !== 4 || process.argv[2] !== '--sdk') {
    throw new Error('Usage: node check_ets.cjs --sdk /path/to/openharmony-sdk');
  }
  const sdk = path.resolve(process.argv[3], 'ets');
  const loader = path.join(sdk, 'build-tools/ets-loader');
  const ts = require(path.join(loader, 'node_modules/typescript'));
  const json5 = require(path.join(loader, 'node_modules/json5'));
  const root = path.resolve(__dirname, '..');
  const sourceRoot = path.join(root, 'src/main/ets');
  const sources = fs.readdirSync(sourceRoot).filter(n => n.endsWith('.ets')).map(n => path.join(sourceRoot, n));
  if (sources.length === 0) throw new Error('No adapter .ets sources found');
  const sampleRoot = path.resolve(root, '../../../sample/harmonyos');
  const samples = fs.existsSync(sampleRoot) ? fs.readdirSync(sampleRoot, {recursive: true}).filter(n => n.endsWith('.ets') && !n.split(path.sep).some(part => ['build', '.hvigor', 'oh_modules'].includes(part)) && !n.endsWith('BuildProfile.ets')).map(n => path.join(sampleRoot, n)) : [];
  const componentRoot = path.join(sdk, 'component');
  const declarations = fs.readdirSync(componentRoot).filter(n => n.endsWith('.d.ts')).map(n => path.join(componentRoot, n));
  const config = json5.parse(fs.readFileSync(path.join(loader, 'tsconfig.json'), 'utf8'));
  Object.assign(config.compilerOptions, {
    noEmit: true, baseUrl: root,
    paths: {
      'markline': [path.join(root, 'Index.ets')],
      'libmarkline.so': [path.join(root, 'types/libmarkline/Index.d.ts')],
      '@kit.*': [path.join(sdk, 'kits/@kit.*.d.ts')],
      '@ohos.*': [path.join(sdk, 'api/@ohos.*.d.ts')],
    },
  });
  const parsed = ts.parseJsonConfigFileContent({compilerOptions: config.compilerOptions, files: [...sources, ...samples, ...declarations, path.join(loader, 'declarations/global.d.ts')]}, ts.sys, loader);
  const program = ts.createProgram(parsed.fileNames, parsed.options);
  const diagnostics = [...parsed.errors, ...ts.getPreEmitDiagnostics(program)];
  const host = {getCanonicalFileName: f => f, getCurrentDirectory: () => process.cwd(), getNewLine: () => '\n'};
  if (diagnostics.length) process.stdout.write(ts.formatDiagnostics(diagnostics, host));
  if (diagnostics.some(d => d.category === ts.DiagnosticCategory.Error)) {
    process.exitCode = 1;
    return;
  }
  console.log(`SDK semantic check passed: ${sources.length} adapter .ets files; ${samples.length} sample files.`);
  console.log('Bytecode/HAR packaging, ArkTS-specific lint and target execution are separate gates.');
}

try { main(); } catch (error) { console.error(error.message); process.exitCode = 1; }
