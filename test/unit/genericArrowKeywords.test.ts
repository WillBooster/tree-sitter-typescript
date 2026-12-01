import { Parser } from '@willbooster/web-tree-sitter';
import { expect, test } from 'vitest';

import { loadCurrentWasmBuild } from './wasmBuild.js';

await Parser.init();

test('recognizes keyword-named type parameters before a generic arrow body', async () => {
  const parser = new Parser().setLanguage(await loadCurrentWasmBuild('typescript'));
  const tree = parser.parse(`const a = <object> () => value;
const b = <undefined> (value: T) => value;
const c = <unique extends T, infer, keyof = T> (value: T) => value;
const d = <object>((value: T) => value);
const e = <readonly Box<T>[]>value;
const f = <readonly>() => value;
const g = <readonly, T>(value: T) => value;
const h = <readonly = T>() => value;
`)!;
  try {
    expect(tree.rootNode.hasError, tree.rootNode.toString()).toBe(false);
    const declarations = tree.rootNode.descendantsOfType('variable_declarator');
    expect(declarations.map((declaration) => declaration.childForFieldName('value')?.type)).toEqual([
      'arrow_function',
      'arrow_function',
      'arrow_function',
      'type_assertion',
      'type_assertion',
      'arrow_function',
      'arrow_function',
      'arrow_function',
    ]);
    expect(
      tree.rootNode.descendantsOfType('type_parameter').map((node) => node.childForFieldName('name')?.text)
    ).toEqual(['object', 'undefined', 'unique', 'infer', 'keyof', 'readonly', 'readonly', 'T', 'readonly']);
  } finally {
    tree.delete();
    parser.delete();
  }
});
