// oxlint-disable unicorn/prefer-module -- This package is CommonJS, so tree-sitter loads the grammar as CommonJS.
const JavaScript = require('../javascript/grammar');

// Contextual keywords that may also name a variable, so where both readings are valid the keyword is aliased back to an
// identifier.
const CONTEXTUAL_KEYWORDS = [
  'abstract',
  'accessor',
  'any',
  'async',
  'bigint',
  'boolean',
  'declare',
  'get',
  'global',
  'module',
  'namespace',
  'never',
  'number',
  'object',
  'override',
  'private',
  'protected',
  'public',
  'readonly',
  'set',
  'static',
  'string',
  'symbol',
  'type',
  'unique',
  'unknown',
  'using',
];

const MEMBER_NAME_KEYWORDS = JavaScript.grammar.reserved.global
  .map(({ value }) => value)
  .filter((word) => !['this', 'super', 'true', 'false', 'null'].includes(word));

const PREDEFINED_TYPE_NAMES = ['any', 'bigint', 'boolean', 'never', 'number', 'object', 'string', 'symbol', 'unknown'];

// Keywords that may start a type other than a predefined type name, each lexed as its own token in a tuple.
const TYPE_START_KEYWORDS = [
  'abstract',
  'asserts',
  'import',
  'infer',
  'keyof',
  'new',
  'readonly',
  'typeof',
  'unique',
  'void',
];

const MEMBER_MODIFIERS = ['static', 'readonly', 'abstract', 'declare', 'accessor', 'async', 'get', 'set', '*'];

// code-gauge-allow functionCognitiveComplexity -- The grammar's rule table is one object literal whose rules tree-sitter calls by name; splitting it would only scatter the rules.
module.exports = function defineGrammar(dialect) {
  const tsx = dialect === 'tsx';

  // An arrow function is no operand. Otherwise an assertion of an arrow function is a second reading of each generic
  // arrow function in `<T>(a) => <T>(b) => c`, and the parse time is quadratic in the nesting depth. The tsx dialect has
  // no assertions and builds a smaller Wasm when it accepts any expression as an operand.
  const unaryOperand = ($) => (tsx ? $.expression : $._unary_operand);
  const binaryOperand = ($) => (tsx ? $.expression : $._binary_operand);

  return grammar(JavaScript, {
    name: dialect,

    externals: ($) => [
      $._automatic_semicolon,
      $._template_chars,
      $._ternary_qmark,
      // Never emitted: its validity tells the scanner that an expression may continue.
      '||',
      $.jsx_text,
      // Never emitted: its validity tells the scanner that an arrow function's block body has just ended.
      $._arrow_block_end,
      // The first `<` of `<<` that opens type arguments with a generic function type, which the lexer would otherwise
      // read as the shift operator: `new Token<<T>() => T>()`.
      $._adjacent_type_angle,
      // Never emitted: its validity tells the scanner that a type may continue.
      $._type_continues,
    ],

    // The scanner emits it only if the raw text after `<<`, comments included, looks like a generic function type, so a
    // merged state misreads a shift only before such text. A state that merges the validity of `_type_continues` skips the
    // semicolon only before a `}` that `:` or `?` directly follows.
    mergeableExternals: ($) => [$._adjacent_type_angle, $._type_continues],

    extras: ($) => [$.comment, /[\s\p{Zs}\uFEFF\u2028\u2029\u2060\u200B]/u],

    reserved: {
      global: () => JavaScript.grammar.reserved.global,
      properties: () => [],
    },

    supertypes: ($) => [
      $.statement,
      $.declaration,
      $.expression,
      $.primary_expression,
      $.pattern,
      $.type,
      $.primary_type,
    ],

    inline: ($) => [
      $._statement,
      $._expressions,
      $._semicolon,
      $._identifier,
      $._expression_name,
      $._reserved_identifier,
      $._jsx_attribute,
      $._jsx_element_name,
      $._jsx_child,
      $._jsx_element,
      $._jsx_attribute_name,
      $._jsx_attribute_value,
      $._jsx_identifier,
      $._lhs_expression,
      $._type_identifier,
      $._jsx_start_opening_element,
    ],

    precedences: ($) => [
      [
        'member',
        'template_call',
        'call',
        $.update_expression,
        'unary_void',
        'binary_exp',
        'binary_times',
        'binary_plus',
        'binary_shift',
        'binary_relation',
        'binary_equality',
        'bitwise_and',
        'bitwise_xor',
        'bitwise_or',
        'logical_and',
        'logical_or',
        'ternary',
        $.sequence_expression,
        $.arrow_function,
      ],
      ['assign', $.primary_expression],
      ['member', 'template_call', 'new', 'call', $.expression, ...(tsx ? [] : [$._binary_operand, $._unary_operand])],
      ['declaration', 'literal', $.function_signature],
      [$.primary_expression, $.statement_block, 'object'],
      [$.meta_property, $.import],
      [$.import_statement, $.import],
      ['new', 'generic_call'],
      [
        'postfix_type',
        'type_operator',
        $.intersection_type,
        $.union_type,
        $.conditional_type,
        $.function_type,
        'binary_relation',
        $.type_predicate,
      ],
      [$.mapped_type_clause, $.primary_expression],
      [$.accessibility_modifier, $.primary_expression],
      [$.predefined_type, $.unary_expression],
      [$.readonly_type, $.pattern],
      [$.readonly_type, $.primary_expression],
      [$.nested_type_identifier, $.generic_type, $.primary_type, $.lookup_type, $.type],
      [$.override_modifier, $.primary_expression],
      [$.decorator_call_expression, $.decorator],
      [$.literal_type, $.pattern],
    ],

    conflicts: ($) => [
      [$.primary_expression, $._property_name],
      [$.primary_expression, $.arrow_function],
      [$.primary_expression, $.arrow_function, $._property_name],
      [$.primary_expression, $._object_method],
      [$.primary_expression, $.rest_pattern],
      [$.primary_expression, $.pattern],
      [$.primary_expression, $._for_header],
      [$.variable_declarator, $._for_header],
      [$.array, $.array_pattern],
      [$.primary_expression, $.object, $.object_pattern],
      [$.object, $.object_pattern],
      [$.assignment_expression, $.pattern],
      [$.assignment_expression, $.object_assignment_pattern],
      [$.labeled_statement, $._property_name],
      [$.computed_property_name, $.array],
      [$.class_static_block, $._property_name],

      [$.class],
      [$.class, $._parameter_name],
      [$.nested_identifier, $.nested_type_identifier, $.primary_expression],

      [$._call_signature, $.function_type],

      [$.primary_expression, $._parameter_name],
      [$.primary_expression, $._parameter_name, $.primary_type],
      [$.primary_expression, $.literal_type],
      [$.primary_expression, $.literal_type, $.rest_pattern],
      [$.primary_expression, $.predefined_type, $.rest_pattern],
      [$.primary_expression, $.primary_type],
      [$.primary_expression, $.generic_type],
      [$.primary_expression, $.predefined_type],
      [$.primary_expression, $.predefined_type, $.pattern],
      [$.predefined_type, $.pattern],
      [$.primary_expression, $.pattern, $.primary_type],
      [$._parameter_name, $.primary_type],
      [$.pattern, $.primary_type],

      [$.rest_pattern, $.primary_type, $.primary_expression],

      [$.object, $.object_type],
      [$.object, $.object_pattern, $.object_type],
      [$.object, $.object_pattern, $._property_name],
      [$.object_pattern, $.object_type],

      [$.array, $.tuple_type],
      [$.array, $.array_pattern, $.tuple_type],
      [$.array_pattern, $.tuple_type],

      [$.primary_expression, $.type_query],
      [$.primary_expression, $._type_query_member],
      [$.primary_expression, $.import_type],
      [$.primary_type, $._tuple_label],
      [$._tuple_label, $.predefined_type],
      [$._tuple_label, $.literal_type],

      [$.template_literal_type, $.template_string],
      ...(tsx
        ? [
            [$.jsx_opening_element, $.type_parameter],
            [$.jsx_namespace_name, $.primary_type],
            [$._tuple_label, $.readonly_type],
            [$._tuple_label, $.index_type_query],
            [$.expression, $.call_expression],
            [$.expression, $.call_expression, $.instantiation_expression],
          ]
        : [
            [$.primary_type, $.type_parameter],
            [$._unary_operand, $.call_expression],
            [$._binary_operand, $.call_expression],
            [$._binary_operand, $.call_expression, $.instantiation_expression],
          ]),
    ],

    rules: {
      program: ($) => seq(optional($.hash_bang_line), repeat($.statement)),

      statement: ($) =>
        choice(
          $.export_statement,
          $.debugger_statement,
          $.expression_statement,
          $.declaration,
          // A module augmentation inside `declare module` may omit `declare`.
          alias($._global_augmentation, $.ambient_declaration),
          $.statement_block,
          $.if_statement,
          $.switch_statement,
          $.for_statement,
          $.for_in_statement,
          $.while_statement,
          $.do_statement,
          $.try_statement,
          $.with_statement,
          $.break_statement,
          $.continue_statement,
          $.return_statement,
          $.throw_statement,
          $.empty_statement,
          $.labeled_statement
        ),

      _statement: ($) => $.statement,

      // Modules

      export_statement: ($) =>
        choice(
          seq(
            'export',
            optional('type'),
            choice(
              seq(choice('*', $.namespace_export, $.export_clause), $._from_clause, optional($.import_attribute)),
              $.export_clause
            ),
            $._semicolon
          ),
          seq(
            repeat(field('decorator', $.decorator)),
            'export',
            choice(
              field('declaration', $.declaration),
              seq(
                'default',
                choice(
                  field('declaration', $.declaration),
                  seq(field('value', $._anonymous_function), optional($._automatic_semicolon)),
                  seq(field('value', $.expression), $._semicolon)
                )
              )
            )
          ),
          seq('export', '=', $.expression, $._semicolon),
          seq('export', 'as', 'namespace', $.identifier, $._semicolon)
        ),

      // Outranks the reading as an operand, which the token after the body could continue.
      _anonymous_function: ($) => prec(1, choice($.function_expression, $.generator_function)),

      export_specifier: ($) =>
        seq(
          optional('type'),
          field('name', $._module_export_name),
          optional(seq('as', field('alias', $._module_export_name)))
        ),

      _module_export_name: ($) => choice(reserved('properties', $.identifier), alias('type', $.identifier), $.string),

      import_statement: ($) =>
        seq(
          'import',
          // Flow, which the tsx grammar also parses, imports types with `import typeof`.
          optional(tsx ? choice('type', 'typeof') : 'type'),
          choice(seq($.import_clause, $._from_clause), $.import_require_clause, field('source', $.string)),
          optional($.import_attribute),
          $._semicolon
        ),

      import_clause: ($) =>
        choice(
          $.namespace_import,
          $.named_imports,
          seq(
            choice($.identifier, alias('type', $.identifier)),
            optional(seq(',', choice($.namespace_import, $.named_imports)))
          )
        ),

      import_specifier: ($) =>
        seq(
          optional('type'),
          choice(
            field('name', choice($.identifier, alias('type', $.identifier))),
            seq(field('name', $._module_export_name), 'as', field('alias', $.identifier))
          )
        ),

      import_attribute: ($) => seq(choice('with', 'assert'), $.object),

      _import_equals_name: ($) => choice($.identifier, alias('type', $.identifier)),

      import_require_clause: ($) => seq($._import_equals_name, '=', 'require', '(', field('source', $.string), ')'),

      import_alias: ($) =>
        seq(
          'import',
          optional('type'),
          $._import_equals_name,
          '=',
          choice($.identifier, $.nested_identifier),
          $._semicolon
        ),

      // Declarations

      declaration: ($) =>
        choice(
          $.function_declaration,
          $.generator_function_declaration,
          $.class_declaration,
          $.lexical_declaration,
          $.variable_declaration,
          $.using_declaration,
          $.function_signature,
          $.abstract_class_declaration,
          $.module,
          prec('declaration', $.internal_module),
          $.type_alias_declaration,
          $.enum_declaration,
          $.interface_declaration,
          $.import_alias,
          $.import_statement,
          $.ambient_declaration
        ),

      lexical_declaration: ($) =>
        seq(field('kind', choice('let', 'const')), commaSep1($.variable_declarator), $._semicolon),

      using_declaration: ($) =>
        seq(
          field('kind', choice('using', seq('await', 'using'))),
          commaSep1(alias($._using_declarator, $.variable_declarator)),
          $._semicolon
        ),

      _using_declarator: ($) =>
        seq(field('name', $.identifier), field('type', optional($.type_annotation)), $._initializer),

      variable_declarator: ($) =>
        choice(
          seq(
            field('name', choice($.identifier, $._destructuring_pattern)),
            field('type', optional($.type_annotation)),
            optional($._initializer)
          ),
          prec('declaration', seq(field('name', $.identifier), '!', field('type', $.type_annotation)))
        ),

      function_declaration: ($) =>
        prec.right(
          'declaration',
          seq(
            optional('async'),
            'function',
            field('name', $.identifier),
            $._call_signature,
            optional($._automatic_semicolon),
            field('body', $.statement_block),
            optional($._automatic_semicolon)
          )
        ),

      generator_function_declaration: ($) =>
        prec.right(
          'declaration',
          seq(
            optional('async'),
            'function',
            '*',
            field('name', $.identifier),
            $._call_signature,
            field('body', $.statement_block),
            optional($._automatic_semicolon)
          )
        ),

      function_signature: ($) =>
        seq(
          optional('async'),
          'function',
          // `export default function (x: T): R;` declares an anonymous overload.
          field('name', optional($.identifier)),
          $._call_signature,
          $._semicolon
        ),

      class_declaration: ($) =>
        prec.right(
          'declaration',
          seq(repeat(field('decorator', $.decorator)), $._class_tail, optional($._automatic_semicolon))
        ),

      abstract_class_declaration: ($) =>
        prec('declaration', seq(repeat(field('decorator', $.decorator)), 'abstract', $._class_tail)),

      module: ($) => seq('module', $._module),

      internal_module: ($) => seq('namespace', $._module),

      _module: ($) =>
        prec.right(
          seq(
            field('name', choice($.string, $.identifier, $.nested_identifier)),
            field('body', optional($.statement_block))
          )
        ),

      ambient_declaration: ($) =>
        seq(
          'declare',
          choice(
            $.declaration,
            $._global_augmentation,
            // A Flow library definition types a CommonJS module's exports.
            ...(tsx ? [seq('module', '.', alias($.identifier, $.property_identifier), ':', $.type, $._semicolon)] : [])
          )
        ),

      _global_augmentation: ($) => seq('global', $.statement_block),

      type_alias_declaration: ($) =>
        seq(
          'type',
          field('name', $._type_identifier),
          field('type_parameters', optional($.type_parameters)),
          '=',
          field('value', $.type),
          $._semicolon
        ),

      enum_declaration: ($) => seq(optional('const'), 'enum', field('name', $.identifier), field('body', $.enum_body)),

      enum_body: ($) => seq('{', trailingCommaSep(choice(field('name', $._property_name), $.enum_assignment)), '}'),

      enum_assignment: ($) => seq(field('name', $._property_name), $._initializer),

      interface_declaration: ($) =>
        seq(
          'interface',
          field('name', $._type_identifier),
          field('type_parameters', optional($.type_parameters)),
          optional($.extends_type_clause),
          field('body', alias($.object_type, $.interface_body))
        ),

      extends_type_clause: ($) =>
        seq('extends', commaSep1(field('type', choice($._type_identifier, $.nested_type_identifier, $.generic_type)))),

      // Statements

      // The automatic semicolon after a block keeps a `{}` statement from reading as an object.
      statement_block: ($) =>
        prec.dynamic(2, prec.right(seq('{', repeat($.statement), '}', optional($._automatic_semicolon)))),

      // An arrow function's body starting with `{` is a block, never an object.
      _arrow_block: ($) => seq(alias(token(prec(1, '{')), '{'), repeat($.statement), '}'),

      else_clause: ($) => seq('else', $.statement),

      if_statement: ($) =>
        prec.right(
          seq(
            'if',
            field('condition', $.parenthesized_expression),
            field('consequence', $.statement),
            optional(field('alternative', $.else_clause))
          )
        ),

      for_statement: ($) =>
        seq(
          'for',
          '(',
          choice(
            field('initializer', choice($.lexical_declaration, $.variable_declaration, $.using_declaration)),
            seq(field('initializer', $._expressions), ';'),
            field('initializer', $.empty_statement)
          ),
          field('condition', choice(seq($._expressions, ';'), $.empty_statement)),
          field('increment', optional($._expressions)),
          ')',
          field('body', $.statement)
        ),

      for_in_statement: ($) => seq('for', optional('await'), $._for_header, field('body', $.statement)),

      _for_header: ($) =>
        seq(
          '(',
          choice(
            field('left', $._lhs_expression),
            seq(
              field('kind', choice('var', 'let', 'const', 'using', seq('await', 'using'))),
              field('left', choice($.identifier, $._destructuring_pattern)),
              optional($._automatic_semicolon)
            )
          ),
          field('operator', choice('in', 'of')),
          field('right', $._expressions),
          ')'
        ),

      while_statement: ($) => seq('while', field('condition', $.parenthesized_expression), field('body', $.statement)),

      do_statement: ($) =>
        prec.right(
          seq(
            'do',
            field('body', $.statement),
            'while',
            field('condition', $.parenthesized_expression),
            optional($._semicolon)
          )
        ),

      try_statement: ($) =>
        seq(
          'try',
          field('body', $.statement_block),
          optional(field('handler', $.catch_clause)),
          optional(field('finalizer', $.finally_clause))
        ),

      with_statement: ($) => seq('with', field('object', $.parenthesized_expression), field('body', $.statement)),

      break_statement: ($) =>
        seq('break', field('label', optional(alias($.identifier, $.statement_identifier))), $._semicolon),

      continue_statement: ($) =>
        seq('continue', field('label', optional(alias($.identifier, $.statement_identifier))), $._semicolon),

      debugger_statement: ($) => seq('debugger', $._semicolon),

      return_statement: ($) => seq('return', optional($._expressions), $._semicolon),

      labeled_statement: ($) =>
        prec.dynamic(
          -1,
          seq(
            field('label', alias(choice($.identifier, $.undefined, $._reserved_identifier), $.statement_identifier)),
            ':',
            field('body', $.statement)
          )
        ),

      catch_clause: ($) =>
        seq(
          'catch',
          optional(
            seq(
              '(',
              field('parameter', choice($.identifier, $._destructuring_pattern)),
              optional(field('type', $.type_annotation)),
              ')'
            )
          ),
          field('body', $.statement_block)
        ),

      // Expressions

      // `(x: T)` is a Flow type cast, which TypeScript rejects, but accepting it in the typescript dialect too builds a
      // smaller Wasm than `seq('(', $._expressions, ')')`.
      parenthesized_expression: ($) =>
        seq('(', choice(seq($.expression, field('type', optional($.type_annotation))), $.sequence_expression), ')'),

      expression: ($) =>
        choice(
          $.as_expression,
          $.satisfies_expression,
          $.instantiation_expression,
          ...(tsx ? [$._jsx_element] : [$.type_assertion]),
          $.primary_expression,
          $.assignment_expression,
          $.augmented_assignment_expression,
          $.await_expression,
          $.unary_expression,
          $.binary_expression,
          $.ternary_expression,
          $.update_expression,
          $.new_expression,
          $.yield_expression,
          // An arrow function cannot be called or accessed without parentheses.
          $.arrow_function
        ),

      _unary_operand: ($) =>
        choice(
          $.primary_expression,
          $.new_expression,
          $.await_expression,
          $.unary_expression,
          $.update_expression,
          $.type_assertion
        ),

      _binary_operand: ($) =>
        choice(
          $.primary_expression,
          $.new_expression,
          $.await_expression,
          $.unary_expression,
          $.update_expression,
          $.type_assertion,
          $.binary_expression,
          $.as_expression,
          $.satisfies_expression,
          $.instantiation_expression
        ),

      primary_expression: ($) =>
        choice(
          $.subscript_expression,
          $.member_expression,
          $.parenthesized_expression,
          $._expression_name,
          $.this,
          $.super,
          $.number,
          $.string,
          $.template_string,
          $.regex,
          $.true,
          $.false,
          $.null,
          $.object,
          $.array,
          $.function_expression,
          $.generator_function,
          $.class,
          $.meta_property,
          $.call_expression,
          $.non_null_expression
        ),

      yield_expression: ($) => prec.right(seq('yield', choice(seq('*', $.expression), optional($.expression)))),

      object: ($) =>
        prec(
          'object',
          seq(
            '{',
            trailingCommaSep(
              choice(
                $.pair,
                $.spread_element,
                alias($._object_method, $.method_definition),
                alias(choice($.identifier, $._reserved_identifier), $.shorthand_property_identifier)
              )
            ),
            '}'
          )
        ),

      object_pattern: ($) =>
        prec(
          'object',
          seq(
            '{',
            trailingCommaSep(
              choice(
                $.pair_pattern,
                $.rest_pattern,
                $.object_assignment_pattern,
                alias(choice($.identifier, $._reserved_identifier), $.shorthand_property_identifier_pattern)
              )
            ),
            '}'
          )
        ),

      assignment_pattern: ($) => seq(field('left', $.pattern), '=', field('right', $.expression)),

      object_assignment_pattern: ($) =>
        seq(
          field(
            'left',
            choice(
              alias(choice($._reserved_identifier, $.identifier), $.shorthand_property_identifier_pattern),
              $._destructuring_pattern
            )
          ),
          '=',
          field('right', $.expression)
        ),

      array_pattern: ($) => seq('[', commaSep(optional(choice($.pattern, $.assignment_pattern))), ']'),

      _jsx_start_opening_element: ($) =>
        seq(
          '<',
          optional(
            seq(
              choice(
                field('name', choice($._jsx_identifier, $.jsx_namespace_name)),
                seq(
                  field('name', choice($.identifier, alias($.nested_identifier, $.member_expression))),
                  field('type_arguments', optional($.type_arguments))
                )
              ),
              repeat(field('attribute', $._jsx_attribute))
            )
          )
        ),

      jsx_opening_element: ($) => prec.dynamic(-1, seq($._jsx_start_opening_element, '>')),

      jsx_self_closing_element: ($) => prec.dynamic(-1, seq($._jsx_start_opening_element, '/>')),

      class: ($) => prec('literal', seq(repeat(field('decorator', $.decorator)), $._class_tail)),

      _class_tail: ($) =>
        seq(
          'class',
          field('name', optional($._type_identifier)),
          field('type_parameters', optional($.type_parameters)),
          optional($.class_heritage),
          field('body', $.class_body)
        ),

      class_heritage: ($) => choice(seq($.extends_clause, optional($.implements_clause)), $.implements_clause),

      extends_clause: ($) => seq('extends', commaSep1($._extends_clause_single)),

      _extends_clause_single: ($) =>
        seq(
          field('value', choice($.primary_expression, $.new_expression)),
          field('type_arguments', optional($._type_arguments_or_adjacent))
        ),

      implements_clause: ($) => seq('implements', commaSep1($.type)),

      function_expression: ($) =>
        prec(
          'literal',
          seq(
            optional('async'),
            'function',
            field('name', optional($.identifier)),
            $._call_signature,
            optional($._automatic_semicolon),
            field('body', $.statement_block)
          )
        ),

      generator_function: ($) =>
        prec(
          'literal',
          seq(
            optional('async'),
            'function',
            '*',
            field('name', optional($.identifier)),
            $._call_signature,
            field('body', $.statement_block)
          )
        ),

      arrow_function: ($) =>
        seq(
          optional('async'),
          choice(field('parameter', $._expression_name), $._call_signature),
          '=>',
          choice(
            field('body', $.expression),
            seq(field('body', alias($._arrow_block, $.statement_block)), optional($._arrow_block_end))
          )
        ),

      _call_signature: ($) =>
        seq(
          field('type_parameters', optional($.type_parameters)),
          field('parameters', $.formal_parameters),
          field('return_type', optional(choice($.type_annotation, $.asserts_annotation, $.type_predicate_annotation)))
        ),

      _formal_parameter: ($) => choice($.required_parameter, $.optional_parameter),

      call_expression: ($) =>
        choice(
          prec(
            'call',
            seq(
              field('function', choice($.primary_expression, $.new_expression, $.import)),
              field('arguments', $.arguments)
            )
          ),
          // Comparisons may read the same tokens, as in `a < b > (c)`, where TypeScript reads a generic call. The weight
          // outweighs the blocks of an arrow function that a comparison reading would put in `f<() => { a: { b: T } }>(x)`.
          prec.dynamic(
            10,
            prec(
              'generic_call',
              seq(
                field('function', choice($.primary_expression, $.new_expression)),
                field('type_arguments', $._type_arguments_or_adjacent),
                choice(
                  field('arguments', choice($.arguments, $.template_string)),
                  // `f<T>?.(x)` calls an instantiation through an optional chain.
                  seq(field('optional_chain', $.optional_chain), field('arguments', $.arguments))
                )
              )
            )
          ),
          prec(
            'template_call',
            seq(
              field('function', choice($.primary_expression, $.new_expression)),
              field('arguments', $.template_string)
            )
          ),
          prec(
            'member',
            seq(
              field('function', $.primary_expression),
              field('optional_chain', $.optional_chain),
              field('type_arguments', optional($.type_arguments)),
              field('arguments', $.arguments)
            )
          )
        ),

      new_expression: ($) =>
        prec.right(
          'new',
          seq(
            'new',
            field('constructor', choice($.primary_expression, $.new_expression)),
            field('type_arguments', optional($._type_arguments_or_adjacent)),
            field('arguments', optional(prec.dynamic(1, $.arguments)))
          )
        ),

      await_expression: ($) => prec('unary_void', seq('await', unaryOperand($))),

      member_expression: ($) =>
        prec(
          'member',
          seq(
            field('object', choice($.primary_expression, $.new_expression)),
            choice('.', field('optional_chain', $.optional_chain)),
            field(
              'property',
              choice($.private_property_identifier, reserved('properties', alias($.identifier, $.property_identifier)))
            )
          )
        ),

      subscript_expression: ($) =>
        prec.right(
          'member',
          seq(
            field('object', choice($.primary_expression, $.new_expression)),
            optional(field('optional_chain', $.optional_chain)),
            '[',
            field('index', $._expressions),
            ']'
          )
        ),

      non_null_expression: ($) => prec.left('member', seq(choice($.primary_expression, $.new_expression), '!')),

      _identifier: ($) => choice($.identifier, alias($.undefined, $.identifier)),
      _expression_name: ($) => choice($._identifier, alias($._reserved_identifier, $.identifier)),

      _lhs_expression: ($) =>
        choice(
          $.parenthesized_expression,
          $.member_expression,
          $.subscript_expression,
          $._expression_name,
          $._destructuring_pattern,
          $.non_null_expression
        ),

      assignment_expression: ($) =>
        prec.right('assign', seq(field('left', $._lhs_expression), '=', field('right', $.expression))),

      _augmented_assignment_lhs: ($) =>
        choice(
          $.member_expression,
          $.subscript_expression,
          $._expression_name,
          $.parenthesized_expression,
          $.non_null_expression
        ),

      ternary_expression: ($) =>
        prec.right(
          'ternary',
          seq(
            field('condition', binaryOperand($)),
            alias($._ternary_qmark, '?'),
            field('consequence', $.expression),
            ':',
            field('alternative', $.expression)
          )
        ),

      binary_expression: ($) =>
        choice(
          ...[
            ['&&', 'logical_and'],
            ['||', 'logical_or'],
            ['>>', 'binary_shift'],
            ['>>>', 'binary_shift'],
            ['<<', 'binary_shift'],
            ['&', 'bitwise_and'],
            ['^', 'bitwise_xor'],
            ['|', 'bitwise_or'],
            ['+', 'binary_plus'],
            ['-', 'binary_plus'],
            ['*', 'binary_times'],
            ['/', 'binary_times'],
            ['%', 'binary_times'],
            ['**', 'binary_exp', 'right'],
            ['<', 'binary_relation'],
            ['<=', 'binary_relation'],
            ['==', 'binary_equality'],
            ['===', 'binary_equality'],
            ['!=', 'binary_equality'],
            ['!==', 'binary_equality'],
            ['>=', 'binary_relation'],
            ['>', 'binary_relation'],
            ['??', 'ternary'],
            ['instanceof', 'binary_relation'],
            ['in', 'binary_relation'],
          ].map(([operator, precedence, associativity]) =>
            // oxlint-disable-next-line typescript/unbound-method -- prec.left and prec.right do not use `this`.
            (associativity === 'right' ? prec.right : prec.left)(
              precedence,
              seq(
                field(
                  'left',
                  operator === 'in' ? choice(binaryOperand($), $.private_property_identifier) : binaryOperand($)
                ),
                field('operator', operator),
                field('right', binaryOperand($))
              )
            )
          )
        ),

      unary_expression: ($) =>
        prec.left(
          'unary_void',
          seq(
            field('operator', choice('!', '~', '-', '+', 'typeof', 'void', 'delete')),
            field('argument', unaryOperand($))
          )
        ),

      update_expression: ($) =>
        prec.left(
          choice(
            seq(field('argument', unaryOperand($)), field('operator', choice('++', '--'))),
            seq(field('operator', choice('++', '--')), field('argument', unaryOperand($)))
          )
        ),

      as_expression: ($) => prec.left('binary_relation', seq(binaryOperand($), 'as', choice('const', $.type))),

      satisfies_expression: ($) => prec.left('binary_relation', seq(binaryOperand($), 'satisfies', $.type)),

      // Comparisons that read the same tokens, as in `f < T > +x` written `f<T> + x`, win over an instantiation expression.
      instantiation_expression: ($) =>
        prec.dynamic(-1, seq($.primary_expression, field('type_arguments', $._type_arguments_or_adjacent))),

      type_assertion: ($) =>
        prec.left('unary_void', seq(choice($.type_arguments, seq('<', 'const', '>')), $._unary_operand)),

      regex: ($) =>
        seq(
          '/',
          field('pattern', $.regex_pattern),
          token.immediate(prec(1, '/')),
          optional(field('flags', $.regex_flags))
        ),

      arguments: ($) => seq('(', trailingCommaSep(choice($.expression, $.spread_element)), ')'),

      decorator_member_expression: ($) =>
        prec(
          'member',
          seq(
            field('object', choice($.identifier, alias($.decorator_member_expression, $.member_expression))),
            '.',
            field('property', reserved('properties', alias($.identifier, $.property_identifier)))
          )
        ),

      decorator_call_expression: ($) =>
        prec(
          'call',
          seq(
            field('function', choice($.identifier, alias($.decorator_member_expression, $.member_expression))),
            optional(field('type_arguments', $.type_arguments)),
            field('arguments', $.arguments)
          )
        ),

      // Classes

      class_body: ($) =>
        seq(
          '{',
          repeat(
            choice(
              seq($.method_definition, optional(';')),
              seq($.method_signature, choice(';', ',')),
              alias($._terminated_method_signature, $.method_signature),
              $.class_static_block,
              seq(
                choice(alias($._class_index_signature, $.index_signature), $.field_definition),
                choice($._semicolon, ',')
              ),
              ';'
            )
          ),
          '}'
        ),

      _member_modifiers: ($) =>
        repeat1(
          choice(field('decorator', $.decorator), $.accessibility_modifier, $.override_modifier, ...MEMBER_MODIFIERS)
        ),

      field_definition: ($) =>
        seq(
          optional($._member_modifiers),
          field('name', $._member_name),
          optional(choice('?', '!')),
          field('type', optional($.type_annotation)),
          optional($._initializer)
        ),

      method_definition: ($) =>
        prec.left(seq(...methodHead($), optional($._automatic_semicolon), field('body', $.statement_block))),

      _object_method: ($) =>
        seq(
          optional('async'),
          optional(choice('get', 'set', '*')),
          field('name', $._property_name),
          $._call_signature,
          field('body', $.statement_block)
        ),

      method_signature: ($) => seq(...methodHead($)),

      // Like `method_definition`, it contains the automatic semicolon, so the parser decides by the next token whether a
      // body follows on the next line. A semicolon after `method_signature` would end the signature before that token.
      _terminated_method_signature: ($) => seq(...methodHead($), $._automatic_semicolon),

      class_static_block: ($) => seq('static', optional($._automatic_semicolon), field('body', $.statement_block)),

      formal_parameters: ($) => seq('(', trailingCommaSep($._formal_parameter), ')'),

      pattern: ($) => prec.dynamic(-1, choice($._lhs_expression, $.rest_pattern)),

      rest_pattern: ($) => prec.right(seq('...', $._lhs_expression)),

      pair_pattern: ($) =>
        seq(field('key', $._property_name), ':', field('value', choice($.pattern, $.assignment_pattern))),

      _property_name: ($) =>
        reserved(
          'properties',
          choice(
            alias(choice($.identifier, $._reserved_identifier), $.property_identifier),
            $.private_property_identifier,
            $.string,
            $.number,
            $.computed_property_name
          )
        ),

      // The lexer reads the token after a decorator before it reaches a member name, so reserved words such as `delete`
      // in `@Delete() delete() {}` are listed here.
      _member_name: ($) => choice($._property_name, alias(choice(...MEMBER_NAME_KEYWORDS), $.property_identifier)),

      _reserved_identifier: () => choice(...CONTEXTUAL_KEYWORDS),

      accessibility_modifier: () => choice('public', 'private', 'protected'),

      override_modifier: () => 'override',

      required_parameter: ($) =>
        seq($._parameter_name, field('type', optional($.type_annotation)), optional($._initializer)),

      optional_parameter: ($) =>
        seq($._parameter_name, '?', field('type', optional($.type_annotation)), optional($._initializer)),

      _parameter_name: ($) =>
        seq(
          repeat(field('decorator', $.decorator)),
          optional($.accessibility_modifier),
          optional($.override_modifier),
          optional('readonly'),
          field('pattern', choice($.pattern, $.this))
        ),

      // Types

      type_annotation: ($) => seq(':', $.type),

      omitting_type_annotation: ($) => seq('-', '?', ':', $.type),
      adding_type_annotation: ($) => seq('+', '?', ':', $.type),
      opting_type_annotation: ($) => seq('?', ':', $.type),

      asserts: ($) => seq('asserts', choice($.type_predicate, $.identifier, $.this)),

      asserts_annotation: ($) => seq(':', $.asserts),

      type_predicate: ($) =>
        seq(
          field('name', choice($.identifier, $.this, alias($.predefined_type, $.identifier))),
          'is',
          field('type', $.type)
        ),

      type_predicate_annotation: ($) => seq(':', $.type_predicate),

      type: ($) =>
        choice(
          $.primary_type,
          $.function_type,
          $.readonly_type,
          $.constructor_type,
          $.infer_type,
          $.index_type_query,
          $.union_type,
          $.intersection_type,
          $.conditional_type
        ),

      primary_type: ($) =>
        choice(
          $.parenthesized_type,
          $.predefined_type,
          $._type_identifier,
          $.nested_type_identifier,
          $.generic_type,
          $.object_type,
          $.array_type,
          $.tuple_type,
          $.type_query,
          alias($.this, $.this_type),
          $.literal_type,
          $.lookup_type,
          $.template_literal_type,
          $.import_type,
          ...(tsx ? [$.flow_maybe_type, $.existential_type] : [])
        ),

      import_type: ($) =>
        prec.right(
          seq(
            $.import,
            '(',
            field('source', $.string),
            optional(seq(',', $.object)),
            ')',
            field('type_arguments', optional($.type_arguments))
          )
        ),

      tuple_parameter: ($) =>
        seq(
          field('name', choice($._tuple_label, alias($._tuple_rest_label, $.rest_pattern))),
          field('type', $.type_annotation)
        ),

      _tuple_rest_label: ($) => seq('...', $._tuple_label),

      optional_tuple_parameter: ($) => seq(field('name', $._tuple_label), '?', field('type', $.type_annotation)),

      // Labels may be any keyword that can start a type (`[null: null]`); other contextual words stay type names (`[type.T]`).
      _tuple_label: ($) =>
        choice(
          $.identifier,
          alias(
            choice(...PREDEFINED_TYPE_NAMES, ...TYPE_START_KEYWORDS, $.null, $.undefined, $.true, $.false, $.this),
            $.identifier
          )
        ),

      optional_type: ($) => seq($.type, '?'),

      rest_type: ($) => seq('...', $.type),

      _tuple_type_member: ($) =>
        choice(
          alias($.tuple_parameter, $.required_parameter),
          alias($.optional_tuple_parameter, $.optional_parameter),
          $.optional_type,
          $.rest_type,
          $.type
        ),

      constructor_type: ($) => prec.left(seq(optional('abstract'), 'new', $.function_type)),

      template_type: ($) => seq('${', $.type, '}'),

      template_literal_type: ($) =>
        seq(
          '`',
          repeat(
            choice(
              alias($._template_chars, $.string_fragment),
              $.escape_sequence,
              alias($._invalid_template_escape, $.escape_sequence),
              $.template_type
            )
          ),
          '`'
        ),

      infer_type: ($) => prec.right(seq('infer', $._type_identifier, optional(seq('extends', $.type)))),

      conditional_type: ($) =>
        prec.right(
          seq(
            field('left', $.type),
            choice('extends', $._type_continues),
            field('right', $.type),
            '?',
            field('consequence', $.type),
            ':',
            field('alternative', $.type)
          )
        ),

      generic_type: ($) =>
        prec(
          'call',
          seq(
            field('name', choice($._type_identifier, $.nested_type_identifier)),
            field('type_arguments', $._type_arguments_or_adjacent)
          )
        ),

      nested_type_identifier: ($) =>
        prec(
          'member',
          seq(
            field(
              'module',
              choice(
                $.identifier,
                $.nested_identifier,
                $.import_type,
                alias($._import_type_member, $.member_expression)
              )
            ),
            '.',
            field('name', reserved('properties', $._type_identifier))
          )
        ),

      type_query: ($) =>
        prec.right(
          seq(
            'typeof',
            choice($.identifier, $.this, alias($._type_query_member, $.member_expression), $.import_type),
            optional(field('type_arguments', $.type_arguments))
          )
        ),

      _type_query_member: ($) =>
        seq(
          field(
            'object',
            choice($.identifier, $.this, $.import_type, alias($._type_query_member, $.member_expression))
          ),
          '.',
          field(
            'property',
            choice($.private_property_identifier, reserved('properties', alias($.identifier, $.property_identifier)))
          )
        ),

      _import_type_member: ($) =>
        seq(
          field('object', choice($.import_type, alias($._import_type_member, $.member_expression))),
          '.',
          field('property', reserved('properties', alias($.identifier, $.property_identifier)))
        ),

      index_type_query: ($) => prec('type_operator', seq('keyof', $.type)),

      readonly_type: ($) => prec('type_operator', seq('readonly', $.type)),

      lookup_type: ($) => prec('postfix_type', seq($.primary_type, '[', $.type, ']')),

      array_type: ($) => prec('postfix_type', seq($.primary_type, '[', ']')),

      mapped_type_clause: ($) =>
        seq(
          field('name', choice($._type_identifier, alias($._reserved_identifier, $.type_identifier))),
          'in',
          field('type', $.type),
          optional(seq('as', field('alias', $.type)))
        ),

      literal_type: ($) =>
        choice(alias($._number, $.unary_expression), $.number, $.string, $.true, $.false, $.null, $.undefined),

      _number: ($) => prec.left(1, seq(field('operator', choice('-', '+')), field('argument', $.number))),

      existential_type: () => '*',

      flow_maybe_type: ($) => prec.right(seq('?', $.primary_type)),

      parenthesized_type: ($) => seq('(', $.type, ')'),

      predefined_type: () =>
        choice(
          'any',
          'number',
          'boolean',
          'string',
          'symbol',
          alias(seq('unique', 'symbol'), 'unique symbol'),
          'void',
          'unknown',
          'never',
          'object',
          'bigint'
        ),

      type_arguments: ($) => seq('<', $._type_argument_list),

      _type_argument_list: ($) => seq(commaSep1($.type), optional(','), '>'),

      _type_arguments_or_adjacent: ($) => choice($.type_arguments, alias($._adjacent_type_arguments, $.type_arguments)),

      _adjacent_type_arguments: ($) => seq(alias($._adjacent_type_angle, '<'), $._type_argument_list),

      object_type: ($) =>
        seq(
          tsx ? choice('{', '{|') : '{',
          repeat(seq($._type_member, choice(',', $._semicolon))),
          optional($._type_member),
          tsx ? choice('}', '|}') : '}'
        ),

      _type_member: ($) =>
        choice(
          $.property_signature,
          $.call_signature,
          $.construct_signature,
          $.index_signature,
          alias($._type_method_signature, $.method_signature)
        ),

      call_signature: ($) => $._call_signature,

      _type_method_signature: ($) =>
        choice(
          seq(optional(choice('get', 'set')), field('name', $._property_name), optional('?'), $._call_signature),
          // `new?()` is an optional method, not a construct signature.
          seq(field('name', alias('new', $.property_identifier)), '?', $._call_signature)
        ),

      property_signature: ($) =>
        seq(
          optional('readonly'),
          field('name', choice($._property_name, alias('new', $.property_identifier))),
          optional('?'),
          field('type', optional($.type_annotation))
        ),

      type_parameters: ($) => seq('<', commaSep1($.type_parameter), optional(','), '>'),

      type_parameter: ($) =>
        seq(
          repeat(choice('const', 'in', 'out')),
          // A parameter may be named `out`, as in `type excludeErrors<out> = ...`.
          field('name', choice($._type_identifier, alias('out', $.type_identifier))),
          field('constraint', optional($.constraint)),
          field('value', optional($.default_type))
        ),

      default_type: ($) => seq('=', $.type),

      constraint: ($) => seq(tsx ? choice('extends', ':') : 'extends', $.type),

      construct_signature: ($) => seq(optional('abstract'), 'new', $._call_signature),

      index_signature: ($) =>
        seq(optional(seq(field('sign', optional(choice('-', '+'))), 'readonly')), $._index_signature_body),

      _class_index_signature: ($) =>
        seq(optional($._member_modifiers), '[', $._index_parameter, ']', optional($._index_annotation)),

      _index_parameter: ($) => seq(field('name', $._expression_name), ':', field('index_type', $.type)),

      _index_signature_body: ($) =>
        seq('[', choice($._index_parameter, $.mapped_type_clause), ']', optional($._index_annotation)),

      _index_annotation: ($) =>
        field(
          'type',
          choice($.type_annotation, $.omitting_type_annotation, $.adding_type_annotation, $.opting_type_annotation)
        ),

      tuple_type: ($) => seq('[', trailingCommaSep($._tuple_type_member), ']'),

      union_type: ($) => typeOperation($, '|'),

      intersection_type: ($) => typeOperation($, '&'),

      function_type: ($) =>
        prec.left(
          seq(
            field('type_parameters', optional($.type_parameters)),
            field('parameters', $.formal_parameters),
            '=>',
            field('return_type', choice($.type, $.asserts, $.type_predicate))
          )
        ),

      _type_identifier: ($) => alias($.identifier, $.type_identifier),
    },
  });
};

/**
 * @param {GrammarSymbols<'_member_modifiers' | '_member_name' | '_call_signature'>} $
 * @returns {RuleOrLiteral[]}
 */
function methodHead($) {
  return [optional($._member_modifiers), field('name', $._member_name), optional('?'), $._call_signature];
}

/**
 * A leading `|` or `&` is valid only at the start of a type, so it loses to any other reading, whatever the generic call
 * weighs: otherwise `a < b || c > (d)` reads as a generic call with the type argument `b | | c`.
 *
 * @param {GrammarSymbols<'type'>} $
 * @param {'|' | '&'} operator
 * @returns {PrecLeftRule}
 */
function typeOperation($, operator) {
  return prec.left(choice(seq($.type, operator, $.type), prec.dynamic(-100, seq(operator, $.type))));
}

/**
 * @param {RuleOrLiteral} rule
 * @returns {SeqRule}
 */
function commaSep1(rule) {
  return seq(rule, repeat(seq(',', rule)));
}

/**
 * @param {RuleOrLiteral} rule
 * @returns {ChoiceRule}
 */
function commaSep(rule) {
  return optional(commaSep1(rule));
}

/**
 * @param {RuleOrLiteral} rule
 * @returns {SeqRule}
 */
function trailingCommaSep(rule) {
  return seq(repeat(seq(rule, ',')), optional(rule));
}
