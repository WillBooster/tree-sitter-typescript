import { Parser, type Tree } from '@willbooster/web-tree-sitter';
import ts from 'typescript-reference';
import { expect, test } from 'vitest';

import { firstNonExtraNamedChild } from '../helpers/nodeRoles.js';
import { loadCurrentWasmBuild } from './wasmBuild.js';

const Source = `async function resolve(value: Promise<number>) {
  const assertion = await value as number;
  const checked = await value satisfies number;
  const grouped = (await value) as number;
  const nested = await (value as Promise<number>);
  const combined = await value + 1;
  const call = await Promise.resolve(1) as number;
  const array = await Promise.resolve([1]) as readonly number[];
  return { assertion, checked, grouped, nested, combined, call, array };
}
const make = async () => await Promise.resolve(1) as number;
`;

for (const dialect of ['typescript', 'tsx']) {
  test(`retains ${dialect} awaited assertion operands`, async () => {
    await Parser.init();
    const parser = new Parser();
    try {
      const language = await loadCurrentWasmBuild(dialect);
      parser.setLanguage(language);
      const sources = [Source, Source.replace('as number', 'satisfies number')];
      if (dialect === 'typescript') {
        sources.push('async function f() { await <object>((x: T) => x); await <undefined>(x => x); }');
      }
      for (const source of sources) {
        const tree = parser.parse(source)!;
        try {
          checkAwaitedOperands(tree, source, dialect);
        } finally {
          tree.delete();
        }
      }
    } finally {
      parser.delete();
    }
  });
}

test('preserves TypeScript hashbangs before choosing the program goal', async () => {
  await Parser.init();
  const parser = new Parser().setLanguage(await loadCurrentWasmBuild('typescript'));
  const hashbang = '#!/usr/bin/env node';
  try {
    for (const body of ['', '\nconst value = 1;', '\nconst value = await<number>(1); export {};\n']) {
      const tree = parser.parse(hashbang + body)!;
      try {
        expect(tree.rootNode.hasError).toBe(false);
        expect(tree.rootNode.firstNamedChild?.type).toBe('hash_bang_line');
        expect(tree.rootNode.firstNamedChild?.text).toBe(hashbang);
        if (body.includes('export')) expect(tree.rootNode.descendantsOfType('await_expression')).toHaveLength(1);
      } finally {
        tree.delete();
      }
    }
  } finally {
    parser.delete();
  }
});

test.each([
  ['function await<T>(value: T): T { return value; } const value = await<number>(1);', 'call_expression'],
  ['export {}; const value = await<number>(1);', 'await_expression'],
  ['const value = await<number>(1); export {};\n', 'await_expression'],
  ['const value = await<number>(1); import "package";\r\n', 'await_expression'],
  ['const value = await<number>(1); import.meta;', 'await_expression'],
  ['export const value = await<number>(1);', 'await_expression'],
  ['export default await<number>(1);', 'await_expression'],
  ['/* export {} */ const value = await<number>(1);', 'call_expression'],
  ['namespace N { export const n = 0; } const value = await<number>(1);', 'call_expression'],
])('uses the declaration context for typed await: %s', async (source, operator) => {
  await Parser.init();
  const parser = new Parser().setLanguage(await loadCurrentWasmBuild('typescript'));
  const tree = parser.parse(source)!;
  try {
    expect(tree.rootNode.hasError).toBe(false);
    expect(tree.rootNode.descendantsOfType(['await_expression', 'call_expression']).map((node) => node.type)).toEqual([
      operator,
    ]);
  } finally {
    tree.delete();
    parser.delete();
  }
});

function checkAwaitedOperands(current: Tree, text: string, dialect: string): void {
  const reference = ts.createSourceFile(
    `await.${dialect === 'tsx' ? 'tsx' : 'ts'}`,
    text,
    ts.ScriptTarget.Latest,
    true,
    dialect === 'tsx' ? ts.ScriptKind.TSX : ts.ScriptKind.TS
  );
  const expected: [string, number, number, string, number, number][] = [];
  const visit = (node: ts.Node): void => {
    if (ts.isAsExpression(node) || ts.isSatisfiesExpression(node) || ts.isAwaitExpression(node)) {
      const kind = ts.isAsExpression(node)
        ? 'as_expression'
        : ts.isSatisfiesExpression(node)
          ? 'satisfies_expression'
          : 'await_expression';
      expected.push([
        kind,
        node.getStart(reference),
        node.getEnd(),
        node.expression.getText(reference),
        node.expression.getStart(reference),
        node.expression.getEnd(),
      ]);
    }
    ts.forEachChild(node, visit);
  };
  visit(reference);
  expect(current.rootNode.hasError).toBe(false);
  expect(
    current.rootNode
      .descendantsOfType(['as_expression', 'satisfies_expression', 'await_expression'])
      .map((operator) => {
        const operand = firstNonExtraNamedChild(operator)!;
        return [
          operator.type,
          operator.startIndex,
          operator.endIndex,
          operand.text,
          operand.startIndex,
          operand.endIndex,
        ];
      })
  ).toEqual(expected);
}
