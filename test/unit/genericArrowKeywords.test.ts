import { Parser } from '@willbooster/web-tree-sitter';
import { expect, test } from 'vitest';

import { loadCurrentWasmBuild } from './wasmBuild.js';

await Parser.init();

test('recognizes keyword-named type parameters before a generic arrow body', async () => {
  const parser = new Parser().setLanguage(await loadCurrentWasmBuild('typescript'));
  const tree = parser.parse(`const a = <object> () => value;
const b = <undefined> (value: T) => value;
const c = <unique extends T, infer, keyof = T> (value: T) => value;
const d = <readonly /* line
break */ extends T> (value: T) => value;
const e = <readonly /* line
break */ = T> (value: T) => value;
const f = <object>((value: T) => value);
const g = <readonly T[]>value;
`)!;
  try {
    expect(tree.rootNode.hasError, tree.rootNode.toString()).toBe(false);
    const declarations = tree.rootNode.descendantsOfType('variable_declarator');
    expect(declarations.map((declaration) => declaration.childForFieldName('value')?.type)).toEqual([
      'arrow_function',
      'arrow_function',
      'arrow_function',
      'arrow_function',
      'arrow_function',
      'type_assertion',
      'type_assertion',
    ]);
    expect(
      tree.rootNode.descendantsOfType('type_parameter').map((node) => node.childForFieldName('name')?.text)
    ).toEqual(['object', 'undefined', 'unique', 'infer', 'keyof', 'readonly', 'readonly']);
    const missingBreak = parser.parse('const f = <readonly extends T> (value: T) => value;')!;
    try {
      expect(missingBreak.rootNode.hasError, missingBreak.rootNode.toString()).toBe(true);
    } finally {
      missingBreak.delete();
    }
  } finally {
    tree.delete();
    parser.delete();
  }
});
