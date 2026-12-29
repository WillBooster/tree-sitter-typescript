import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import type { TestProject } from 'vitest/node';

declare module 'vitest' {
  interface ProvidedContext {
    parserLibDir: string;
  }
}

// script/tree-sitter fetches the CLI on its first run, which takes over 10 minutes when it falls back to building it.
// Fetching it once before the test files run in parallel keeps each of them from building it within its own timeout.
export default function setup(project: TestProject): () => void {
  const root = path.resolve(import.meta.dirname, '../..');
  // Parallel Cargo commands can race rustup's first installation of the pinned toolchain.
  execFileSync('cargo', ['--version'], { cwd: root, stdio: 'inherit' });
  execFileSync(path.join(root, 'script/tree-sitter'), ['--version'], { stdio: 'inherit' });

  // A failed generation can restore sources older than the cached build, bypassing the CLI's timestamp check.
  const parserLibDir = fs.mkdtempSync(path.join(root, '.tmp/test-parsers-'));
  project.provide('parserLibDir', parserLibDir);
  return () => fs.rmSync(parserLibDir, { recursive: true, force: true });
}
