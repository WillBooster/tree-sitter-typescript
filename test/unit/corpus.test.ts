import { inject } from 'vitest';

import { testCommand } from './run.js';

testCommand(
  'parses the corpus in test/corpus as expected',
  ['script/tree-sitter', 'test'],
  300_000,
  inject('parserLibDir')
);
