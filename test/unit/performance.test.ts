import { Parser } from '@willbooster/web-tree-sitter';
import { describe, expect, test } from 'vitest';

import { loadCurrentWasmBuild } from './wasmBuild';

await Parser.init();

for (const grammar of ['typescript', 'tsx']) {
  const parser = new Parser();
  parser.setLanguage(await loadCurrentWasmBuild(grammar));

  describe(grammar, () => {
    // Consumers parse files being edited, so recovering from many errors must stay linear: ten times the lines take
    // about ten times as long, against a hundred times for quadratic recovery.
    // The parses take a few seconds on a busy CI runner, more than Vitest's default timeout of 5 s.
    test('recovers from an error on each line in linear time', { timeout: 60_000 }, () => {
      expect(timeRatio(parser, '$ a\n'.repeat(2000), '$ a\n'.repeat(20_000), true)).toBeLessThan(18);
    });

    // Quadratic parsing takes minutes.
    test('parses nested generic arrow functions in linear time', { timeout: 600_000 }, () => {
      expect(timeRatio(parser, nestedArrowFunctions(50), nestedArrowFunctions(500), false)).toBeLessThan(3);
    });
  });
}

// Both depths yield 5,000 functions, enough for the parse to exceed the resolution of the CPU clock on Linux.
function nestedArrowFunctions(depth: number): string {
  return `${'<T,>(a: T) => '.repeat(depth)}b;\n`.repeat(5000 / depth);
}

/**
 * The parses are timed in the CPU time of the thread that runs them: wall-clock time is inflated unevenly by the test
 * files running alongside, and the process's CPU time also counts the engine's background threads, which compile the
 * Wasm build and collect garbage during the parses. The sources are measured after warm-up parses and in alternation,
 * each keeping its fastest run, which gives 10.0 to 10.2 locally for ten times the source in linear time; a limit of 18
 * leaves a margin over that and fails for growth faster than about n^1.25.
 */
function timeRatio(parser: Parser, small: string, large: string, hasError: boolean): number {
  parseCpuTime(parser, large, hasError);
  parseCpuTime(parser, large, hasError);
  let smallFastest = Infinity;
  let largeFastest = Infinity;
  for (let run = 0; run < 5; run++) {
    smallFastest = Math.min(smallFastest, parseCpuTime(parser, small, hasError));
    largeFastest = Math.min(largeFastest, parseCpuTime(parser, large, hasError));
  }
  return largeFastest / smallFastest;
}

function parseCpuTime(parser: Parser, source: string, expectsError: boolean): number {
  const start = process.threadCpuUsage();
  const tree = parser.parse(source);
  const { user, system } = process.threadCpuUsage(start);
  if (!tree) throw new Error('The parser returned no tree');
  const { hasError } = tree.rootNode;
  tree.delete();
  expect(hasError).toBe(expectsError);
  return user + system;
}
