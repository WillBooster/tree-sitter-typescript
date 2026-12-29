import { inject } from 'vitest';

import { testCommand } from './run.js';

// Clones real-world TypeScript and TSX files into examples/ on the first run, which takes a few minutes.
testCommand(
  'fails to parse exactly the real-world TypeScript and TSX files in script/known-failures.txt',
  ['script/parse-examples', '--check', inject('parserLibDir')],
  1_800_000
);
