// oxlint-disable unicorn/prefer-module -- This package is CommonJS, so tree-sitter loads the grammar as CommonJS.
const JavaScript = require('../javascript/grammar');

const TUPLE_KEYWORDS = JavaScript.grammar.reserved.global.filter(
  ({ value }) => !['this', 'true', 'false', 'null', 'typeof', 'function', 'const', 'import', 'void'].includes(value)
);
const TUPLE_LABEL_KEYWORDS = [...TUPLE_KEYWORDS.filter(({ value }) => value !== 'new'), 'enum'];
const FLOW_TUPLE_TYPE_NAMES = [...TUPLE_KEYWORDS.filter(({ value }) => value !== 'extends'), 'enum'];

const TYPE_MODULE_KEYWORDS = ['in', 'out', 'abstract', 'as', 'satisfies', 'is', 'asserts', 'bigint'];

const PREDEFINED_TYPE_NAMES = ['any', 'number', 'boolean', 'string', 'symbol', 'bigint', 'unknown', 'never', 'object'];

const TYPESCRIPT_CONTEXTUAL_TYPE_NAMES = [
  'accessor',
  'declare',
  'global',
  'namespace',
  'type',
  'public',
  'private',
  'protected',
  'override',
  'module',
];

const TYPESCRIPT_CONTEXTUAL_KEYWORDS = [
  'abstract',
  'asserts',
  'as',
  'satisfies',
  'is',
  ...TYPESCRIPT_CONTEXTUAL_TYPE_NAMES,
  'readonly',
  'any',
  'number',
  'boolean',
  'string',
  'symbol',
  'bigint',
  'object',
  'out',
  'new',
];

function constructorObjectTarget(rule, target) {
  return {
    ...rule,
    content: {
      ...rule.content,
      members: rule.content.members.map((member) =>
        member.type === 'FIELD' && member.name === 'object' ? { ...member, content: target } : member
      ),
    },
  };
}

function withPrimaryExpressionTargets($, lists, typeArgumentsOnly = []) {
  return lists.flatMap((list) =>
    list.some(isPrimaryExpression)
      ? (list.some((entry) => typeArgumentsOnly.includes(entry.name))
          ? [$._type_arguments_target]
          : [$._type_arguments_target, $._postfix_primary_expression]
        ).map((target) => list.map((entry) => (isPrimaryExpression(entry) ? target : entry)))
      : [list]
  );
}

// The conflicts of JavaScript's arrow functions arise in their heads.
function withArrowFunctionHeads($, lists) {
  return lists.map((list) =>
    list.flatMap((entry) =>
      entry.name === 'arrow_function' ? [$._arrow_function_expression_head, $._arrow_function_block_head] : [entry]
    )
  );
}

const IMPLEMENTS_TYPE_OPERATOR_NAMES = ['keyof', 'readonly', 'unique', 'infer'];

// Dynamic precedences for the readings of `<` and `>` that GLR keeps where TypeScript's parser, which tries type
// arguments first and keeps them only before what may follow them (see `scan_type_arguments_end` in scanner.h), reads
// one way. Comparisons have 0.
const DYNAMIC_PRECEDENCE = {
  // The type arguments of a call, a tagged template, or a `new`: they also outweigh comparisons that contain
  // instantiation expressions (`f<A<B> | C>(x)`) and an extends clause's type arguments in a misreading
  // (`class C extends f<A<B>, D>(x) {}`).
  TYPE_ARGUMENTS: 3,
  // An extends clause's type arguments, which TypeScript also gives the clause where an instantiation expression could
  // take them (`class C extends B<T>` before a line break and `{`).
  EXTENDS_TYPE_ARGUMENTS: 2,
  // An instantiation expression whose type arguments TypeScript keeps before what may start an expression, which
  // comparisons could then read as their right operand: after a line break (`a<B>` before a line break and `c`) or
  // before a `/`.
  INSTANTIATION_BEFORE_EXPRESSION: 1,
  // An instantiation expression elsewhere, so that comparisons containing it lose to an enclosing generic call.
  INSTANTIATION: -1,
  // A leading `|` or `&` in a type, which TypeScript allows only at the start of a type: `a < b || c > (d)` compares
  // rather than calling `a` with `b | | c`.
  LEADING_TYPE_OPERATOR: -4,
  // Prefer assertion-only type continuations over value postfix readings such as `value as T!`.
  QUALIFIED_ASSERTION_TYPE: 1,
  // A generic arrow over a comparison whose right operand is an arrow (`async <T>() => x` versus `async < T > (() => x)`),
  // which both stay error-free while the body is parsed.
  TYPE_PARAMETERS: 1,
};

// code-gauge-allow functionCognitiveComplexity -- The grammar's rule table is one object literal whose rules tree-sitter calls by name; splitting it would only scatter the rules.
// code-gauge-allow functionNcss -- The grammar's rule table is one object literal whose rules tree-sitter calls by name.
module.exports = function defineGrammar(dialect) {
  return grammar(JavaScript, {
    name: dialect,

    extras: ($, previous) => [
      ...previous.filter((rule) => rule.type !== 'PATTERN'),
      /[\s\p{Zs}\u0085\uFEFF\u2028\u2029\u200B]/u,
    ],

    externals: ($, previous) => [
      ...previous,
      $._function_signature_automatic_semicolon,
      $._type_arguments_end,
      $._type_arguments_end_before_expression,
      $._new_type_arguments_end,
      $._type_reference_arguments_start,
      $._type_identifier_before_angle,
      $._type_member_semicolon,
      $._heritage_type_start,
      $._heritage_type_end,
      $._keyword_heritage_arguments_end,
      $._global_declaration_start,
      $._global_declaration_end,
      $.__error_recovery,
      $._abstract_constructor_prefix,
      $._jsx_closing_recovery_identifier,
      $._predefined_parameter_name,
      $._predefined_annotated_name,
      $._arrow_predefined_return_start,
      $._conditional_predefined_parameter_name,
      $._comment_optional_parameter_marker,
      $._method_signature_end,
      $._function_signature_end,
      $._bare_assertion_context,
      $._annotated_signature_context,
      $._type_assertion_context,
      $._adjacent_type_angles,
      $._import_type_arguments_start,
      $._class_extends_end,
      $._class_extends_yield_identifier,
      $._class_extends_await_identifier,
      $._const_assertion_type_suffix,
      $._const_assertion_non_nullable_suffix,
      $._const_assertion_name_end,
      $._const_assertion_consequence_start,
      $._qualified_const_assertion_end,
      $._as_const_type,
      $._as_const_qualified_name,
      $._const_generic_name,
      $._type_argument_start,
      $._type_argument_continuation_start,
      $._as_lookup_index_start,
      $._assertion_binding_identifier_start,
      $._as_infer_constraint_end,
      $._non_postfix_type_suffix_end,
      $._nonconditional_infer_name_end,
      $._nullable_type_start,
      $._as_query_type_arguments_start,
      $._as_query_name_end,
      $._as_parenthesized_type_end,
      $._as_conditional_line_break,
      $._as_type_predicate_start,
      $._as_this_type_predicate_start,
      $._as_asserts_start,
      $._as_asserts_predicate_start,
      $._type_argument_opening,
      $._jsdoc_unknown_type_end,
      $._as_const_assertion,
      $._as_parenthesized_type_boundary,
      $._as_lookup_type_boundary,
      $._as_constraint_type_boundary,
      $._as_consequence_type_boundary,
      $._as_type_identifier,
      $._as_type_reference_start,
      $._as_non_array_type_reference_start,
      $._as_type_identifier_before_angle,
      $._as_non_array_type_identifier_before_angle,
      $._as_constructor_type_start,
      $._as_reserved_type_identifier,
      $._as_formal_parameter_boundary,
      $._as_non_array_type_identifier,
      $._as_public_identifier,
      $._as_override_identifier,
      $._as_parameter_array_start,
      $._as_private_identifier,
      $._as_protected_identifier,
      $._as_unique_operand_start,
      $._as_query_root_start,
      $._as_compound_type_operand_start,
      $._as_intersection_type_operand_start,
      $._escaped_tuple_label,
      $._escaped_flow_tuple_name,
      $._flow_tuple_reference_start,
      $._assertion_language_begin,
      $._flow_tuple_member_end,
      $._typescript_type_operator,
      $._assertion_language_end,
      $._mapped_readonly_continuation,
      $._unfinished_class_extends_opening,
      $._type_operator_type_parameter_name,
    ],

    supertypes: ($, previous) => [
      ...previous,
      $.type,
      $.primary_type,
      $._postfix_primary_expression,
      $._postfix_expression_target,
      $._constructor_expression_target,
      $._constructor_member_target,
      $._default_export_declaration,
      $._decorated_export_declaration,
      $._decorated_export_ambient_class_declaration,
      $._conditional_right_type,
      $._as_type,
      $._as_const_assertion_type,
      $._as_const_assertion_primary_type,
      $._as_function_type,
      $._as_non_postfix_function_type,
      $._as_non_postfix_type,
      $._as_non_postfix_primary_type,
      $._as_non_postfix_operator_primary_type,
      $._as_non_postfix_readonly_operand,
      $._as_primary_type,
      $._as_constraint_type,
      $._as_constraint_primary_type,
      $._qualified_const_assertion_type,
      $._const_assertion_primary_type,
      $._const_assertion_postfix_type,
      $._const_assertion_non_array_type,
      $._const_assertion_non_postfix_non_array_type,
      $._const_assertion_constraint_scoped_type,
      $._const_assertion_constraint_scoped_primary_type,
      $._const_assertion_operator_operand,
      $._const_assertion_readonly_operand,
      $._const_assertion_constraint_operator_operand,
      $._const_assertion_constraint_readonly_operand,
      $._const_assertion_constraint_type,
      $._const_assertion_constraint_primary_type,
      $._const_assertion_constraint_postfix_type,
      $._ordinary_assertion_postfix_type,
      $._const_assertion_non_postfix_constraint_type,
      $._const_assertion_non_postfix_constraint_primary_type,
      $._const_assertion_non_postfix_constraint_operator_primary_type,
      $._const_assertion_non_postfix_constraint_readonly_operand,
      $._conditional_parameter_pattern,
      $._implements_keyword_type,
      $._implements_keyword_primary_type,
      $._implements_keyword_qualified_type,
      $._implements_keyword_qualified_primary_type,
      $._implements_keyword_bare_type,
      $._implements_keyword_bare_primary_type,
      $._extends_expression,
      $._extends_primary,
    ],

    precedences: ($, previous) =>
      assertionTypePrecedences($, [
        ...withPrimaryExpressionTargets($, previous),
        ['member', 'template_call', 'new', 'call', $._extends_expression],
        ['call', 'instantiation', 'unary', $.await_expression, 'binary', $.arrow_function],
        // A type assertion's operand takes the member accesses and subscripts that follow it, also after an instantiation
        // expression (`<T>a<B>` before a line break and `[0]`).
        ['member', 'unary'],
        [$.update_expression, 'unary'],
        ['extends', 'instantiation'],
        ['new', 'generic_call', 'instantiation', 'unary', 'binary'],
        // `as` and `satisfies` bind like the relational operators: looser than `**`, `*`, `+`, and `<<`, and tighter than
        // `==`, `&`, `&&`, `||`, and `??`.
        [
          'binary_exp',
          'binary_times',
          'binary_plus',
          'binary_shift',
          'binary_relation',
          'binary',
          'binary_equality',
          'bitwise_and',
          'bitwise_xor',
          'bitwise_or',
          'logical_and',
          'logical_or',
          'ternary',
        ],
        [
          $.index_type_query,
          $.readonly_type,
          $.intersection_type,
          $.union_type,
          $.conditional_type,
          $.function_type,
          $.constructor_type,
          'binary',
          $.type_predicate,
        ],
        [$.mapped_type_clause, $._type_arguments_target],
        [$.accessibility_modifier, $._type_arguments_target],
        ['unary_void', $.expression],
        [$.extends_clause, $._type_arguments_target],
        ['unary', 'assign'],
        ['declaration', $.expression],
        [$.predefined_type, $.unary_expression],
        [$.type, $.flow_maybe_type],
        [$.tuple_type, $.array_type, $._non_rest_pattern, $.type],
        [$.array_type, $.lookup_type, $.index_type_query, $.readonly_type],
        [$.readonly_type, $._non_rest_pattern],
        [$.readonly_type, $._type_arguments_target],
        [$.type_query, $.subscript_expression, $.expression],
        [$.type_query, $._type_query_subscript_expression],
        [$.nested_type_identifier, $.generic_type, $.primary_type, $.lookup_type, $.index_type_query, $.type],
        // A qualified type name takes every `.` and name that follow it: `x as a.b.C` is not `(x as a.b).C`.
        [$.nested_identifier, $._in_nested_identifier, $.nested_type_identifier],
        [$._const_assertion_type_name, $.primary_type],
        [$._const_assertion_generic_name, $.primary_type],
        [$._const_assertion_nested_identifier, $.primary_type],
        [$.nested_type_identifier, $.predefined_type],
        [$._generic_nested_type_identifier, $.predefined_type],
        [$.as_expression, $.satisfies_expression, $.primary_type],
        [$._type_query_member_expression, $.member_expression],
        [$._type_query_member_expression, $._type_arguments_target],
        [$._type_query_subscript_expression, $.subscript_expression],
        [$._type_query_subscript_expression, $._type_arguments_target],
        [$._type_query_call_expression, $._type_arguments_target],
        [$._type_query_instantiation_expression, $._type_arguments_target],
        [$.type_query, $._type_arguments_target],
        [$.override_modifier, $._type_arguments_target],
        [$.decorator_call_expression, $.decorator],
        [$.literal_type, $._non_rest_pattern],
        [$.predefined_type, $._non_rest_pattern],
        [$.call_expression, $._type_query_call_expression],
        [$.new_expression, $._type_arguments_target],
        [$.meta_property, $._type_arguments_target],
        [$.construct_signature, $._property_name],
      ]),

    conflicts: ($, previous) => [
      [$._extends_primary, $._extends_call, $._extends_instantiation],
      [$._extends_primary, $._extends_call, $._extends_new, $._extends_argumentless_new, $._extends_instantiation],
      [$.call_expression, $._postfix_expression_target],
      [$.expression, $._simple_target_primary],
      [$._postfix_primary_expression, $._type_arguments_target],
      [$._const_assertion_predefined_type, $.predefined_type],
      [$.member_expression, $._type_query_member_expression_in_type_annotation],
      [$.call_expression, $._type_query_call_expression_in_type_annotation],
      [$._arrow_predefined_parent_start, $._arrow_predefined_function_start],
      [$.primary_type, $.type_predicate],
      [$.primary_type, $.type_parameter],
      [$.accessibility_modifier, $.primary_type],
      [$.override_modifier, $.primary_type],
      [$.infer_type],
      [$.infer_type, $.type_predicate],
      [$.asserts, $.type_predicate],
      [$.asserts, $.primary_type],
      [$._type_arguments_target, $._type_query_identifier],
      [$._postfix_primary_expression, $._type_query_identifier],
      [$._type_arguments_target, $._type_query_identifier, $._postfix_primary_expression],
      [$._type_arguments_target, $.internal_module],
      [$._type_arguments_target, $.module],
      [$.import_specifier, $._module_export_name],
      [$.export_specifier, $._local_export_specifier, $._module_export_name],
      [$.export_specifier, $._module_export_name],
      [$.export_specifier, $._local_export_specifier],
      ...withoutConflicts(
        withArrowFunctionHeads(
          $,
          withPrimaryExpressionTargets($, previous, [
            'pattern',
            'rest_pattern',
            '_non_rest_pattern',
            '_object_rest_pattern',
          ])
        ),
        [
          ['_simple_target_primary', '_postfix_primary_expression'],
          ['_type_arguments_target', '_classic_call_target'],
          ['_postfix_primary_expression', '_classic_call_target'],
        ]
      ),
      [$.for_in_clause, $._lexical_binding_identifier],
      [$.for_in_clause, $._constructor_atom],
      [
        $.new_expression,
        $._constructor,
        $._constructor_tag,
        $._argumentless_new_expression,
        $._constructor_instantiation_expression,
      ],
      [$._field_name, $._property_name],
      [$._property_name, $._leading_static_named_field_tail],
      [$._property_name, $._static_named_field_tail],
      [$._property_name, $._accessor_named_field_tail],

      [$._class_head],
      [$._class_head, $._parameter_name],
      [$._class_head, $._parameter_name, $._rest_parameter],

      [$.nested_identifier, $.nested_type_identifier, $._generic_nested_type_identifier, $._type_arguments_target],

      [$._call_signature, $._function_type_head],

      [$._type_arguments_target, $._parameter_name],
      [$._postfix_primary_expression, $._parameter_name],
      [$._type_arguments_target, $._parameter_name, $.primary_type],
      [$._type_arguments_target, $.literal_type],
      [$._postfix_primary_expression, $.literal_type],
      [$._type_arguments_target, $.literal_type, $.rest_pattern],
      [$._type_arguments_target, $.predefined_type, $.rest_pattern],
      [$._type_arguments_target, $.primary_type],
      [$._postfix_primary_expression, $.primary_type],
      [$._type_arguments_target, $.predefined_type],
      [$._postfix_primary_expression, $.predefined_type],
      [$._type_arguments_target, $._non_rest_pattern, $.primary_type],
      [$._type_arguments_target, $._simple_target_primary, $._non_rest_pattern, $.primary_type],
      [$._non_rest_pattern, $.primary_type],
      [$._type_arguments_target, $._simple_target_primary, $.predefined_type],
      [$._type_arguments_target, $._simple_target_primary, $.literal_type],
      [$._parameter_name, $.primary_type],
      [$._non_rest_pattern, $.primary_expression],
      [$.primary_expression, $._object_rest_pattern],
      [$.rest_pattern, $.primary_expression],
      [$.for_in_clause, $.primary_expression],

      [$._const_assertion_constraint_primary_type, $._const_assertion_constraint_scoped_primary_type],
      [$._const_assertion_constraint_scoped_type, $._const_assertion_constraint_type],
      [$._const_assertion_constraint_scoped_type, $._const_assertion_constraint_type],
      [$._const_assertion_non_postfix_constraint_infer_type, $._const_assertion_constraint_infer_type],
      [$._as_infer_type],
      [$._type_arguments_target, $.type_alias_declaration],
      [$.array, $.array_pattern, $._as_guarded_tuple_type],
      [$.formal_parameters, $._as_formal_parameters],
      [$._as_type, $._qualified_const_assertion_type],
      [$._as_constraint_type, $._const_assertion_constraint_type, $._const_assertion_constraint_scoped_type],
      [$._as_primary_type, $._const_assertion_primary_type],
      [
        $._as_constraint_primary_type,
        $._const_assertion_constraint_primary_type,
        $._const_assertion_constraint_scoped_primary_type,
      ],
      [$._ordinary_assertion_postfix_type, $.accessibility_modifier],
      [$._ordinary_assertion_postfix_type, $.override_modifier],
      [$._as_infer_type, $._as_non_postfix_infer_type],
      [
        $._type_arguments_target,
        $._as_primitive_type_name,
        $._as_primitive_generic_name,
        $._as_primitive_nested_identifier,
      ],
      [$._as_constraint_primary_type, $._const_assertion_constraint_primary_type],
      [$._type_arguments_target, $._as_primary_type],
      [$.call_expression, $._as_import_call],
      [$.rest_pattern, $._type_arguments_target, $._tuple_type_name],
      [$._type_arguments_target, $._tuple_type_name],
      [$._non_rest_pattern, $._type_arguments_target, $._tuple_type_name],
      [$._tuple_label, $._tuple_type_name],
      [$._tuple_label, $._flow_tuple_type_name],
      [$._type_arguments_target, $._tuple_element_primary],
      [$._tuple_label, $._tuple_element_primary],
      [$._tuple_label, $.literal_type],
      [$._tuple_label, $.index_type_query],
      [$._tuple_label, $.readonly_type],
      [$._tuple_label, $.predefined_type],

      [$.object, $.object_pattern, $._object_type_head],
      [$.object, $.object_pattern, $._property_name],
      [$.binary_expression, $._initializer],

      [$.array, $.array_pattern, $._tuple_type_head],
      [$.array_pattern, $._non_rest_pattern, $._type_arguments_target],
      [$.array_pattern, $._non_rest_pattern],
      [$.array_pattern, $._type_arguments_target, $.predefined_type],
      [$.jsx_namespace_name, $.predefined_type],
      [$.predefined_type, $.type_parameter],
      ...(dialect === 'typescript' ? [[$.literal_type, $.type_parameter]] : []),

      [$._template_literal_type_head],
      [$._template_literal_type_head, $._template_string_head],
      ...(dialect === 'typescript'
        ? [[$.primary_type, $.type_parameter]]
        : [
            [$.jsx_opening_element, $.type_parameter],
            [$.jsx_opening_element, $.jsx_self_closing_element, $.type_parameter],
            [$.jsx_namespace_name, $.primary_type],
          ]),
      [$.primary_expression, $.call_expression, $.instantiation_expression],
    ],

    inline: ($, previous) => [
      $._expression_reserved_identifier,
      ...previous.filter((rule) => !['_formal_parameter', '_call_signature'].includes(rule.name)),
      $._type_identifier,
      $._infer_type_identifier,
      $._as_identifier,
      $._as_non_array_identifier,
      $._type_reference_identifier,
      $._contextual_type_identifier,
      $._jsx_start_opening_element,
    ],

    reserved: {
      as_type_names: () => ['const'],
      assertion_bindings: () => [...JavaScript.grammar.reserved.global, 'enum'],
    },

    rules: withSharedHeads({
      _identifier: ($) => choice(alias($.undefined, $.identifier), $.identifier),

      // TypeScript's scanner reads U+0085 as whitespace, so a name cannot contain it.
      identifier: ($, previous) => excludeFromNamePatterns(previous, String.raw`\u0085`),

      private_property_identifier: ($, previous) => excludeFromNamePatterns(previous, String.raw`\u0085`),

      labeled_statement: ($) =>
        seq(
          field(
            'label',
            alias(
              choice($.identifier, $._reserved_identifier, $._predefined_annotated_name, $._async_keyword),
              $.statement_identifier
            )
          ),
          ':',
          field('body', $._single_statement)
        ),
      field_definition: ($) =>
        seq(
          repeat(field('decorator', $.decorator)),
          optional(
            choice(
              seq('declare', optional($.accessibility_modifier)),
              seq($.accessibility_modifier, optional('declare'))
            )
          ),
          choice(
            seq(
              choice(
                seq(optional('static'), optional($.override_modifier), optional('readonly')),
                seq(optional('abstract'), optional('readonly')),
                seq(optional('readonly'), optional('abstract')),
                seq(optional('static'), optional($.override_modifier), 'accessor'),
                seq('abstract', optional($.override_modifier), optional('accessor'))
              ),
              choice($._field_tail, $._accessor_named_field_tail)
            ),
            $._leading_static_named_field_tail,
            seq(
              choice(
                seq('static', optional($.override_modifier), optional('readonly')),
                seq($.override_modifier, optional('readonly')),
                seq('readonly', optional('abstract')),
                seq('abstract', optional('readonly')),
                seq(optional('static'), optional($.override_modifier), 'accessor'),
                seq('abstract', optional($.override_modifier), optional('accessor'))
              ),
              $._static_named_field_tail
            )
          )
        ),

      _field_tail: ($) =>
        seq(
          field('name', $._field_name),
          choice(
            optional(choice($._field_initializer, $._line_break_after_field)),
            seq($._field_annotations, optional($._field_initializer))
          )
        ),

      // A line break after `get` or `set` continues a getter or setter. Allowing both sentinels here tells the scanner
      // that a `*` on the next line cannot continue the member, unlike after `static`.
      _accessor_named_field_tail: ($) =>
        seq(
          field('name', alias(choice('get', 'set'), $.property_identifier)),
          choice(
            optional(choice($._field_initializer, $._line_break_after_modifier, $._line_break_after_field)),
            seq($._field_annotations, optional($._field_initializer))
          )
        ),

      // A line break after a leading `static` continues a static member.
      _leading_static_named_field_tail: ($) =>
        seq(
          field('name', alias('static', $.property_identifier)),
          choice(
            optional(choice($._field_initializer, $._line_break_after_modifier)),
            seq($._field_annotations, optional($._field_initializer))
          )
        ),

      // After a modifier, `static` is a field name, which a line break ends.
      _static_named_field_tail: ($) =>
        seq(
          field('name', alias('static', $.property_identifier)),
          choice(
            optional(choice($._field_initializer, $._line_break_after_field)),
            seq($._field_annotations, optional($._field_initializer))
          )
        ),

      _field_annotations: ($) =>
        choice(seq(choice('?', '!'), field('type', optional($.type_annotation))), field('type', $.type_annotation)),

      _field_name: ($, previous) =>
        choice(previous, alias(choice(...TYPESCRIPT_CONTEXTUAL_KEYWORDS), $.property_identifier)),

      catch_clause: ($) =>
        seq(
          'catch',
          optional(
            seq(
              '(',
              field('parameter', choice($.identifier, $._destructuring_pattern)),
              optional(
                // only types that resolve to 'any' or 'unknown' are supported
                // by the language but it's simpler to accept any type here.
                field('type', $.type_annotation)
              ),
              ')'
            )
          ),
          field('body', $.statement_block)
        ),

      call_expression: ($) =>
        choice(
          prec(
            'call',
            seq(
              field('function', choice(alias($._postfix_expression_target, $.expression), $.import)),
              field('arguments', $.arguments)
            )
          ),
          // Type arguments follow a primary expression, as in TypeScript: `a + b<T>(c)` calls `b`. Where comparisons
          // could also read the input, as in `a < b > (c)`, TypeScript reads a generic call. A tag with type arguments
          // is parsed like a generic call. Optional type arguments in the `template_call` alternative below would make
          // the parser commit to a tagged template at the `<` of `f<T>(x)`.
          prec.dynamic(
            DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
            prec(
              'generic_call',
              seq(
                field('function', $._type_arguments_target),
                field('type_arguments', $.type_arguments),
                field('arguments', choice($.arguments, alias($._tagged_template_string, $.template_string)))
              )
            )
          ),
          prec(
            'template_call',
            seq(
              field('function', alias($._postfix_primary_expression, $.primary_expression)),
              field('arguments', alias($._tagged_template_string, $.template_string))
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
          ),
          // An instantiation expression is no primary expression, but it may be called through `?.` (`f<T>?.(x)`). Without
          // a precedence, GLR also keeps the reading in which it is the object of `?.[0]` or `?.x`.
          seq(
            field('function', $.instantiation_expression),
            field('optional_chain', $.optional_chain),
            field('type_arguments', optional($.type_arguments)),
            field('arguments', $.arguments)
          )
        ),

      _postfix_primary_expression: ($) =>
        choice(
          ...expressionMembers($, dialect, javaScriptPrimaryExpressions(), [
            'arrow_function',
            '_argumentless_new_expression',
          ]),
          $.non_null_expression
        ),
      _postfix_expression_target: ($) =>
        choice(alias($._postfix_primary_expression, $.primary_expression), $.instantiation_expression),
      member_expression: ($) => memberExpression($),
      subscript_expression: ($) => subscriptExpression($, alias($._postfix_expression_target, $.expression)),

      _constructor_atom: ($, previous) => choice(...expressionMembers($, dialect, previous.members)),
      _constructor: ($) =>
        choice(
          alias($._constructor_member_target, $.primary_expression),
          alias($._argumentless_new_expression, $.new_expression)
        ),
      _constructor_member_target: ($) =>
        choice(
          ...expressionMembers($, dialect, JavaScript.grammar.rules._constructor.members, [
            '_argumentless_new_expression',
          ]),
          alias($._constructor_non_null_expression, $.non_null_expression)
        ),
      _constructor_non_null_expression: ($) => prec('member', seq(alias($._constructor, $.primary_expression), '!')),
      _constructor_expression_target: ($) =>
        choice(
          alias($._constructor_chain_base, $.primary_expression),
          alias($._constructor_instantiation_expression, $.instantiation_expression)
        ),
      _constructor_member: ($, previous) =>
        constructorObjectTarget(previous, alias($._constructor_expression_target, $.expression)),
      _constructor_subscript: ($, previous) =>
        constructorObjectTarget(previous, alias($._constructor_expression_target, $.expression)),
      _constructor_tag: ($, previous) =>
        choice(
          previous,
          prec.dynamic(
            DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
            prec(
              'generic_call',
              seq(
                field('function', alias($._constructor_member_target, $.primary_expression)),
                optional($._argumentless_new_end),
                field('type_arguments', $.type_arguments),
                field('arguments', alias($._tagged_template_string, $.template_string))
              )
            )
          )
        ),
      _constructor_instantiation_expression: ($) =>
        instantiationExpression(
          $,
          alias($._constructor_member_target, $.primary_expression),
          optional($._argumentless_new_end)
        ),

      // Unparenthesized calls cannot be constructor targets; scoped instantiations can feed constructor member chains.
      new_expression: ($) =>
        choice(
          prec(
            'new',
            seq(
              'new',
              field('constructor', alias($._constructor_member_target, $.primary_expression)),
              field('arguments', $.arguments)
            )
          ),
          prec.dynamic(
            DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
            prec(
              'new',
              seq(
                'new',
                field('constructor', alias($._constructor_member_target, $.primary_expression)),
                optional($._argumentless_new_end),
                field('type_arguments', $.type_arguments),
                field('arguments', $.arguments)
              )
            )
          )
        ),

      // TypeScript reads `new A<B>c` as comparisons, but `new A<B>` before a line break and `c` as a `new` with type
      // arguments, which also take precedence over an extends clause's (`class C extends new A<B>, D {}`).
      _argumentless_new_expression: ($) =>
        choice(
          seq('new', field('constructor', alias($._constructor, $.primary_expression)), $._argumentless_new_end),
          prec.dynamic(
            DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
            seq(
              'new',
              field('constructor', alias($._constructor_member_target, $.primary_expression)),
              optional($._argumentless_new_end),
              field('type_arguments', $.type_arguments),
              $._new_type_arguments_end
            )
          )
        ),

      // TypeScript rejects calls as assignment targets (TS2364), so its assignment targets need not tell calls from
      // other primary expressions: member and subscript targets are the ordinary expressions, and a parenthesized target
      // may also assert a type.
      assignment_expression: ($, previous) => withoutSymbol(previous, '_classic_call_target'),

      augmented_assignment_expression: ($, previous) => withoutSymbol(previous, '_classic_call_target'),

      _simple_target_primary: ($, previous) =>
        choice(
          ...replaceAliases(previous, {
            _assignment_member: $.member_expression,
            _assignment_subscript: $.subscript_expression,
          }).members,
          $.non_null_expression,
          $.as_expression,
          $.satisfies_expression,
          ...(dialect === 'typescript' ? [$.type_assertion] : [])
        ),

      // JavaScript narrows operands to keep call assignment targets out of them. TypeScript has none, and its assertions
      // and instantiation expressions are operands whose binding the precedences decide.
      unary_expression: ($, previous) => withExpressionOperands($, previous),

      update_expression: ($, previous) => withExpressionOperands($, previous),

      ternary_expression: ($, previous) => withExpressionOperands($, previous),

      _augmented_assignment_lhs: ($, previous) => choice(withoutAssignmentMembers(previous), $.non_null_expression),

      _object_rest_target: ($, previous) =>
        choice(
          withoutAssignmentMembers(previous),
          $.non_null_expression,
          alias($._predefined_annotated_name, $.identifier)
        ),

      _lhs_expression: ($, previous) =>
        choice(
          withoutAssignmentMembers(previous),
          $.non_null_expression,
          alias($._predefined_annotated_name, $.identifier)
        ),

      binary_expression: ($, previous) => withTypeAngleOperators($, withExpressionOperands($, previous)),

      await_expression: ($, previous) => {
        previous = withExpressionOperands($, previous);
        const members = previous.content.content.members;
        const guardIndex = members.findIndex(
          (member) => member.type === 'SYMBOL' && member.name === '_await_operand_end'
        );
        if (guardIndex === -1) {
          throw new Error('JavaScript await_expression must have a bare _await_operand_end member');
        }
        return {
          ...previous,
          content: {
            ...previous.content,
            content: seq(...members.map((member, index) => (index === guardIndex ? optional(member) : member))),
          },
        };
      },

      primary_expression: ($) =>
        choice(
          $._type_arguments_target,
          alias($._argumentless_new_expression, $.new_expression),
          alias($._predefined_annotated_name, $.identifier)
        ),

      // The primary expressions that type arguments in an expression may follow: TypeScript gives the type arguments
      // after `new A` to the `new` (`new A<T>()`, `new new A<T>()`), so a `new` without arguments takes none.
      _type_arguments_target: ($) =>
        choice(
          ...expressionMembers($, dialect, javaScriptPrimaryExpressions(), ['_argumentless_new_expression']),
          $.non_null_expression
        ),

      _expression_reserved_identifier: () => expressionReservedIdentifier(),

      _extends_reserved_identifier: ($) => heritageRule($, expressionReservedIdentifier()),

      expression: ($, previous) => {
        const choices = [$.as_expression, $.satisfies_expression, $.instantiation_expression];
        const members = previous.members;

        if (dialect === 'typescript') {
          choices.push($.type_assertion, ...members);
        } else if (dialect === 'tsx') {
          choices.push(...members);
        } else {
          throw new Error(`Unknown dialect ${dialect}`);
        }

        return choice(...choices);
      },

      jsx_closing_element: ($) =>
        seq(
          '</',
          optional(field('name', choice(alias($._jsx_closing_recovery_identifier, $.identifier), $._jsx_element_name))),
          '>'
        ),

      _jsx_identifier: ($, previous) =>
        choice(
          previous,
          alias(
            choice(
              'in',
              'out',
              'abstract',
              'as',
              'satisfies',
              'is',
              'asserts',
              'bigint',
              $._contextual_type_identifier
            ),
            $.identifier
          )
        ),

      nested_identifier: ($) =>
        prec(
          'member',
          seq(
            field(
              'object',
              choice(
                reserved('properties', $.identifier),
                alias(
                  choice(
                    'out',
                    'abstract',
                    'as',
                    'satisfies',
                    'is',
                    'asserts',
                    'bigint',
                    $._contextual_type_identifier
                  ),
                  $.identifier
                ),
                alias($.nested_identifier, $.member_expression)
              )
            ),
            ...nestedIdentifierTail($)
          )
        ),

      _in_nested_identifier: ($) =>
        prec(
          'member',
          seq(
            field('object', choice(alias('in', $.identifier), alias($._in_nested_identifier, $.member_expression))),
            ...nestedIdentifierTail($)
          )
        ),

      _jsx_element_name: ($, previous) => choice(previous, alias($._in_nested_identifier, $.member_expression)),

      _jsx_start_opening_element: ($) =>
        seq(
          typeAngleOpening($),
          optional(
            seq(
              choice(
                field('name', choice($._jsx_identifier, $.jsx_namespace_name)),
                seq(
                  field(
                    'name',
                    choice(
                      $._jsx_identifier,
                      alias($.nested_identifier, $.member_expression),
                      alias($._in_nested_identifier, $.member_expression)
                    )
                  ),
                  field('type_arguments', optional($.type_arguments))
                )
              ),
              repeat(field('attribute', $._jsx_attribute))
            )
          )
        ),

      jsx_opening_element: ($) => prec.dynamic(-1, seq($._jsx_start_opening_element, '>')),

      jsx_self_closing_element: ($) => prec.dynamic(-1, seq($._jsx_start_opening_element, '/>')),

      export_specifier: ($) => {
        const name = choice($._module_export_name, alias('as', $.identifier));
        const specifier = seq(field('name', name), optional(seq('as', field('alias', name))));
        return choice(specifier, prec.dynamic(1, seq('type', specifier)));
      },

      _module_export_name: ($, previous) => choice(previous, alias('type', $.identifier)),

      _local_export_specifier: ($) => {
        const specifier = seq(
          field('name', choice($.identifier, alias('type', $.identifier), alias('as', $.identifier))),
          optional(seq('as', field('alias', choice($._module_export_name, alias('as', $.identifier)))))
        );
        return choice(specifier, prec.dynamic(1, seq('type', specifier)));
      },

      _import_identifier: ($) => choice($.identifier, alias('type', $.identifier)),

      import_specifier: ($) => {
        const name = choice($._import_identifier, alias('as', $.identifier));
        const specifier = choice(
          field('name', name),
          seq(field('name', choice($._module_export_name, alias('as', $.identifier))), 'as', field('alias', name))
        );
        return choice(specifier, prec.dynamic(1, seq('type', specifier)));
      },

      import_attribute: ($) => seq(choice('with', 'assert'), $.object),

      import_clause: ($) =>
        choice(
          $.namespace_import,
          $.named_imports,
          seq($._import_identifier, optional(seq(',', choice($.namespace_import, $.named_imports))))
        ),

      import_statement: ($) =>
        seq(
          'import',
          optional(choice('type', 'typeof')),
          choice(
            seq(field('import_clause', $.import_clause), $._from_clause),
            field('import_clause', $.import_require_clause),
            field('source', $.string)
          ),
          $._module_statement_end
        ),

      export_statement: ($) =>
        choice(
          field('declaration', alias($._decorated_export_declaration, $.declaration)),
          seq(
            'export',
            choice(
              seq(choice('*', $.namespace_export, $.export_clause), $._from_clause, $._module_statement_end),
              seq(alias($._local_export_clause, $.export_clause), optional($._line_break_before_from), $._semicolon)
            )
          ),
          seq(
            'export',
            choice(
              field('declaration', $.declaration),
              seq(
                alias($._export_default, 'default'),
                choice(
                  field('declaration', alias($._default_export_declaration, $.declaration)),
                  seq(field('value', $.expression), $._semicolon)
                )
              )
            )
          ),
          seq('export', field('declaration', alias($.global_declaration, $.internal_module))),
          seq(
            'export',
            'type',
            choice($.export_clause, '*', $.namespace_export),
            $._from_clause,
            $._module_statement_end
          ),
          seq(
            'export',
            'type',
            alias($._local_export_clause, $.export_clause),
            optional($._line_break_before_from),
            $._semicolon
          ),
          seq('export', '=', $.expression, $._semicolon),
          seq('export', 'as', 'namespace', $.identifier, $._semicolon)
        ),

      _decorated_export_declaration: ($) =>
        choice(
          alias($._decorated_export_class, $.class_declaration),
          alias($._decorated_export_abstract_class, $.abstract_class_declaration),
          alias($._decorated_export_ambient, $.ambient_declaration)
        ),

      _decorated_export_class: ($) => decoratedExportClass($, false),

      _decorated_export_abstract_class: ($) => decoratedExportClass($, true),

      _decorated_export_ambient: ($) => alias($._decorated_export_ambient_class_declaration, $.declaration),

      _decorated_export_ambient_class_declaration: ($) =>
        choice(
          alias($._decorated_export_ambient_class, $.class_declaration),
          alias($._decorated_export_ambient_abstract_class, $.abstract_class_declaration)
        ),

      _decorated_export_ambient_class: ($) => decoratedExportClass($, false, true),

      _decorated_export_ambient_abstract_class: ($) => decoratedExportClass($, true, true),

      _default_export_declaration: ($) =>
        choice(
          $.function_declaration,
          $.generator_function_declaration,
          $.function_signature,
          $.class_declaration,
          $.abstract_class_declaration,
          $.interface_declaration
        ),

      _using_declarator: ($) =>
        seq(
          field('name', $._lexical_binding_identifier),
          field('type', optional($.type_annotation)),
          optional($._initializer)
        ),

      // After a declaration keyword that may also be an identifier (`let`, `using`), the lexer reads `of`, `as`, and
      // `satisfies` as the keywords that could follow that identifier, and every declaration shares that lexer state.
      _binding_identifier: ($) => choice($.identifier, alias(choice('of', 'as', 'satisfies'), $.identifier)),

      _lexical_binding_identifier: ($) =>
        choice(reserved('lexical', $.identifier), alias(choice('of', 'as', 'satisfies'), $.identifier)),

      for_in_clause: ($) =>
        seq(
          '(',
          choice(
            seq(
              choice(
                field(
                  'left',
                  choice($._lhs_expression, alias($._parenthesized_simple_target, $.parenthesized_expression))
                ),
                seq(
                  field('kind', 'var'),
                  field('left', choice($._binding_identifier, $._destructuring_pattern)),
                  optional($._initializer)
                ),
                seq(
                  field('kind', choice('let', 'const')),
                  field('left', choice($._lexical_binding_identifier, $._destructuring_pattern))
                )
              ),
              field('operator', choice('in', 'of'))
            ),
            seq(
              choice(
                seq(field('kind', 'using'), choice($._resource_binding_start, $._plain_resource_for_of_context)),
                seq(field('kind', seq(alias($._await_keyword, 'await'), 'using')), $._resource_binding_start)
              ),
              field('left', $._lexical_binding_identifier),
              field('operator', 'of')
            )
          ),
          field('right', $._expressions),
          ')'
        ),

      // TypeScript parses a postfix `!` as part of a member access chain, so `new A!()` constructs `A!`.
      non_null_expression: ($) => prec('member', seq($.primary_expression, '!')),

      variable_declarator: ($) => variableDeclarator($, $._binding_identifier),

      _lexical_variable_declarator: ($) => variableDeclarator($, $._lexical_binding_identifier),

      _for_variable_declarator: ($) => variableDeclarator($, $._binding_identifier, false),

      _for_lexical_variable_declarator: ($) => variableDeclarator($, $._lexical_binding_identifier, false),

      method_signature: ($) => methodSignature($),

      ...methodTails(),

      abstract_method_signature: ($) =>
        seq(
          optional($.accessibility_modifier),
          'abstract',
          optional($.override_modifier),
          optional(choice('get', 'set', '*')),
          $._method_signature_tail
        ),

      parenthesized_expression: ($) =>
        seq('(', choice(seq($.expression, field('type', optional($.type_annotation))), $.sequence_expression), ')'),

      _formal_parameter: ($) => choice($.required_parameter, $.optional_parameter),

      function_signature: ($) =>
        functionContext((async) =>
          seq(
            choice(
              seq(
                $._default_declaration_start,
                ...(async ? [alias($._async_keyword, 'async')] : []),
                'function',
                field('name', optional($.identifier))
              ),
              seq(
                ...(async ? [alias($._async_keyword, 'async')] : []),
                choice('function', alias($._declaration_function_keyword, 'function')),
                field('name', $.identifier)
              )
            ),
            $[async ? '_async_function_signature_start' : '_function_signature_start'],
            $._call_signature,
            $._function_signature_end,
            choice($._semicolon, $._function_signature_automatic_semicolon)
          )
        ),

      decorator: ($) =>
        seq(
          '@',
          choice(
            $.identifier,
            alias($.decorator_member_expression, $.member_expression),
            alias($.decorator_call_expression, $.call_expression),
            alias($.decorator_parenthesized_expression, $.parenthesized_expression)
          )
        ),

      decorator_call_expression: ($) =>
        prec(
          'call',
          seq(
            field(
              'function',
              choice(
                $.identifier,
                alias($.decorator_member_expression, $.member_expression),
                alias($.decorator_parenthesized_expression, $.parenthesized_expression)
              )
            ),
            optional(field('type_arguments', $.type_arguments)),
            field('arguments', $.arguments)
          )
        ),

      decorator_parenthesized_expression: ($) => seq('(', $._expressions, ')'),

      // A class body opens with the token of a statement block's `{`, which error recovery may otherwise read for it: in
      // `class C implements I<T {}`, the `{` then closes the type arguments and opens the body.
      class_body: ($) =>
        seq(
          token(prec(1, '{')),
          repeat(
            choice(
              seq(alias($._class_method_definition, $.method_definition), optional($._semicolon)),
              // As it happens for functions, the semicolon insertion should not
              // happen if a block follows the closing paren, because then it's a
              // *definition*, not a declaration. Example:
              //     public foo()
              //     { <--- this brace made the method signature become a definition
              //     }
              // The same rule applies for functions and that's why we use
              // "_function_signature_automatic_semicolon".
              seq($.method_signature, choice($._function_signature_automatic_semicolon, ',')),
              $.class_static_block,
              seq(
                choice(
                  $.abstract_method_signature,
                  alias($._class_index_signature, $.index_signature),
                  $.method_signature,
                  $.field_definition
                ),
                choice($._semicolon, ',')
              ),
              ';'
            )
          ),
          '}'
        ),

      _class_method_definition: ($) => methodDefinition($, repeat(field('decorator', $.decorator))),

      method_definition: ($) => methodDefinition($),

      statement: ($, previous) => choice(previous, alias($.global_declaration, $.internal_module)),

      declaration: ($, previous) =>
        choice(
          previous,
          $.function_signature,
          $.abstract_class_declaration,
          $.module,
          prec('declaration', $.internal_module),
          $.type_alias_declaration,
          $.enum_declaration,
          $.interface_declaration,
          $.import_alias,
          $.ambient_declaration
        ),

      type_assertion: ($) =>
        prec.left('unary', seq(alias($._assertion_type_arguments, $.type_arguments), $.expression)),

      as_expression: ($) =>
        prec.left(
          'binary',
          seq(
            $.expression,
            'as',
            $._assertion_language_begin,
            choice(
              seq(alias($._as_const_assertion_type, $.type), $._qualified_const_assertion_end),
              seq(ordinaryAssertionType($), $._qualified_const_assertion_end),
              prec.dynamic(
                DYNAMIC_PRECEDENCE.QUALIFIED_ASSERTION_TYPE,
                seq(alias($._qualified_const_assertion_type, $.type), $._qualified_const_assertion_end)
              )
            ),
            $._assertion_language_end,
            optional($._type_assertion_context)
          )
        ),

      _as_type: ($) =>
        choice(alias($._as_primary_type, $.primary_type), alias($._const_assertion_readonly_type, $.readonly_type)),
      _as_const_assertion_type: ($) => alias($._as_const_assertion_primary_type, $.primary_type),
      _as_const_assertion_primary_type: ($) => alias($._as_const_assertion, 'const'),
      _as_function_type: ($) =>
        choice(alias($._as_arrow_function_type, $.function_type), alias($._as_constructor_type, $.constructor_type)),
      _as_formal_parameters: ($) => assertionFormalParameters($),
      _as_required_array_parameter: ($) => requiredParameter($, $._as_modifier_array_parameter_name),
      _as_optional_array_parameter: ($) => optionalParameter($, $._as_modifier_array_parameter_name),
      _as_modifier_array_parameter_name: ($) =>
        seq(
          repeat(field('decorator', $.decorator)),
          choice(
            seq($.accessibility_modifier, optional($.override_modifier), optional('readonly')),
            seq($.override_modifier, optional('readonly')),
            'readonly'
          ),
          choice($._const_assertion_type_suffix, $._as_parameter_array_start),
          field('pattern', alias($._non_rest_pattern, $.pattern))
        ),
      _as_arrow_function_type: ($) =>
        functionType($, {
          type: assertionType($),
          predicate: choice(
            alias($._as_type_predicate, $.type_predicate),
            alias($._as_this_type_predicate, $.type_predicate)
          ),
          asserts: alias($._as_asserts_type, $.asserts),
          parameters: assertionFunctionParameters($),
          end: $._qualified_const_assertion_end,
        }),
      _as_constructor_type: ($) =>
        constructorType($, {
          start: $._as_constructor_type_start,
          type: assertionType($),
          predicate: choice(
            alias($._as_type_predicate, $.type_predicate),
            alias($._as_this_type_predicate, $.type_predicate)
          ),
          asserts: alias($._as_asserts_type, $.asserts),
          parameters: assertionFunctionParameters($),
          end: $._qualified_const_assertion_end,
        }),
      _as_type_predicate: ($) =>
        seq(
          $._as_type_predicate_start,
          typePredicate(
            $,
            assertionType($),
            reserved('assertion_bindings', $.identifier),
            $._assertion_binding_identifier_start,
            false
          )
        ),
      _as_asserts_predicate: ($) =>
        seq(
          $._as_asserts_predicate_start,
          typePredicate(
            $,
            assertionType($),
            reserved('assertion_bindings', $.identifier),
            $._assertion_binding_identifier_start
          )
        ),
      _as_bare_asserts_type: ($) =>
        seq(
          $._as_asserts_start,
          assertsType($, false, reserved('assertion_bindings', $.identifier), $._assertion_binding_identifier_start)
        ),
      _as_postfix_asserts_type: ($) =>
        seq(
          $._as_asserts_start,
          'asserts',
          alias($._as_non_postfix_asserts_predicate, $.type_predicate),
          choice($._const_assertion_type_suffix, $._const_assertion_non_nullable_suffix)
        ),
      _as_non_postfix_asserts_predicate: ($) =>
        seq(
          $._as_asserts_predicate_start,
          typePredicate(
            $,
            nonPostfixAssertionType($),
            reserved('assertion_bindings', $.identifier),
            $._assertion_binding_identifier_start
          )
        ),
      _as_this_type_predicate: ($) => assertionThisTypePredicate($, assertionType($)),
      _as_postfix_this_type_predicate: ($) =>
        seq(
          assertionThisTypePredicate($, nonPostfixAssertionType($)),
          choice($._const_assertion_type_suffix, $._const_assertion_non_nullable_suffix)
        ),
      _as_asserts_type: ($) => seq($._as_asserts_start, 'asserts', alias($._as_asserts_predicate, $.type_predicate)),

      _as_infer_type: ($) =>
        choice(
          seq('infer', $._infer_type_identifier),
          prec.right(
            seq('infer', $._infer_type_identifier, 'extends', assertionConstraintType($), $._as_infer_constraint_end)
          )
        ),
      _as_primary_type: ($) => choice(...ordinaryAssertionPrimaryTypes($)),
      _as_parenthesized_type: ($) =>
        seq('(', ordinaryAssertionType($), $._as_parenthesized_type_boundary, ')', $._as_parenthesized_type_end),
      _as_primitive_type_name: ($) => primitiveQualifiedTypeName($, false),
      _as_primitive_generic_name: ($) => primitiveQualifiedTypeName($, true),
      _as_primitive_generic_type: ($) =>
        prec(
          'call',
          seq(
            field('name', alias($._as_primitive_generic_name, $.nested_type_identifier)),
            field('type_arguments', $.type_arguments)
          )
        ),
      _as_primitive_nested_identifier: ($) =>
        assertionNestedIdentifier(
          $,
          alias(primitiveNamespaceWords($), $.identifier),
          $._as_primitive_nested_identifier
        ),

      _as_generic_type: ($) =>
        prec(
          'call',
          seq(
            genericTypeName(
              $,
              $._as_type_identifier_before_angle,
              $._as_generic_import_member,
              $._as_type_reference_start
            ),
            field('type_arguments', $.type_arguments)
          )
        ),
      _as_non_array_generic_type: ($) =>
        prec(
          'call',
          seq(
            genericTypeName(
              $,
              $._as_non_array_type_identifier_before_angle,
              $._as_generic_import_member,
              $._as_non_array_type_reference_start
            ),
            field('type_arguments', $.type_arguments)
          )
        ),
      _as_nested_type_identifier: ($) => seq($._as_type_reference_start, nestedTypeIdentifier($, false)),
      _as_non_array_nested_type_identifier: ($) =>
        seq($._as_non_array_type_reference_start, nestedTypeIdentifier($, false)),
      _as_type_query: ($) =>
        prec.right(
          seq(
            'typeof',
            $._as_query_root_start,
            choice(
              seq(assertionQueryName($), $._as_query_name_end),
              seq(alias($._as_import_call, $.call_expression), $._as_query_name_end),
              seq(alias($._as_import_member, $.member_expression), $._as_query_name_end),
              alias($._typed_import_type, $.call_expression),
              alias($._as_type_query_instantiation, $.instantiation_expression),
              alias($._as_import_query_instantiation, $.instantiation_expression)
            )
          )
        ),
      _as_type_query_member: ($) =>
        seq(
          assertionQueryName($, 'object'),
          '.',
          $._as_query_name_end,
          field('property', reserved('properties', alias($.identifier, $.property_identifier)))
        ),
      _as_type_query_instantiation: ($) =>
        seq(
          assertionQueryName($, 'function'),
          $._as_query_type_arguments_start,
          field('type_arguments', alias($._unprefixed_type_arguments, $.type_arguments))
        ),
      _as_import_call: ($) => seq(field('function', $.import), field('arguments', $.arguments)),
      _as_import_query_instantiation: ($) =>
        seq(
          field('function', alias($._as_generic_import_member, $.member_expression)),
          field('type_arguments', alias($._unprefixed_type_arguments, $.type_arguments))
        ),
      _as_import_member: ($) => assertionImportMember($, false),
      _as_generic_import_member: ($) => assertionImportMember($, true),
      _as_union_type: ($) => binaryType($, '|', alias($._as_type, $.type), $._as_compound_type_operand_start),
      _as_intersection_type: ($) =>
        binaryType($, '&', alias($._as_type, $.type), $._as_intersection_type_operand_start),
      _as_conditional_type: ($) =>
        assertionConditionalType($, alias($._as_type, $.type), {
          right: ordinaryAssertionConstraintType($),
          consequence: ordinaryAssertionType($),
          alternative: ordinaryAssertionType($),
        }),

      _as_constraint_type: ($) =>
        choice(
          alias($._as_constraint_primary_type, $.primary_type),
          alias($._const_assertion_constraint_readonly_type, $.readonly_type)
        ),
      _as_constraint_primary_type: ($) => choice(...ordinaryAssertionPrimaryTypes($, true)),
      _as_identifier: ($) =>
        alias(
          choice(
            $._as_type_identifier,
            $._as_reserved_type_identifier,
            $._as_public_identifier,
            $._as_private_identifier,
            $._as_protected_identifier,
            $._as_override_identifier
          ),
          $.type_identifier
        ),
      _as_non_array_identifier: ($) => alias($._as_non_array_type_identifier, $.type_identifier),
      _as_constraint_union_type: ($) =>
        binaryType($, '|', alias($._as_constraint_type, $.type), $._as_compound_type_operand_start),
      _as_constraint_intersection_type: ($) =>
        binaryType($, '&', alias($._as_constraint_type, $.type), $._as_intersection_type_operand_start),
      _qualified_const_assertion_type: ($) =>
        choice(
          alias($._const_assertion_primary_type, $.primary_type),
          alias($._const_assertion_readonly_type, $.readonly_type),
          alias($._as_infer_type, $.infer_type)
        ),
      _const_assertion_primary_type: ($) =>
        choice(
          ...constAssertionPostfixTypes($),
          ...constAssertionPrefixTypes($),
          alias($._const_assertion_union_type, $.union_type),
          alias($._const_assertion_intersection_type, $.intersection_type),
          alias($._const_assertion_conditional_type, $.conditional_type)
        ),

      _const_assertion_postfix_type: ($) => choice(...constAssertionPostfixTypes($)),

      _const_assertion_array_type: ($) =>
        seq(alias($._const_assertion_postfix_type, $.primary_type), $._const_assertion_type_suffix, '[', ']'),

      _const_assertion_lookup_type: ($) =>
        seq(
          alias($._const_assertion_postfix_type, $.primary_type),
          $._const_assertion_type_suffix,
          '[',
          $._as_lookup_index_start,
          assertionType($),
          $._as_lookup_type_boundary,
          ']'
        ),

      _const_assertion_union_type: ($) => assertionBinaryType($, '|'),

      _const_assertion_intersection_type: ($) => assertionBinaryType($, '&'),

      _const_assertion_conditional_type: ($) => constAssertionConditionalType($),

      _const_assertion_parenthesized_type: ($) =>
        seq('(', alias($._qualified_const_assertion_type, $.type), $._as_parenthesized_type_boundary, ')'),

      non_nullable_type: ($) =>
        prec.left(
          'member',
          seq(
            alias($._const_assertion_constraint_postfix_type, $.primary_type),
            $._const_assertion_non_nullable_suffix,
            '!',
            $._typescript_type_operator
          )
        ),

      _const_assertion_predefined_type: () =>
        choice(...PREDEFINED_TYPE_NAMES, 'void', alias(seq('unique', 'symbol'), 'unique symbol')),

      _const_assertion_postfix_prefix_non_nullable_type: ($) =>
        prec.right(seq('!', $._typescript_type_operator, alias($._const_assertion_non_array_type, $.primary_type))),
      _const_assertion_non_postfix_prefix_non_nullable_type: ($) =>
        prec.right(
          seq(
            '!',
            $._typescript_type_operator,
            alias($._const_assertion_non_postfix_non_array_type, $.primary_type),
            $._qualified_const_assertion_end
          )
        ),
      _const_assertion_non_postfix_non_array_type: ($) =>
        choice(
          alias($._const_assertion_non_postfix_prefix_non_nullable_type, $.non_nullable_type),
          alias($._const_assertion_nullable_type, $.flow_maybe_type),
          alias($._as_this_type_predicate, $.type_predicate),
          alias($._as_asserts_type, $.asserts)
        ),
      _const_assertion_non_array_type: ($) =>
        choice(
          ...assertionPostfixTypes($, true),
          alias($._as_bare_asserts_type, $.asserts),
          alias($._as_postfix_asserts_type, $.asserts),
          alias($._as_postfix_this_type_predicate, $.type_predicate),
          alias($._as_postfix_nullable_type, $.flow_maybe_type),
          alias($._as_const_type, $.type_identifier),
          $.jsdoc_unknown_type,
          alias($._const_assertion_unqualified_generic_type, $.generic_type),
          alias($._const_assertion_type_name, $.nested_type_identifier),
          alias($._const_assertion_generic_type, $.generic_type),
          alias($._const_assertion_parenthesized_type, $.parenthesized_type),
          alias($._const_assertion_postfix_prefix_non_nullable_type, $.non_nullable_type)
        ),
      jsdoc_unknown_type: ($) => seq('?', $._jsdoc_unknown_type_end),
      _as_postfix_nullable_type: ($) =>
        seq(
          '?',
          $._nullable_type_start,
          nonPostfixAssertionType($),
          choice($._const_assertion_type_suffix, $._const_assertion_non_nullable_suffix)
        ),

      _const_assertion_index_type_query: ($) =>
        prec.right(
          seq(
            'keyof',
            typeOperatorOperand(
              $,
              $._const_assertion_operator_operand,
              $._const_assertion_readonly_type,
              $._as_infer_type
            )
          )
        ),

      _const_assertion_operator_operand: ($) =>
        choice(...ordinaryAssertionPostfixTypes($), ...constAssertionPostfixTypes($), ...constAssertionPrefixTypes($)),
      _const_assertion_readonly_type: ($) =>
        prec.right(seq('readonly', alias($._const_assertion_readonly_operand, $.type))),
      _const_assertion_readonly_operand: ($) =>
        typeOperatorOperand($, $._const_assertion_operator_operand, $._const_assertion_readonly_type, $._as_infer_type),

      _const_assertion_unique_type: ($) => assertionUniqueType($, $._const_assertion_readonly_operand),

      _const_assertion_nullable_type: ($) =>
        prec.right(seq('?', $._nullable_type_start, assertionType($), $._qualified_const_assertion_end)),

      _const_assertion_constraint_scoped_type: ($) =>
        choice(
          alias($._const_assertion_constraint_scoped_primary_type, $.primary_type),
          alias($._const_assertion_constraint_readonly_type, $.readonly_type),
          alias($._const_assertion_constraint_infer_type, $.infer_type)
        ),
      _const_assertion_constraint_scoped_primary_type: ($) =>
        choice(
          ...constAssertionPostfixTypes($),
          ...constraintPrefixTypes($),
          alias($._const_assertion_constraint_scoped_union_type, $.union_type),
          alias($._const_assertion_constraint_scoped_intersection_type, $.intersection_type)
        ),
      _const_assertion_constraint_scoped_union_type: ($) => constraintBinaryType($, '|'),
      _const_assertion_constraint_scoped_intersection_type: ($) => constraintBinaryType($, '&'),

      _const_assertion_constraint_type: ($) =>
        choice(
          alias($._const_assertion_constraint_primary_type, $.primary_type),
          alias($._const_assertion_constraint_readonly_type, $.readonly_type),
          alias($._const_assertion_constraint_infer_type, $.infer_type)
        ),

      _as_non_postfix_function_type: ($) =>
        choice(
          alias($._as_non_postfix_arrow_function_type, $.function_type),
          alias($._as_non_postfix_constructor_type, $.constructor_type)
        ),
      _as_non_postfix_arrow_function_type: ($) =>
        functionType($, {
          type: nonPostfixAssertionType($),
          predicate: alias($._as_non_postfix_type_predicate, $.type_predicate),
          asserts: false,
          parameters: assertionFunctionParameters($),
          end: choice($._qualified_const_assertion_end, $._non_postfix_type_suffix_end),
        }),
      _as_non_postfix_constructor_type: ($) =>
        constructorType($, {
          start: $._as_constructor_type_start,
          type: nonPostfixAssertionType($),
          predicate: alias($._as_non_postfix_type_predicate, $.type_predicate),
          parameters: assertionFunctionParameters($),
          end: choice($._qualified_const_assertion_end, $._non_postfix_type_suffix_end),
        }),
      _as_non_postfix_type_predicate: ($) =>
        seq(
          $._as_type_predicate_start,
          typePredicate(
            $,
            nonPostfixAssertionType($),
            reserved('assertion_bindings', $.identifier),
            $._assertion_binding_identifier_start,
            false
          )
        ),
      _as_non_postfix_type: ($) =>
        choice(
          alias($._as_non_postfix_primary_type, $.primary_type),
          alias($._as_non_postfix_readonly_type, $.readonly_type),
          alias($._as_non_postfix_infer_type, $.infer_type)
        ),
      _as_non_postfix_primary_type: ($) =>
        choice(
          alias($._as_non_postfix_union_type, $.union_type),
          alias($._as_non_postfix_intersection_type, $.intersection_type),
          alias($._as_non_postfix_index_type_query, $.index_type_query),
          alias($._as_non_postfix_unique_type, $.unique_type),
          alias($._as_non_postfix_conditional_type, $.conditional_type)
        ),
      _as_non_postfix_infer_type: ($) =>
        choice(
          seq('infer', $._infer_type_identifier),
          prec.right(
            seq(
              'infer',
              $._infer_type_identifier,
              'extends',
              nonPostfixConstraintType($),
              choice($._as_infer_constraint_end, $._non_postfix_type_suffix_end)
            )
          )
        ),
      _as_non_postfix_readonly_type: ($) =>
        prec.right(seq('readonly', alias($._as_non_postfix_readonly_operand, $.type))),
      _as_non_postfix_readonly_operand: ($) => nonPostfixOperatorOperand($),
      _as_non_postfix_operator_primary_type: ($) =>
        choice(
          alias($._as_non_postfix_index_type_query, $.index_type_query),
          alias($._as_non_postfix_unique_type, $.unique_type)
        ),
      _as_non_postfix_union_type: ($) =>
        nonPostfixConstraintBinaryType($, '|', $._as_non_postfix_type, assertionOperand($)),
      _as_non_postfix_intersection_type: ($) =>
        nonPostfixConstraintBinaryType($, '&', $._as_non_postfix_type, assertionOperand($)),
      _as_non_postfix_index_type_query: ($) => prec.right(seq('keyof', nonPostfixOperatorOperand($))),
      _as_non_postfix_unique_type: ($) => assertionUniqueType($, $._as_non_postfix_readonly_operand),
      _as_non_postfix_conditional_type: ($) => nonPostfixConditionalType($),

      _const_assertion_non_postfix_constraint_type: ($) =>
        choice(
          alias($._const_assertion_non_postfix_constraint_primary_type, $.primary_type),
          alias($._const_assertion_non_postfix_constraint_readonly_type, $.readonly_type),
          alias($._const_assertion_non_postfix_constraint_infer_type, $.infer_type)
        ),
      _const_assertion_non_postfix_constraint_primary_type: ($) =>
        choice(
          alias($._const_assertion_non_postfix_constraint_union_type, $.union_type),
          alias($._const_assertion_non_postfix_constraint_intersection_type, $.intersection_type),
          alias($._const_assertion_non_postfix_constraint_index_type_query, $.index_type_query),
          alias($._const_assertion_non_postfix_constraint_unique_type, $.unique_type)
        ),
      _const_assertion_non_postfix_constraint_infer_type: ($) =>
        choice(
          seq('infer', $._infer_type_identifier, $._nonconditional_infer_name_end),
          prec.right(seq('infer', $._infer_type_identifier, 'extends', nonPostfixConstraintType($)))
        ),
      _const_assertion_non_postfix_constraint_union_type: ($) => nonPostfixConstraintBinaryType($, '|'),
      _const_assertion_non_postfix_constraint_intersection_type: ($) => nonPostfixConstraintBinaryType($, '&'),
      _const_assertion_non_postfix_constraint_readonly_type: ($) =>
        prec.right(seq('readonly', alias($._const_assertion_non_postfix_constraint_readonly_operand, $.type))),
      _const_assertion_non_postfix_constraint_readonly_operand: ($) => nonPostfixConstraintOperatorOperand($),
      _const_assertion_non_postfix_constraint_operator_primary_type: ($) =>
        choice(
          alias($._const_assertion_non_postfix_constraint_index_type_query, $.index_type_query),
          alias($._const_assertion_non_postfix_constraint_unique_type, $.unique_type)
        ),
      _const_assertion_non_postfix_constraint_index_type_query: ($) =>
        prec.right(seq('keyof', nonPostfixConstraintOperatorOperand($))),
      _const_assertion_non_postfix_constraint_unique_type: ($) =>
        assertionUniqueType($, $._const_assertion_non_postfix_constraint_readonly_operand),
      _infer_type_identifier: ($) =>
        seq(
          $._assertion_binding_identifier_start,
          alias(reserved('assertion_bindings', $.identifier), $.type_identifier)
        ),

      _const_assertion_constraint_primary_type: ($) =>
        choice(
          alias($._const_assertion_non_postfix_prefix_non_nullable_type, $.non_nullable_type),
          $.predefined_type,
          alias($._const_assertion_constraint_unique_type, $.unique_type),
          alias($._const_assertion_nullable_type, $.flow_maybe_type),
          ...ordinaryAssertionPostfixTypes($),
          ...constAssertionPostfixTypes($),
          alias($._const_assertion_constraint_union_type, $.union_type),
          alias($._const_assertion_constraint_intersection_type, $.intersection_type),
          alias($._const_assertion_constraint_index_type_query, $.index_type_query)
        ),

      _const_assertion_constraint_postfix_type: ($) =>
        choice(...ordinaryAssertionPostfixTypes($), ...constAssertionPostfixTypes($)),

      _ordinary_assertion_postfix_type: ($) => choice(...ordinaryAssertionPostfixTypes($)),
      _ordinary_assertion_array_type: ($) =>
        seq(alias($._ordinary_assertion_postfix_type, $.primary_type), $._const_assertion_type_suffix, '[', ']'),
      _ordinary_assertion_lookup_type: ($) =>
        seq(
          alias($._ordinary_assertion_postfix_type, $.primary_type),
          $._const_assertion_type_suffix,
          '[',
          $._as_lookup_index_start,
          assertionType($),
          $._as_lookup_type_boundary,
          ']'
        ),

      _const_assertion_constraint_union_type: ($) =>
        binaryType($, '|', alias($._const_assertion_constraint_type, $.type), $._as_compound_type_operand_start),
      _const_assertion_constraint_intersection_type: ($) =>
        binaryType($, '&', alias($._const_assertion_constraint_type, $.type), $._as_intersection_type_operand_start),
      _const_assertion_constraint_index_type_query: ($) =>
        prec.right(
          seq(
            'keyof',
            typeOperatorOperand(
              $,
              $._const_assertion_constraint_operator_operand,
              $._const_assertion_constraint_readonly_type,
              $._const_assertion_constraint_infer_type
            )
          )
        ),
      _const_assertion_constraint_unique_type: ($) =>
        assertionUniqueType($, $._const_assertion_constraint_readonly_operand),
      _const_assertion_constraint_operator_operand: ($) =>
        choice(...ordinaryAssertionPostfixTypes($), ...constAssertionPostfixTypes($), ...constraintPrefixTypes($)),
      _const_assertion_constraint_readonly_type: ($) =>
        prec.right(seq('readonly', alias($._const_assertion_constraint_readonly_operand, $.type))),
      _const_assertion_constraint_readonly_operand: ($) =>
        typeOperatorOperand(
          $,
          $._const_assertion_constraint_operator_operand,
          $._const_assertion_constraint_readonly_type,
          $._const_assertion_constraint_infer_type
        ),
      _const_assertion_constraint_infer_type: ($) =>
        choice(
          seq('infer', $._infer_type_identifier, $._nonconditional_infer_name_end),
          prec.right(seq('infer', $._infer_type_identifier, 'extends', assertionConstraintType($)))
        ),
      _const_assertion_unqualified_generic_type: ($) =>
        prec(
          'call',
          seq(field('name', alias($._const_generic_name, $.type_identifier)), field('type_arguments', $.type_arguments))
        ),

      _const_assertion_generic_type: ($) =>
        prec(
          'call',
          seq(
            field('name', alias($._const_assertion_generic_name, $.nested_type_identifier)),
            field('type_arguments', $.type_arguments)
          )
        ),

      _const_assertion_type_name: ($) =>
        prec('member', seq(constAssertionTypeName($, false), $._const_assertion_name_end)),

      _const_assertion_generic_name: ($) => constAssertionTypeName($, true),

      _const_assertion_nested_identifier: ($) =>
        assertionNestedIdentifier(
          $,
          alias($._as_const_qualified_name, $.identifier),
          $._const_assertion_nested_identifier
        ),

      satisfies_expression: ($) =>
        prec.left('binary', seq($.expression, 'satisfies', $.type, optional($._type_assertion_context))),

      instantiation_expression: ($) => instantiationExpression($, $._type_arguments_target),

      class_heritage: ($) => choice(seq($.extends_clause, optional($.implements_clause)), $.implements_clause),

      import_require_clause: ($) => seq($.identifier, '=', 'require', '(', field('source', $.string), ')'),

      extends_clause: ($) => seq('extends', commaSep1($._extends_clause_single), $._class_extends_end),

      _unfinished_extends_clause: ($) =>
        seq('extends', commaSep1($._extends_clause_single), $._unfinished_class_extends_opening),

      _unfinished_class_heritage: ($) => alias($._unfinished_extends_clause, $.extends_clause),

      _class_heritage_and_body: ($) =>
        choice(
          seq(optional($.class_heritage), field('body', $.class_body)),
          // The unfinished opener commits before a declaration, so recovery inserts a missing body at the boundary.
          seq(alias($._unfinished_class_heritage, $.class_heritage), field('body', alias('>', $.class_body)))
        ),

      _extends_clause_single: ($) =>
        prec(
          'extends',
          choice(
            field('value', alias($._extends_expression, $.expression)),
            prec.dynamic(
              DYNAMIC_PRECEDENCE.EXTENDS_TYPE_ARGUMENTS,
              seq(field('value', alias($._extends_expression, $.expression)), field('type_arguments', $.type_arguments))
            )
          )
        ),

      _extends_expression: ($) =>
        choice(
          alias($._extends_primary, $.primary_expression),
          alias($._extends_instantiation, $.instantiation_expression)
        ),

      _extends_primary: ($) => choice($._extends_target, alias($._extends_argumentless_new, $.new_expression)),

      _extends_target: ($) =>
        heritageRule(
          $,
          choice(
            ...expressionMembers($, dialect, javaScriptPrimaryExpressions(), [
              '_argumentless_new_expression',
              'arrow_function',
              '_jsx_element',
            ]),
            $.non_null_expression
          )
        ),

      _extends_call: ($) => heritageRule($, heritageCallExpression($)),

      _extends_member: ($) => heritageRule($, memberExpression($)),

      _extends_subscript: ($) => heritageRule($, subscriptExpression($, $.primary_expression)),

      _extends_new: ($) => heritageRule($, heritageNewExpression($)),

      _extends_argumentless_new: ($) => heritageRule($, heritageArgumentlessNewExpression($)),

      _extends_instantiation: ($) => heritageRule($, instantiationExpression($, $._type_arguments_target)),

      _extends_non_null: ($) => heritageRule($, prec('member', seq($.primary_expression, '!'))),

      implements_clause: ($) =>
        seq(
          'implements',
          commaSep1(
            seq(
              $._heritage_type_start,
              choice(
                seq($.type, $._heritage_type_end),
                seq(alias($._implements_keyword_qualified_type, $.type), $._heritage_type_end),
                seq(alias($._implements_keyword_bare_type, $.type), $._heritage_type_end),
                alias($._implements_keyword_type, $.type)
              )
            )
          )
        ),

      _implements_keyword_type: ($) => alias($._implements_keyword_primary_type, $.primary_type),

      _implements_keyword_primary_type: ($) => alias($._implements_keyword_generic_type, $.generic_type),

      _implements_keyword_qualified_type: ($) => alias($._implements_keyword_qualified_primary_type, $.primary_type),

      _implements_keyword_qualified_primary_type: ($) =>
        choice(
          alias($._implements_keyword_qualified_name, $.nested_type_identifier),
          alias($._implements_keyword_qualified_generic_type, $.generic_type)
        ),

      _implements_keyword_qualified_name: ($) =>
        prec(
          'member',
          seq(
            field(
              'module',
              choice(
                alias(choice(...IMPLEMENTS_TYPE_OPERATOR_NAMES), $.identifier),
                alias($._implements_keyword_qualified_module, $.nested_identifier)
              )
            ),
            '.',
            field('name', qualifiedTypeName($))
          )
        ),

      _implements_keyword_qualified_module: ($) =>
        prec(
          'member',
          seq(
            field(
              'object',
              choice(
                alias(choice(...IMPLEMENTS_TYPE_OPERATOR_NAMES), $.identifier),
                alias($._implements_keyword_qualified_module, $.member_expression)
              )
            ),
            ...nestedIdentifierTail($)
          )
        ),

      _implements_keyword_qualified_generic_type: ($) =>
        prec(
          'call',
          seq(
            field('name', alias($._implements_keyword_qualified_name, $.nested_type_identifier)),
            field('type_arguments', $.type_arguments)
          )
        ),
      _implements_keyword_bare_type: ($) => alias($._implements_keyword_bare_primary_type, $.primary_type),

      _implements_keyword_bare_primary_type: ($) =>
        alias(choice('keyof', 'readonly', 'unique', 'infer'), $.type_identifier),

      _implements_keyword_generic_type: ($) =>
        prec(
          'call',
          seq(
            field(
              'name',
              alias(
                choice(
                  'any',
                  'number',
                  'boolean',
                  'string',
                  'symbol',
                  'bigint',
                  'unknown',
                  'never',
                  'object',
                  $.this,
                  'import',
                  $.true,
                  $.false,
                  $.null,
                  $.undefined,
                  'keyof',
                  'readonly',
                  'unique',
                  'infer'
                ),
                $.type_identifier
              )
            ),
            choice(
              seq(field('type_arguments', $.type_arguments), $._heritage_type_end),
              prec.dynamic(-1, field('type_arguments', alias($._implements_keyword_arguments, $.type_arguments)))
            )
          )
        ),

      _implements_keyword_arguments: ($) =>
        seq(guardedTypeArgumentOpening($), guardedTypeArgumentList($), $._keyword_heritage_arguments_end, '>'),

      ambient_declaration: ($) =>
        seq(
          'declare',
          choice(
            $.declaration,
            seq(alias($._global_declaration_start, 'global'), choice($.statement_block, $._global_declaration_end)),
            seq('module', '.', alias($.identifier, $.property_identifier), ':', $.type, $._semicolon)
          )
        ),

      class: ($) =>
        prec(
          'literal',
          seq(
            repeat(field('decorator', $.decorator)),
            'class',
            field('name', optional($._type_identifier)),
            field('type_parameters', optional($.type_parameters)),
            optional($.class_heritage),
            field('body', $.class_body)
          )
        ),

      abstract_class_declaration: ($) =>
        prec(
          'declaration',
          seq(
            choice(
              seq(
                $._default_declaration_start,
                repeat(field('decorator', $.decorator)),
                'abstract',
                'class',
                field('name', optional($._type_identifier))
              ),
              seq(repeat(field('decorator', $.decorator)), 'abstract', 'class', field('name', $._type_identifier))
            ),
            field('type_parameters', optional($.type_parameters)),
            $._class_heritage_and_body
          )
        ),

      class_declaration: ($) =>
        prec.left(
          'declaration',
          seq(
            choice(
              seq(
                $._default_declaration_start,
                repeat(field('decorator', $.decorator)),
                'class',
                field('name', optional($._type_identifier))
              ),
              seq(
                repeat(field('decorator', $.decorator)),
                choice('class', alias($._declaration_class_keyword, 'class')),
                field('name', $._type_identifier)
              )
            ),
            field('type_parameters', optional($.type_parameters)),
            $._class_heritage_and_body,
            optional($._automatic_semicolon)
          )
        ),

      module: ($) => seq('module', $._module),

      internal_module: ($) => prec.dynamic(1, seq('namespace', $._module)),

      global_declaration: ($) =>
        seq(
          field('name', alias($._global_declaration_start, $.identifier)),
          choice(field('body', $.statement_block), $._global_declaration_end)
        ),

      _module: ($) =>
        prec.right(
          seq(
            field(
              'name',
              choice(
                $.string,
                reserved('properties', $.identifier),
                alias(
                  choice(
                    'out',
                    'abstract',
                    'as',
                    'satisfies',
                    'is',
                    'asserts',
                    'bigint',
                    $._contextual_type_identifier
                  ),
                  $.identifier
                ),
                $.nested_identifier
              )
            ),
            field('body', optional($.statement_block))
          )
        ),

      import_alias: ($) =>
        seq(
          'import',
          $.identifier,
          '=',
          choice(
            $.identifier,
            alias(
              choice('out', 'abstract', 'as', 'satisfies', 'is', 'asserts', 'bigint', $._contextual_type_identifier),
              $.identifier
            ),
            $.nested_identifier
          ),
          $._semicolon
        ),

      nested_type_identifier: ($) => nestedTypeIdentifier($, false),

      interface_declaration: ($) =>
        seq(
          'interface',
          field('name', $._type_identifier),
          field('type_parameters', optional($.type_parameters)),
          optional($.extends_type_clause),
          field('body', alias($.object_type, $.interface_body))
        ),

      extends_type_clause: ($) =>
        seq(
          'extends',
          commaSep1(
            field(
              'type',
              choice(
                $._type_identifier,
                alias(
                  choice('abstract', 'as', 'satisfies', 'bigint', $._contextual_type_identifier),
                  $.type_identifier
                ),
                $.nested_type_identifier,
                alias($._heritage_generic_type, $.generic_type)
              )
            )
          )
        ),

      enum_declaration: ($) => seq(optional('const'), 'enum', field('name', $.identifier), field('body', $.enum_body)),

      enum_body: ($) =>
        seq(
          '{',
          optional(seq(sepBy1(',', choice(field('name', $._property_name), $.enum_assignment)), optional(','))),
          '}'
        ),

      enum_assignment: ($) => seq(field('name', $._property_name), $._initializer),

      type_alias_declaration: ($) =>
        seq(
          'type',
          field('name', choice($._type_identifier, alias(choice('as', 'satisfies'), $.type_identifier))),
          field('type_parameters', optional($.type_parameters)),
          '=',
          field('value', $.type),
          $._semicolon
        ),

      accessibility_modifier: ($) =>
        choice(
          'public',
          'private',
          'protected',
          alias($._as_public_identifier, 'public'),
          alias($._as_private_identifier, 'private'),
          alias($._as_protected_identifier, 'protected')
        ),

      override_modifier: ($) => choice('override', alias($._as_override_identifier, 'override')),

      formal_parameters: ($, previous) => withRestParameter($, previous),

      // A rest parameter takes neither modifiers (TS1317), `?` (TS1047), nor an initializer (TS1048).
      _rest_parameter: ($) =>
        seq(
          repeat(field('decorator', $.decorator)),
          field('pattern', alias($._rest_pattern, $.pattern)),
          field('type', optional($.type_annotation))
        ),

      required_parameter: ($) => requiredParameter($),
      optional_parameter: ($) => optionalParameter($),

      array_pattern: ($, previous) =>
        mapRule(previous, (part) => (isPatternSlot(part) ? choice(part, alias('bigint', $.identifier)) : part)),

      _non_rest_pattern: ($, previous) =>
        choice(
          {
            ...previous,
            content: choice(
              previous.content,
              alias(
                choice(
                  $._as_type_identifier,
                  $._as_public_identifier,
                  $._as_private_identifier,
                  $._as_protected_identifier,
                  $._as_override_identifier
                ),
                $.identifier
              )
            ),
          },
          alias($._predefined_parameter_name, $.identifier)
        ),

      _parameter_name: ($) =>
        seq(
          repeat(field('decorator', $.decorator)),
          optional($.accessibility_modifier),
          optional($.override_modifier),
          optional('readonly'),
          field('pattern', choice(alias($._non_rest_pattern, $.pattern), $.this))
        ),

      omitting_type_annotation: ($) => seq('-?:', $.type),
      adding_type_annotation: ($) => seq('+?:', $.type),
      opting_type_annotation: ($) => seq('?:', $.type),
      type_annotation: ($) => seq(':', $.type),

      _type_query_member_expression_in_type_annotation: ($) => typeQueryMember($, false),

      _type_query_call_expression_in_type_annotation: ($) =>
        seq(
          field(
            'function',
            choice($.import, alias($._type_query_member_expression_in_type_annotation, $.member_expression))
          ),
          field('arguments', $.arguments)
        ),

      asserts: ($) => assertsType($),

      asserts_annotation: ($) => seq(seq(':', $.asserts)),

      type: ($) => choice($.primary_type, $.function_type, $.readonly_type, $.constructor_type, $.infer_type),

      ...tupleRules(dialect),

      constructor_type: ($) => constructorType($),

      primary_type: ($) => choice(...primaryTypes($)),

      template_type: ($) => seq('${', $.type, '}'),

      string: ($, previous) =>
        choice(...previous.members.map((member, index) => seq($[STRING_HEADS[index]], member.members.at(-1)))),

      _double_string_head: () => stringHead(0),

      _single_string_head: () => stringHead(1),

      template_literal_type: ($) => templateLiteralType($),

      infer_type: ($) =>
        choice(seq('infer', $._type_identifier), prec.right(seq('infer', $._type_identifier, 'extends', $.type))),

      conditional_type: ($) => conditionalType($, $.type),

      _conditional_right_type: ($) => alias($._conditional_function_type, $.function_type),

      _conditional_function_type: ($) =>
        prec.left(
          seq(
            field('parameters', alias($._conditional_function_parameters, $.formal_parameters)),
            '=>',
            field('return_type', choice($.type, $.asserts, $.type_predicate))
          )
        ),

      _conditional_function_parameters: ($) =>
        seq(
          '(',
          $._conditional_parameter,
          repeat(seq(',', choice($._formal_parameter, $._conditional_parameter))),
          optional(seq(',', optional(alias($._rest_parameter, $.required_parameter)))),
          ')'
        ),

      _conditional_parameter: ($) =>
        choice(
          alias($._conditional_untyped_parameter, $.required_parameter),
          alias($._conditional_untyped_optional_parameter, $.optional_parameter)
        ),

      _conditional_untyped_optional_parameter: ($) =>
        seq(
          field('pattern', alias($._conditional_parameter_pattern, $.pattern)),
          choice('?', alias($._comment_optional_parameter_marker, '?'))
        ),

      _conditional_untyped_parameter: ($) => field('pattern', alias($._conditional_parameter_pattern, $.pattern)),

      _conditional_parameter_pattern: ($) => alias($._conditional_predefined_parameter_name, $.identifier),

      generic_type: ($) => prec('call', seq($._generic_type_guarded_name, field('type_arguments', $.type_arguments))),

      _heritage_generic_type: ($) =>
        prec('call', seq(field('name', $._generic_type_name), field('type_arguments', $.type_arguments))),

      _generic_type_guarded_name: ($) =>
        genericTypeName($, choice($._type_identifier_before_angle, $._const_generic_name)),

      _generic_nested_type_identifier: ($) => nestedTypeIdentifier($, true),

      _generic_type_query_member_expression: ($) => typeQueryMember($, true),

      _generic_type_name: ($) =>
        choice(
          $._type_reference_identifier,
          alias('bigint', $.type_identifier),
          $.nested_type_identifier,
          alias($._type_query_member_expression_in_type_annotation, $.member_expression)
        ),

      type_predicate: ($) => typePredicate($),

      type_predicate_annotation: ($) => seq(seq(':', $.type_predicate)),

      _type_query_member_expression: ($) =>
        seq(
          field(
            'object',
            choice(
              $._type_query_identifier,
              $.this,
              alias($._type_query_subscript_expression, $.subscript_expression),
              alias($._type_query_member_expression, $.member_expression),
              alias($._type_query_call_expression, $.call_expression)
            )
          ),
          choice('.', field('optional_chain', $.optional_chain)),
          field(
            'property',
            choice($.private_property_identifier, reserved('properties', alias($.identifier, $.property_identifier)))
          )
        ),
      _type_query_subscript_expression: ($) =>
        seq(
          field(
            'object',
            choice(
              $._type_query_identifier,
              $.this,
              alias($._type_query_subscript_expression, $.subscript_expression),
              alias($._type_query_member_expression, $.member_expression),
              alias($._type_query_call_expression, $.call_expression)
            )
          ),
          optional(field('optional_chain', $.optional_chain)),
          '[',
          field('index', choice($.predefined_type, $.string, $.number)),
          ']'
        ),
      _type_query_call_expression: ($) =>
        seq(
          field(
            'function',
            choice(
              $.import,
              $._type_query_identifier,
              alias($._type_query_member_expression, $.member_expression),
              alias($._type_query_subscript_expression, $.subscript_expression)
            )
          ),
          field('arguments', $.arguments)
        ),
      _typed_import_arguments: ($) => {
        const rule = JavaScript.grammar.rules.arguments;
        const members = rule.members;
        return { ...rule, members: [...members.slice(0, -1), $._import_type_arguments_start, members.at(-1)] };
      },

      _typed_import_type: ($) =>
        seq(
          field('function', $.import),
          field('arguments', alias($._typed_import_arguments, $.arguments)),
          field('type_arguments', $.type_arguments)
        ),

      _type_query_instantiation_expression: ($) =>
        seq(
          field(
            'function',
            choice(
              $.import,
              $._type_query_identifier,
              alias($._type_query_member_expression, $.member_expression),
              alias($._type_query_subscript_expression, $.subscript_expression)
            )
          ),
          field('type_arguments', alias($._unprefixed_type_arguments, $.type_arguments))
        ),
      type_query: ($) =>
        prec.right(
          seq(
            'typeof',
            choice(
              alias($._type_query_subscript_expression, $.subscript_expression),
              alias($._type_query_member_expression, $.member_expression),
              alias($._type_query_call_expression, $.call_expression),
              alias($._typed_import_type, $.call_expression),
              alias($._type_query_instantiation_expression, $.instantiation_expression),
              $._type_query_identifier,
              $.this
            )
          )
        ),

      _type_query_identifier: ($) =>
        choice(
          reserved('properties', $.identifier),
          alias(choice('as', 'satisfies', 'asserts', 'bigint'), $.identifier)
        ),

      index_type_query: ($) => prec.right(seq('keyof', choice($.primary_type, $.readonly_type))),

      lookup_type: ($) => seq($.primary_type, '[', $.type, ']'),

      mapped_type_clause: ($) =>
        seq(
          field(
            'name',
            choice($._type_identifier, alias(choice('abstract', 'as', 'satisfies', 'bigint'), $.type_identifier))
          ),
          'in',
          field('type', $.type),
          optional(seq('as', field('alias', $.type)))
        ),

      literal_type: ($) =>
        choice(alias($._number, $.unary_expression), $.number, $.string, $.true, $.false, $.null, $.undefined),

      _number: ($) => prec.left(1, seq(field('operator', '-'), field('argument', $.number))),

      existential_type: () => '*',

      flow_maybe_type: ($) => prec.right(seq('?', $.primary_type)),

      parenthesized_type: ($) => seq('(', $.type, ')'),

      predefined_type: () => choice(...PREDEFINED_TYPE_NAMES, 'void', alias(seq('unique', 'symbol'), 'unique symbol')),

      type_arguments: ($) =>
        typeArguments(
          $,
          choice(guardedTypeArgumentOpening($), seq($._adjacent_type_angles, guardedTypeArgumentOpening($)))
        ),

      _unprefixed_type_arguments: ($) => typeArguments($, guardedTypeArgumentOpening($)),
      _assertion_type_arguments: ($) => typeArguments($, typeAngleOpening($), true),

      object_type: ($) => {
        const semicolon = choice(';', $._type_member_semicolon);
        const separator = choice(',', semicolon);
        const member = choice(
          $.property_signature,
          $.call_signature,
          $.construct_signature,
          $.index_signature,
          $.method_signature
        );
        const members = seq(sepBy1(separator, member), optional(separator));
        return seq(
          choice('{', '{|'),
          optional(
            choice(
              seq(optional(choice(',', ';')), members),
              seq(alias($._mapped_index_signature, $.index_signature), optional(seq(semicolon, optional(members))))
            )
          ),
          choice('}', '|}')
        );
      },

      call_signature: ($) => $._call_signature,

      property_signature: ($) =>
        seq(
          optional($.accessibility_modifier),
          optional('static'),
          optional($.override_modifier),
          optional('readonly'),
          field('name', $._property_name),
          optional('?'),
          choice(optional($._line_break_after_field), field('type', $.type_annotation))
        ),

      // The body is followed only by `_arrow_context_end` or `_function_context_end`, so the heads, which end with the
      // body, are shared by every context of an arrow function.
      arrow_function: ($, previous) => {
        const { bodies, end } = arrowFunctionTail(previous);
        return prec.right(
          seq(
            choice(...bodies.members.map((body, index) => seq($[ARROW_FUNCTION_HEADS[index]], body.members.at(-1)))),
            end
          )
        );
      },

      _arrow_function_expression_head: ($) => arrowFunctionHead($, 0),

      _arrow_function_block_head: ($) => arrowFunctionHead($, 1),

      _arrow_call_signature: ($) =>
        seq(
          field('type_parameters', optional($.type_parameters)),
          field('parameters', $.formal_parameters),
          field('return_type', alias($._arrow_type_annotation, $.type_annotation))
        ),

      _arrow_type_annotation: ($) =>
        seq(
          ':',
          choice(
            alias($._arrow_predefined_return_type, $.parenthesized_type),
            seq($._arrow_predefined_function_start, $.function_type)
          )
        ),

      _arrow_predefined_parent_start: ($) => prec.dynamic(1, $._arrow_predefined_return_start),

      _arrow_predefined_function_start: ($) => prec.dynamic(0, $._arrow_predefined_return_start),

      _arrow_predefined_return_type: ($) => seq($._arrow_predefined_parent_start, '(', $.predefined_type, ')'),

      _call_signature: ($) =>
        seq(
          field('type_parameters', optional($.type_parameters)),
          field('parameters', $.formal_parameters),
          optional(
            seq(
              field('return_type', choice($.type_annotation, $.asserts_annotation, $.type_predicate_annotation)),
              optional($._annotated_signature_context)
            )
          )
        ),

      type_parameters: ($) =>
        prec.dynamic(
          DYNAMIC_PRECEDENCE.TYPE_PARAMETERS,
          seq(typeAngleOpening($), commaSep1($.type_parameter), optional(','), '>')
        ),

      type_parameter: ($) => typeParameter($, dialect),

      default_type: ($) => seq('=', $.type),

      constraint: ($) => seq(choice('extends', ':'), $.type),

      construct_signature: ($) =>
        prec.dynamic(
          1,
          seq(
            optional('abstract'),
            'new',
            functionScope(
              $,
              false,
              seq(
                field('type_parameters', optional($.type_parameters)),
                field('parameters', $.formal_parameters),
                optional(seq(field('type', $.type_annotation), optional($._annotated_signature_context)))
              ),
              'function_signature',
              $._method_signature_end
            )
          )
        ),

      index_signature: ($) => indexSignature($),
      _mapped_index_signature: ($) => indexSignature($, 'mapped'),

      _class_index_signature: ($) => indexSignature($, 'class'),

      array_type: ($) => seq($.primary_type, '[', ']'),
      readonly_type: ($) => prec.right(seq('readonly', $.type)),

      union_type: ($) => binaryType($, '|'),
      intersection_type: ($) => binaryType($, '&'),

      function_type: ($) => functionType($),

      // A type name may be a reserved word, which TypeScript reports only as a semantic error. The reserved words must be
      // allowed on the identifier inside the alias: around the alias, the keyword token still wins in the lexer.
      _type_identifier: ($) =>
        alias(choice(reserved('properties', $.identifier), 'out', 'is', 'asserts'), $.type_identifier),

      _type_reference_identifier: ($) =>
        choice(
          $._type_identifier,
          alias(choice('in', 'abstract', 'as', 'satisfies', $._contextual_type_identifier), $.type_identifier)
        ),

      _contextual_type_identifier: () =>
        choice(
          ...TYPESCRIPT_CONTEXTUAL_TYPE_NAMES,
          ...JavaScript.grammar.rules._reserved_identifier.members.filter(
            (rule) => rule.type === 'STRING' && rule.value !== 'let'
          )
        ),

      _reserved_identifier: (_, previous) => choice(...TYPESCRIPT_CONTEXTUAL_KEYWORDS, previous),
    }),
  });
};

function memberExpression($) {
  return prec(
    'member',
    seq(
      field('object', choice($.primary_expression, $.import)),
      choice('.', field('optional_chain', $.optional_chain)),
      field(
        'property',
        choice($.private_property_identifier, reserved('properties', alias($.identifier, $.property_identifier)))
      )
    )
  );
}

function subscriptExpression($, object) {
  return prec.right(
    'member',
    seq(
      field('object', object),
      optional(field('optional_chain', $.optional_chain)),
      '[',
      field('index', $._expressions),
      ']'
    )
  );
}

// TypeScript lists JavaScript's primary expressions flat, without JavaScript's call-assignment split.
function javaScriptPrimaryExpressions() {
  const flatten = (rule) => {
    const target = rule.type === 'ALIAS' && rule.content.name === '_assignment_call_primary' ? rule.content : rule;
    if (target.type === 'CHOICE') return target.members.flatMap(flatten);
    if (isPrimaryExpression(target)) return flatten(JavaScript.grammar.rules[target.name]);
    if (
      target.type === 'ALIAS' &&
      target.content.type === 'SYMBOL' &&
      (target.content.name.startsWith('_assignment_') || target.content.name === '_constructor_import')
    ) {
      return [];
    }
    return [target];
  };
  return flatten(JavaScript.grammar.rules.primary_expression);
}

function isPrimaryExpression(entry) {
  return (
    entry.type === 'SYMBOL' &&
    ['primary_expression', '_primary_atom', '_assignment_call_primary', '_non_assignment_call_primary'].includes(
      entry.name
    )
  );
}

function expressionMembers($, dialect, members, excluded = []) {
  return members
    .filter(
      (member) =>
        (dialect !== 'typescript' || member.name !== '_jsx_element') &&
        !excluded.includes(member.name ?? member.content?.name)
    )
    .map((member) => replaceSymbol(member, '_reserved_identifier', $._expression_reserved_identifier));
}

function instantiationExpression($, target, prefix) {
  const instantiation = (end) =>
    prec('instantiation', seq(target, ...(prefix ? [prefix] : []), field('type_arguments', $.type_arguments), end));
  return choice(
    prec.dynamic(DYNAMIC_PRECEDENCE.INSTANTIATION, instantiation($._type_arguments_end)),
    prec.dynamic(
      DYNAMIC_PRECEDENCE.INSTANTIATION_BEFORE_EXPRESSION,
      instantiation($._type_arguments_end_before_expression)
    )
  );
}

function withTypeAngleOperators($, rule) {
  return mapRule(rule, (part) => {
    if (part.type !== 'SEQ') return part;
    return {
      ...part,
      members: part.members.flatMap((member) =>
        member.type === 'FIELD' &&
        member.name === 'operator' &&
        member.content.type === 'STRING' &&
        member.content.value === '<'
          ? [{ ...member, content: typeAngleOpening($) }]
          : member.type === 'FIELD' &&
              member.name === 'operator' &&
              member.content.type === 'STRING' &&
              member.content.value === '<<'
            ? [optional($._adjacent_type_angles), member]
            : [member]
      ),
    };
  });
}

function typeAngleOpening($) {
  return choice('<', alias($._type_argument_opening, '<'));
}

function guardedTypeArgumentOpening($) {
  return choice(alias($._type_argument_opening, '<'), seq('<', $._type_argument_start));
}

function typeParameter($, dialect) {
  const keywordNames =
    dialect === 'typescript'
      ? [...PREDEFINED_TYPE_NAMES, $.undefined, 'unique', 'infer', $._type_operator_type_parameter_name]
      : ['bigint'];
  return seq(
    repeat(choice('const', 'in', 'out')),
    field(
      'name',
      choice(
        $._type_identifier,
        alias(choice('abstract', 'as', 'satisfies', ...keywordNames, $._contextual_type_identifier), $.type_identifier)
      )
    ),
    field('constraint', optional($.constraint)),
    field('value', optional($.default_type))
  );
}

function typeArguments($, opening, allowConst = false) {
  return seq(opening, allowConst ? commaSep1($.type) : guardedTypeArgumentList($), optional(','), '>');
}

function guardedTypeArgumentList($) {
  return seq($.type, repeat(seq(',', $._type_argument_continuation_start, $.type)));
}

// ECMAScript inserts no semicolon inside a `for` header, so its declarators take no line-break sentinel.
function variableDeclarator($, name, statement = true) {
  return choice(
    seq(
      field('name', choice(name, $._destructuring_pattern)),
      // The line-break sentinel applies only right after the name: a type may continue on the next line.
      choice(
        optional(statement ? choice($._initializer, $._line_break_after_binding) : $._initializer),
        seq(field('type', $.type_annotation), optional($._initializer))
      )
    ),
    prec('declaration', seq(field('name', name), '!', field('type', $.type_annotation)))
  );
}

function nestedIdentifierTail($, nameStart) {
  return [
    '.',
    ...(nameStart ? [nameStart] : []),
    field(
      'property',
      choice(
        reserved('properties', alias($.identifier, $.property_identifier)),
        alias(
          choice('in', 'out', 'abstract', 'as', 'satisfies', 'is', 'asserts', 'bigint', $._contextual_type_identifier),
          $.property_identifier
        )
      )
    ),
  ];
}

/**
 * @param {RuleOrLiteral} rule
 *
 * @return {SeqRule}
 *
 */
function commaSep1(rule) {
  return sepBy1(',', rule);
}

/**
 * @param {RuleOrLiteral} rule
 *
 * @return {SeqRule}
 *
 */
function commaSep(rule) {
  return sepBy(',', rule);
}

/**
 * @param {RuleOrLiteral} sep
 *
 * @param {RuleOrLiteral} rule
 *
 * @return {ChoiceRule}
 */
function sepBy(sep, rule) {
  return optional(sepBy1(sep, rule));
}

/**
 * @param {RuleOrLiteral} sep
 *
 * @param {RuleOrLiteral} rule
 *
 * @return {SeqRule}
 */
function sepBy1(sep, rule) {
  return seq(rule, repeat(seq(sep, rule)));
}

function functionType(
  $,
  { type = $.type, asserts = $.asserts, predicate = $.type_predicate, parameters = $.formal_parameters, end } = {}
) {
  return prec.left(
    seq(
      field('type_parameters', optional($.type_parameters)),
      field('parameters', parameters),
      '=>',
      field('return_type', choice(type, ...(asserts ? [asserts] : []), ...(predicate ? [predicate] : []))),
      ...(end ? [end] : [])
    )
  );
}

function constructorType($, { type = $.type, predicate, asserts, parameters = $.formal_parameters, end, start } = {}) {
  return prec.left(
    seq(
      optional(seq($._abstract_constructor_prefix, 'abstract')),
      ...(start ? [start] : []),
      'new',
      field('type_parameters', optional($.type_parameters)),
      field('parameters', parameters),
      '=>',
      field(
        'type',
        predicate || asserts ? choice(type, ...(predicate ? [predicate] : []), ...(asserts ? [asserts] : [])) : type
      ),
      ...(end ? [end] : [])
    )
  );
}

function tupleRules(dialect) {
  return {
    tuple_parameter: ($) =>
      seq(
        field('name', choice($._tuple_label, alias($._tuple_rest_label, $.rest_pattern))),
        field('type', $.type_annotation)
      ),

    optional_tuple_parameter: ($) => seq(field('name', $._tuple_label), '?', field('type', $.type_annotation)),

    _tuple_rest_label: ($) =>
      seq(
        '...',
        dialect === 'tsx'
          ? $._tuple_label
          : choice($._tuple_label, alias(choice('const', ...TUPLE_LABEL_KEYWORDS), $.identifier))
      ),

    _tuple_label: ($) =>
      choice(
        $.identifier,
        alias($._escaped_tuple_label, $.identifier),
        ...(dialect === 'tsx' ? [alias($._escaped_flow_tuple_name, $.identifier)] : []),
        ...(dialect === 'tsx' ? [alias(choice(...TUPLE_LABEL_KEYWORDS), $.identifier)] : []),
        alias(
          choice(
            'as',
            'satisfies',
            'asserts',
            'any',
            'number',
            'boolean',
            'string',
            'symbol',
            'bigint',
            'void',
            'unknown',
            'never',
            'object',
            'readonly',
            'out',
            'is',
            'keyof',
            'infer',
            'typeof',
            'new',
            ...(dialect === 'tsx' ? ['const'] : []),
            'unique',
            'abstract',
            'import',
            'function',
            $._contextual_type_identifier
          ),
          $.identifier
        ),
        alias(choice($.undefined, $.null, $.true, $.false, $.this), $.identifier)
      ),

    optional_type: ($) => seq($._tuple_element_type, '?'),
    rest_type: ($) => seq('...', $._tuple_element_type),

    _tuple_type_member: ($) =>
      choice(
        alias($.tuple_parameter, $.required_parameter),
        alias($.optional_tuple_parameter, $.optional_parameter),
        $.optional_type,
        $.rest_type,
        $._tuple_element_type
      ),

    _flow_tuple_member: ($) =>
      choice(
        $._tuple_type_member,
        seq(
          choice(
            $._flow_tuple_value,
            alias($._flow_tuple_optional_name, $.optional_type),
            alias($._flow_tuple_rest_name, $.rest_type)
          ),
          $._flow_tuple_member_end
        )
      ),

    _flow_tuple_type_name: ($) => choice(...FLOW_TUPLE_TYPE_NAMES, $._escaped_flow_tuple_name),
    _flow_tuple_value: ($) =>
      choice(alias($._flow_tuple_type_name, $.type_identifier), seq($._flow_tuple_reference_start, $.type)),
    _flow_tuple_optional_name: ($) => seq($._flow_tuple_value, '?'),
    _flow_tuple_rest_name: ($) => seq('...', $._flow_tuple_value),

    _tuple_element_type: ($) =>
      choice($._tuple_element_primary, $.function_type, $.readonly_type, $.constructor_type, $.infer_type),

    _tuple_element_primary: ($) => choice(...primaryTypes($, $._tuple_type_name, false)),

    _tuple_type_name: ($) =>
      alias(
        choice(
          reserved('assertion_bindings', $.identifier),
          $._contextual_type_identifier,
          'function',
          'out',
          'is',
          'asserts',
          'abstract',
          'as',
          'satisfies'
        ),
        $.type_identifier
      ),

    tuple_type: ($) => tupleType($, undefined, dialect === 'tsx' ? $._flow_tuple_member : $._tuple_type_member),
    _as_guarded_tuple_type: ($) =>
      tupleType($, $._as_parameter_array_start, dialect === 'tsx' ? $._flow_tuple_member : $._tuple_type_member),
  };
}

function tupleType($, start, member) {
  return seq(...(start ? [start] : []), '[', commaSep(member), optional(','), ']');
}

function requiredParameter($, name = $._parameter_name) {
  return seq(name, field('type', optional($.type_annotation)), optional($._initializer));
}

function optionalParameter($, name = $._parameter_name) {
  return seq(
    name,
    choice('?', alias($._comment_optional_parameter_marker, '?')),
    field('type', optional($.type_annotation)),
    optional($._initializer)
  );
}

function assertionFunctionParameters($) {
  return choice(
    alias($._as_formal_parameters, $.formal_parameters),
    alias($._conditional_function_parameters, $.formal_parameters)
  );
}

// Drops the conflicts that JavaScript's grammar needs but TypeScript's does not, given as lists of rule names.
function withoutConflicts(lists, unnecessary) {
  const seen = new Set(unnecessary.map(conflictKey));
  return lists.filter((list) => {
    const key = conflictKey(list.map((entry) => entry.name));
    if (seen.has(key)) return false;
    seen.add(key);
    return true;
  });
}

function conflictKey(names) {
  return names.toSorted().join(',');
}

// An array pattern's element: a `pattern`, or a `_non_rest_pattern` aliased to one before the last element.
function isPatternSlot(part) {
  const rule = part.type === 'ALIAS' ? part.content : part;
  return rule.type === 'SYMBOL' && (rule.name === 'pattern' || rule.name === '_non_rest_pattern');
}

function withRestParameter($, rule) {
  return replaceAliases(rule, { _rest_pattern: alias($._rest_parameter, $.required_parameter) });
}

function assertionFormalParameters($) {
  return mapRule(withRestParameter($, JavaScript.grammar.rules.formal_parameters), (part) => {
    if (part.type === 'STRING' && part.value === ')') return seq($._as_formal_parameter_boundary, ')');
    if (part.type === 'SYMBOL' && part.name === '_formal_parameter')
      return choice(
        $._formal_parameter,
        alias($._as_required_array_parameter, $.required_parameter),
        alias($._as_optional_array_parameter, $.optional_parameter)
      );
    return part;
  });
}

function assertsType($, predicate = $.type_predicate, identifier = $.identifier, bindingStart) {
  return seq(
    'asserts',
    ...(bindingStart ? [bindingStart] : []),
    choice(
      ...(predicate ? [predicate] : []),
      seq(
        choice(
          identifier,
          alias(
            choice(
              'out',
              'as',
              'satisfies',
              'is',
              $.undefined,
              'keyof',
              'infer',
              'readonly',
              'abstract',
              'asserts',
              'any',
              'number',
              'boolean',
              'string',
              'symbol',
              'bigint',
              'unknown',
              'never',
              'object',
              'unique',
              $._contextual_type_identifier
            ),
            $.identifier
          ),
          $.this
        ),
        optional($._bare_assertion_context)
      )
    )
  );
}

function typePredicate($, type = $.type, identifier = $.identifier, bindingStart, allowThis = true) {
  return seq(
    ...(bindingStart ? [bindingStart] : []),
    field(
      'name',
      choice(
        identifier,
        alias(
          choice(
            'out',
            'as',
            'satisfies',
            $.undefined,
            'keyof',
            'infer',
            'readonly',
            'abstract',
            'asserts',
            'is',
            $._contextual_type_identifier
          ),
          $.identifier
        ),
        ...(allowThis ? [$.this] : []),
        alias(choice($.predefined_type, 'unique'), $.identifier)
      )
    ),
    'is',
    field('type', type)
  );
}

function assertionThisTypePredicate($, type) {
  return seq(
    $._as_this_type_predicate_start,
    $._assertion_binding_identifier_start,
    field('name', $.this),
    'is',
    field('type', type)
  );
}

function ordinaryAssertionPrimaryTypes($, constraint = false) {
  const variants = {
    generic_type: $._as_generic_type,
    array_type: $._ordinary_assertion_array_type,
    lookup_type: $._ordinary_assertion_lookup_type,
    union_type: constraint ? $._as_constraint_union_type : $._as_union_type,
    intersection_type: constraint ? $._as_constraint_intersection_type : $._as_intersection_type,
    conditional_type: $._as_conditional_type,
    index_type_query: constraint ? $._const_assertion_constraint_index_type_query : $._const_assertion_index_type_query,
  };
  const types = assertionPrimaryTypes($)
    .filter((rule) => rule !== 'const' && (!constraint || rule.name !== 'conditional_type'))
    .map((rule) => {
      const type = variants[rule.name] ? alias(variants[rule.name], $[rule.name]) : rule;
      return rule.name === '_type_reference_identifier' ? $._as_identifier : type;
    });
  return [...types, ...primitiveQualifiedTypes($)];
}

function assertionPrimaryTypes($, nonArray = false) {
  const variants = {
    _type_reference_identifier: nonArray ? $._as_non_array_identifier : $._as_identifier,
    nested_type_identifier: alias(
      nonArray ? $._as_non_array_nested_type_identifier : $._as_nested_type_identifier,
      $.nested_type_identifier
    ),
    generic_type: alias(nonArray ? $._as_non_array_generic_type : $._as_generic_type, $.generic_type),
    parenthesized_type: alias($._as_parenthesized_type, $.parenthesized_type),
    tuple_type: alias($._as_guarded_tuple_type, $.tuple_type),
    type_query: alias($._as_type_query, $.type_query),
    _type_query_member_expression_in_type_annotation: $._as_import_member,
    _type_query_call_expression_in_type_annotation: $._as_import_call,
  };
  return primaryTypes($).map((rule) =>
    typeof rule === 'string'
      ? rule
      : mapRule(rule, (part) => (part.type === 'SYMBOL' ? (variants[part.name] ?? part) : part))
  );
}

function primaryTypes($, identifier = $._type_reference_identifier, allowConst = true) {
  return [
    $.parenthesized_type,
    $.predefined_type,
    identifier,
    $.nested_type_identifier,
    $.generic_type,
    $.object_type,
    $.array_type,
    $.tuple_type,
    $.flow_maybe_type,
    $.type_query,
    $.index_type_query,
    prec(-1, alias($._type_query_member_expression_in_type_annotation, $.member_expression)),
    prec(-1, alias($._type_query_call_expression_in_type_annotation, $.call_expression)),
    prec(-1, alias($._typed_import_type, $.call_expression)),
    alias($.this, $.this_type),
    $.existential_type,
    $.literal_type,
    $.lookup_type,
    $.conditional_type,
    $.template_literal_type,
    $.intersection_type,
    $.union_type,
    ...(allowConst ? ['const'] : []),
  ];
}

// An intersection operand cannot start with another `&` (`A & & B`), whereas a union operand may (`A | & B`).
function compoundOperandStart($, operator) {
  return operator === '&' ? $._as_intersection_type_operand_start : $._as_compound_type_operand_start;
}

function binaryType($, operator, operand = $.type, operandStart) {
  const following = operandStart ? seq(operandStart, operand) : operand;
  return prec.left(
    choice(
      seq(operand, operator, following),
      prec.dynamic(DYNAMIC_PRECEDENCE.LEADING_TYPE_OPERATOR, seq(operator, following))
    )
  );
}

function assertionPostfixTypes($, nonArray = false) {
  const compound = new Set([
    'predefined_type',
    'array_type',
    'lookup_type',
    'index_type_query',
    'flow_maybe_type',
    'conditional_type',
    'intersection_type',
    'union_type',
  ]);
  return [
    ...assertionPrimaryTypes($, nonArray).filter((rule) => rule !== 'const' && !compound.has(rule.name)),
    alias($._const_assertion_predefined_type, $.predefined_type),
    ...primitiveQualifiedTypes($),
  ];
}

function ordinaryAssertionPostfixTypes($) {
  return [
    ...assertionPostfixTypes($),
    alias($._as_postfix_nullable_type, $.flow_maybe_type),
    alias($._ordinary_assertion_array_type, $.array_type),
    alias($._ordinary_assertion_lookup_type, $.lookup_type),
  ];
}

function constAssertionPostfixTypes($) {
  return [
    $.jsdoc_unknown_type,
    alias($._const_assertion_postfix_prefix_non_nullable_type, $.non_nullable_type),
    alias($._as_bare_asserts_type, $.asserts),
    alias($._as_postfix_asserts_type, $.asserts),
    alias($._as_postfix_this_type_predicate, $.type_predicate),
    alias($._as_const_type, $.type_identifier),
    alias($._const_assertion_unqualified_generic_type, $.generic_type),
    alias($._const_assertion_type_name, $.nested_type_identifier),
    alias($._const_assertion_generic_type, $.generic_type),
    alias($._const_assertion_array_type, $.array_type),
    alias($._const_assertion_lookup_type, $.lookup_type),
    alias($._const_assertion_parenthesized_type, $.parenthesized_type),
    $.non_nullable_type,
  ];
}

function constAssertionPrefixTypes($) {
  return [
    alias($._const_assertion_non_postfix_prefix_non_nullable_type, $.non_nullable_type),
    alias($._const_assertion_index_type_query, $.index_type_query),
    alias($._const_assertion_unique_type, $.unique_type),
    alias($._const_assertion_nullable_type, $.flow_maybe_type),
  ];
}

function constraintPrefixTypes($) {
  return [
    alias($._const_assertion_non_postfix_prefix_non_nullable_type, $.non_nullable_type),
    alias($._const_assertion_constraint_index_type_query, $.index_type_query),
    alias($._const_assertion_constraint_unique_type, $.unique_type),
    alias($._const_assertion_nullable_type, $.flow_maybe_type),
  ];
}

function typeOperatorOperand($, primary, readonly, infer) {
  return choice(alias(primary, $.primary_type), alias(readonly, $.readonly_type), alias(infer, $.infer_type));
}

function constraintBinaryType($, operator) {
  const scoped = alias($._const_assertion_constraint_scoped_type, $.type);
  const any = alias($._const_assertion_constraint_type, $.type);
  return prec.left(
    choice(
      seq(scoped, operator, compoundOperandStart($, operator), any),
      seq(any, operator, compoundOperandStart($, operator), scoped),
      prec.dynamic(DYNAMIC_PRECEDENCE.LEADING_TYPE_OPERATOR, seq(operator, compoundOperandStart($, operator), scoped))
    )
  );
}

function assertionConstraintType($) {
  return choice(alias($._const_assertion_constraint_type, $.type), alias($._as_function_type, $.type));
}

function ordinaryAssertionType($) {
  return choice(alias($._as_type, $.type), alias($._as_function_type, $.type));
}

function ordinaryAssertionConstraintType($) {
  return choice(alias($._as_constraint_type, $.type), alias($._as_function_type, $.type));
}

function nonPostfixConstraintType($) {
  return choice(
    alias($._const_assertion_non_postfix_constraint_type, $.type),
    alias($._as_non_postfix_function_type, $.type)
  );
}

function nonPostfixAssertionType($) {
  return choice(alias($._as_non_postfix_type, $.type), alias($._as_non_postfix_function_type, $.type));
}

function assertionOperand($) {
  return choice(alias($._as_type, $.type), alias($._qualified_const_assertion_type, $.type));
}

function nonPostfixConstraintBinaryType(
  $,
  operator,
  lastType = $._const_assertion_non_postfix_constraint_type,
  operand = alias($._const_assertion_constraint_type, $.type)
) {
  const last = alias(lastType, $.type);
  return prec.left(
    choice(
      seq(operand, operator, compoundOperandStart($, operator), last),
      prec.dynamic(DYNAMIC_PRECEDENCE.LEADING_TYPE_OPERATOR, seq(operator, compoundOperandStart($, operator), last))
    )
  );
}

function nonPostfixConstraintOperatorOperand($) {
  return typeOperatorOperand(
    $,
    $._const_assertion_non_postfix_constraint_operator_primary_type,
    $._const_assertion_non_postfix_constraint_readonly_type,
    $._const_assertion_non_postfix_constraint_infer_type
  );
}

function nonPostfixOperatorOperand($) {
  return typeOperatorOperand(
    $,
    $._as_non_postfix_operator_primary_type,
    $._as_non_postfix_readonly_type,
    $._as_non_postfix_infer_type
  );
}

function nonPostfixConditionalType($) {
  const any = assertionType($);
  const alternative = nonPostfixAssertionType($);
  return choice(
    assertionConditionalType($, any, {
      right: assertionConstraintType($),
      consequence: any,
      consequenceStart: $._const_assertion_consequence_start,
      alternative,
    }),
    assertionConditionalType($, any, {
      right: nonPostfixConstraintType($),
      consequence: any,
      consequenceStart: false,
      alternative,
    }),
    assertionConditionalType($, any, {
      right: assertionConstraintType($),
      question: seq($._as_conditional_line_break, '?'),
      consequence: any,
      consequenceStart: false,
      alternative,
    })
  );
}

function constAssertionConditionalType($) {
  const scoped = alias($._qualified_const_assertion_type, $.type);
  const ordinary = ordinaryAssertionType($);
  const any = assertionType($);
  const consequence = any;
  return choice(
    assertionConditionalType($, any, {
      right: assertionConstraintType($),
      question: seq($._as_conditional_line_break, '?'),
      consequence,
      consequenceStart: false,
      alternative: any,
    }),
    assertionConditionalType($, any, {
      right: nonPostfixConstraintType($),
      consequence,
      consequenceStart: false,
      alternative: any,
    }),
    assertionConditionalType($, scoped, {
      right: assertionConstraintType($),
      consequence,
      consequenceStart: $._const_assertion_consequence_start,
      alternative: any,
    }),
    assertionConditionalType($, ordinary, {
      right: alias($._const_assertion_constraint_scoped_type, $.type),
      consequence,
      consequenceStart: $._const_assertion_consequence_start,
      alternative: any,
    }),
    assertionConditionalType($, ordinary, {
      right: assertionConstraintType($),
      consequence,
      consequenceStart: $._const_assertion_consequence_start,
      alternative: scoped,
    }),
    assertionConditionalType($, ordinary, {
      right: assertionConstraintType($),
      consequence: scoped,
      consequenceStart: $._const_assertion_consequence_start,
      alternative: any,
    })
  );
}

function assertionType($) {
  return choice(ordinaryAssertionType($), alias($._qualified_const_assertion_type, $.type));
}

function assertionBinaryType($, operator) {
  const scoped = alias($._qualified_const_assertion_type, $.type);
  return prec.left(
    choice(
      seq(scoped, operator, compoundOperandStart($, operator), assertionOperand($)),
      seq(alias($._as_type, $.type), operator, compoundOperandStart($, operator), scoped),
      prec.dynamic(DYNAMIC_PRECEDENCE.LEADING_TYPE_OPERATOR, seq(operator, compoundOperandStart($, operator), scoped))
    )
  );
}

function assertionTypePrecedences($, lists) {
  const variants = {
    expression: [$._postfix_expression_target],
    _type_arguments_target: [$._postfix_primary_expression],
    type: [
      $._as_type,
      $._as_function_type,
      $._as_non_postfix_function_type,
      $._as_non_postfix_type,
      $._const_assertion_readonly_operand,
      $._as_constraint_type,
      $._const_assertion_non_postfix_constraint_type,
      $._qualified_const_assertion_type,
      $._const_assertion_constraint_type,
      $._const_assertion_constraint_scoped_type,
    ],
    primary_type: [
      $._as_primary_type,
      $._as_non_postfix_primary_type,
      $._as_constraint_primary_type,
      $._const_assertion_non_postfix_constraint_primary_type,
      $._const_assertion_constraint_scoped_primary_type,
      $._const_assertion_operator_operand,
      $._const_assertion_constraint_operator_operand,
      $._const_assertion_primary_type,
      $._const_assertion_constraint_primary_type,
      $._const_assertion_constraint_postfix_type,
      $._ordinary_assertion_postfix_type,
    ],
    nested_identifier: [$._const_assertion_nested_identifier, $._as_primitive_nested_identifier],
    nested_type_identifier: [$._const_assertion_type_name, $._as_primitive_type_name],
    _generic_nested_type_identifier: [$._const_assertion_generic_name, $._as_primitive_generic_name],
    generic_type: [
      $._as_generic_type,
      $._const_assertion_unqualified_generic_type,
      $._const_assertion_generic_type,
      $._as_primitive_generic_type,
    ],
    array_type: [$._const_assertion_array_type, $._ordinary_assertion_array_type, $.non_nullable_type],
    lookup_type: [$._const_assertion_lookup_type, $._ordinary_assertion_lookup_type],
    union_type: [
      $._as_union_type,
      $._as_non_postfix_union_type,
      $._as_constraint_union_type,
      $._const_assertion_union_type,
      $._const_assertion_constraint_union_type,
      $._const_assertion_constraint_scoped_union_type,
      $._const_assertion_non_postfix_constraint_union_type,
    ],
    intersection_type: [
      $._as_intersection_type,
      $._as_non_postfix_intersection_type,
      $._as_constraint_intersection_type,
      $._const_assertion_intersection_type,
      $._const_assertion_constraint_intersection_type,
      $._const_assertion_constraint_scoped_intersection_type,
      $._const_assertion_non_postfix_constraint_intersection_type,
    ],
    conditional_type: [$._as_conditional_type, $._const_assertion_conditional_type, $._as_non_postfix_conditional_type],
    function_type: [$._as_arrow_function_type, $._as_non_postfix_arrow_function_type],
    type_predicate: [
      $._as_type_predicate,
      $._as_asserts_predicate,
      $._as_non_postfix_type_predicate,
      $._as_non_postfix_asserts_predicate,
      $._as_postfix_this_type_predicate,
      $._as_this_type_predicate,
    ],
    constructor_type: [$._as_constructor_type, $._as_non_postfix_constructor_type],
    flow_maybe_type: [$._const_assertion_nullable_type],
    index_type_query: [
      $._const_assertion_index_type_query,
      $._as_non_postfix_index_type_query,
      $._const_assertion_constraint_index_type_query,
      $._const_assertion_non_postfix_constraint_index_type_query,
    ],
    readonly_type: [
      $._const_assertion_readonly_type,
      $._as_non_postfix_readonly_type,
      $._const_assertion_constraint_readonly_type,
      $._const_assertion_non_postfix_constraint_readonly_type,
    ],
  };
  for (const [name, heads] of Object.entries(sharedHeads($))) {
    variants[name] = [...(variants[name] ?? []), ...heads];
  }
  return lists.flatMap((list) => [
    list,
    ...list.flatMap((higher, index) =>
      list.slice(index + 1).flatMap((lower) => {
        const above = variants[higher.name] ?? [];
        const below = variants[lower.name] ?? [];
        return [
          ...above.flatMap((entry) => [[entry, lower], ...below.map((other) => [entry, other])]),
          ...below.map((entry) => [higher, entry]),
        ];
      })
    ),
  ]);
}

function assertionConditionalType($, left, options) {
  return conditionalType($, left, {
    ...options,
    constraintBoundary: $._as_constraint_type_boundary,
    consequenceBoundary: $._as_consequence_type_boundary,
  });
}

function conditionalType(
  $,
  left,
  { right, question, consequence, consequenceStart, alternative, constraintBoundary, consequenceBoundary } = {}
) {
  return prec.right(
    seq(
      field('left', left),
      'extends',
      field('right', right ?? choice($.type, alias($._conditional_right_type, $.type))),
      ...(constraintBoundary ? [constraintBoundary] : []),
      question ?? '?',
      ...(consequenceStart === false ? [] : [consequenceStart ?? optional($._const_assertion_consequence_start)]),
      field('consequence', consequence ?? $.type),
      ...(consequenceBoundary ? [consequenceBoundary] : []),
      ':',
      field('alternative', alternative ?? $.type)
    )
  );
}

function genericTypeName($, unqualified, queryMember = $._generic_type_query_member_expression, start) {
  return choice(
    seq(...(start ? [start] : []), field('name', alias(unqualified, $.type_identifier))),
    seq(...(start ? [start] : []), field('name', alias($._generic_nested_type_identifier, $.nested_type_identifier))),
    field('name', alias(queryMember, $.member_expression))
  );
}

function assertionUniqueType($, operand) {
  return prec(
    -1,
    seq('unique', $._as_unique_operand_start, $._typescript_type_operator, field('type', alias(operand, $.type)))
  );
}

function primitiveQualifiedTypes($) {
  return [
    alias($._as_primitive_type_name, $.nested_type_identifier),
    alias($._as_primitive_generic_type, $.generic_type),
  ];
}

function primitiveNamespaceWords($) {
  const words = ['any', 'unknown', 'string', 'number', 'bigint', 'symbol', 'boolean', 'undefined', 'never', 'object'];
  return choice(
    ...words
      .filter((word) => !TYPE_MODULE_KEYWORDS.includes(word))
      .map((word) => (word === 'undefined' ? $.undefined : word))
  );
}

function primitiveQualifiedTypeName($, generic) {
  return nestedTypeIdentifier(
    $,
    generic,
    choice(
      alias(primitiveNamespaceWords($), $.identifier),
      alias($._as_primitive_nested_identifier, $.nested_identifier)
    ),
    $._as_query_name_end
  );
}

function assertionNestedIdentifier($, root, nested) {
  return prec(
    'member',
    seq(
      field('object', choice(root, alias(nested, $.member_expression))),
      ...nestedIdentifierTail($, $._as_query_name_end)
    )
  );
}

function constAssertionTypeName($, generic) {
  return nestedTypeIdentifier(
    $,
    generic,
    choice(
      alias($._as_const_qualified_name, $.identifier),
      alias($._const_assertion_nested_identifier, $.nested_identifier)
    ),
    $._as_query_name_end
  );
}

function nestedTypeIdentifier($, generic, module, nameStart) {
  return prec(
    'member',
    seq(
      field(
        'module',
        module ??
          choice(
            $.identifier,
            alias(choice(...TYPE_MODULE_KEYWORDS, $._contextual_type_identifier), $.identifier),
            $.nested_identifier,
            alias($._in_nested_identifier, $.nested_identifier)
          )
      ),
      '.',
      ...(nameStart ? [nameStart] : []),
      ...(generic ? [$._type_reference_arguments_start] : []),
      field('name', qualifiedTypeName($))
    )
  );
}

function qualifiedTypeName($) {
  return choice($._type_reference_identifier, alias('bigint', $.type_identifier));
}

function assertionQueryName($, fieldName) {
  const root = choice($._type_query_identifier, $.this);
  const member = alias($._as_type_query_member, $.member_expression);
  return choice(fieldName ? field(fieldName, root) : root, fieldName ? field(fieldName, member) : member);
}

function assertionImportMember($, generic) {
  return typeQueryMember(
    $,
    generic,
    [alias($._as_import_call, $.call_expression), alias($._as_import_member, $.member_expression)],
    reserved('properties', alias($.identifier, $.property_identifier)),
    $._as_query_name_end
  );
}

function typeQueryMember(
  $,
  generic,
  objects = [
    $.import,
    alias($._type_query_member_expression_in_type_annotation, $.member_expression),
    alias($._type_query_call_expression_in_type_annotation, $.call_expression),
  ],
  property = choice($.private_property_identifier, reserved('properties', alias($.identifier, $.property_identifier))),
  propertyStart
) {
  return seq(
    field('object', choice(...objects)),
    '.',
    ...(propertyStart ? [propertyStart] : []),
    ...(generic ? [$._type_reference_arguments_start] : []),
    field('property', property)
  );
}

function heritageCallExpression($) {
  return choice(
    prec('call', seq(field('function', choice($.expression, $.import)), field('arguments', $.arguments))),
    // Type arguments follow a primary expression, as in TypeScript: `a + b<T>(c)` calls `b`. Where comparisons
    // could also read the input, as in `a < b > (c)`, TypeScript reads a generic call. A tag with type arguments
    // is parsed like a generic call. Optional type arguments in the `template_call` alternative below would make
    // the parser commit to a tagged template at the `<` of `f<T>(x)`.
    prec.dynamic(
      DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
      prec(
        'generic_call',
        seq(
          field('function', $._type_arguments_target),
          field('type_arguments', $.type_arguments),
          field('arguments', choice($.arguments, alias($._tagged_template_string, $.template_string)))
        )
      )
    ),
    prec(
      'template_call',
      seq(
        field('function', $.primary_expression),
        field('arguments', alias($._tagged_template_string, $.template_string))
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
    ),
    // An instantiation expression is no primary expression, but it may be called through `?.` (`f<T>?.(x)`). Without
    // a precedence, GLR also keeps the reading in which it is the object of `?.[0]` or `?.x`.
    seq(
      field('function', $.instantiation_expression),
      field('optional_chain', $.optional_chain),
      field('type_arguments', optional($.type_arguments)),
      field('arguments', $.arguments)
    )
  );
}

function heritageNewExpression($) {
  return choice(
    prec('new', seq('new', field('constructor', $.primary_expression), field('arguments', $.arguments))),
    prec.dynamic(
      DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
      prec(
        'new',
        seq(
          'new',
          field('constructor', $._type_arguments_target),
          field('type_arguments', $.type_arguments),
          field('arguments', $.arguments)
        )
      )
    )
  );
}

function heritageArgumentlessNewExpression($) {
  return choice(
    prec.right('new', seq('new', field('constructor', $.primary_expression))),
    prec.dynamic(
      DYNAMIC_PRECEDENCE.TYPE_ARGUMENTS,
      seq(
        'new',
        field('constructor', $._type_arguments_target),
        field('type_arguments', $.type_arguments),
        $._new_type_arguments_end
      )
    )
  );
}

function heritageRule($, rule) {
  const aliases = {
    expression: alias($._extends_expression, $.expression),
    primary_expression: alias($._extends_primary, $.primary_expression),
    _type_arguments_target: $._extends_target,
    _expression_reserved_identifier: $._extends_reserved_identifier,
    _yield_identifier: $._class_extends_yield_identifier,
    _await_keyword: $._class_extends_await_identifier,
    _await_identifier: $._class_extends_await_identifier,
    call_expression: alias($._extends_call, $.call_expression),
    member_expression: alias($._extends_member, $.member_expression),
    subscript_expression: alias($._extends_subscript, $.subscript_expression),
    new_expression: alias($._extends_new, $.new_expression),
    _argumentless_new_expression: $._extends_argumentless_new,
    instantiation_expression: alias($._extends_instantiation, $.instantiation_expression),
    non_null_expression: alias($._extends_non_null, $.non_null_expression),
  };
  return mapRule(rule, (part) => (part.type === 'SYMBOL' ? (aliases[part.name] ?? part) : part));
}

function expressionReservedIdentifier() {
  return choice(
    ...TYPESCRIPT_CONTEXTUAL_KEYWORDS.filter((word) => word !== 'new'),
    JavaScript.grammar.rules._reserved_identifier
  );
}

function excludeFromNamePatterns(rule, escapedCharacter) {
  return mapRule(rule, (part) =>
    part.type === 'PATTERN' && part.value.startsWith('[^')
      ? { ...part, value: `[^${escapedCharacter}${part.value.slice(2)}` }
      : part
  );
}

/**
 * Rules whose members before the last required one move into a hidden `_<rule>_head` rule. The generator copies a
 * rule's states for every context that allows different tokens after the rule, and never merges copies whose following
 * tokens differ in external tokens; the head is always followed by the same tokens, so every context shares its states.
 */
const SHARED_HEAD_RULES = [
  '_as_arrow_function_type',
  '_as_constructor_type',
  '_as_non_postfix_arrow_function_type',
  '_as_non_postfix_constructor_type',
  '_decorated_export_abstract_class',
  '_decorated_export_ambient_abstract_class',
  '_decorated_export_ambient_class',
  '_decorated_export_class',
  '_type_query_subscript_expression',
  '_unprefixed_type_arguments',
  'abstract_class_declaration',
  'arguments',
  'class',
  'class_declaration',
  'conditional_type',
  'constructor_type',
  'function_expression',
  'function_type',
  'generator_function',
  'lookup_type',
  'object_type',
  'template_literal_type',
  'template_string',
  'tuple_type',
  'type_arguments',
];

function withSharedHeads(rules) {
  const result = { ...rules };
  for (const name of SHARED_HEAD_RULES) {
    const base = JavaScript.grammar.rules[name];
    const rule = rules[name] ?? ((_, previous) => previous);
    result[name] = ($, previous) => {
      const { wrap, last } = splitHead(rule($, previous));
      return wrap(seq($[headName(name)], last));
    };
    result[headName(name)] = ($) => splitHead(rule($, base)).head;
  }
  return result;
}

function sharedHeads($) {
  return {
    ...Object.fromEntries(SHARED_HEAD_RULES.map((name) => [name, [$[headName(name)]]])),
    arrow_function: [$._arrow_function_expression_head, $._arrow_function_block_head],
    string: [$._double_string_head, $._single_string_head],
  };
}

function headName(name) {
  return `${name.startsWith('_') ? '' : '_'}${name}_head`;
}

/**
 * Splits `rule` before its last required member: `wrap(seq(head, last))` matches what `rule` matches.
 *
 * @param {Rule} rule
 * @return {{ head: Rule, last: Rule, wrap: (rule: Rule) => Rule }}
 */
function splitHead(rule) {
  switch (rule.type) {
    case 'PREC':
    case 'PREC_LEFT':
    case 'PREC_RIGHT':
    case 'PREC_DYNAMIC': {
      const inner = splitHead(rule.content);
      return {
        head: { ...rule, content: inner.head },
        last: inner.last,
        wrap: (content) => ({ ...rule, content: inner.wrap(content) }),
      };
    }
    case 'CHOICE': {
      const parts = rule.members.map((member) => splitHead(member));
      if (parts.some((part) => splitEnding(part) !== splitEnding(parts[0]))) {
        throw new Error('The alternatives of a shared-head rule must end alike');
      }
      return { head: choice(...parts.map((part) => part.head)), last: parts[0].last, wrap: parts[0].wrap };
    }
    case 'SEQ': {
      const index = rule.members.findLastIndex((member) => !isOptional(member));
      const tail = rule.members.slice(index);
      if (tail.length === 1 && isSplittable(tail[0])) {
        const inner = splitHead(tail[0]);
        return { ...inner, head: seq(...rule.members.slice(0, index), inner.head) };
      }
      if (index < 1) throw new Error('A shared head must not be empty');
      return {
        head: seq(...rule.members.slice(0, index)),
        last: tail.length === 1 ? tail[0] : seq(...tail),
        wrap: (content) => content,
      };
    }
    default: {
      throw new Error(`Cannot split a ${rule.type} rule`);
    }
  }
}

function splitEnding({ last, wrap }) {
  return JSON.stringify(wrap(last));
}

function isOptional(rule) {
  return rule.type === 'REPEAT' || (rule.type === 'CHOICE' && rule.members.some((member) => member.type === 'BLANK'));
}

function isSplittable(rule) {
  return (
    ['SEQ', 'PREC', 'PREC_LEFT', 'PREC_RIGHT', 'PREC_DYNAMIC'].includes(rule.type) ||
    (rule.type === 'CHOICE' && rule.members.some((member) => isSplittable(member)))
  );
}

const ARROW_FUNCTION_HEADS = ['_arrow_function_expression_head', '_arrow_function_block_head'];

const STRING_HEADS = ['_double_string_head', '_single_string_head'];

// JavaScript's arrow function ends in a choice of bodies, each ending with the token that closes its function context,
// and in an optional `_completed_arrow_function`.
function arrowFunctionTail(rule) {
  const tails = sequences(rule).map((sequence) => ({ bodies: sequence.members.at(-2), end: sequence.members.at(-1) }));
  const [tail] = tails;
  if (tails.some((other) => JSON.stringify(other) !== JSON.stringify(tail)) || tail.bodies.members.length !== 2) {
    throw new Error('Every JavaScript arrow function must end in the same expression and block bodies');
  }
  return tail;
}

function arrowFunctionHead($, index) {
  const rule = JavaScript.grammar.rules.arrow_function;
  arrowFunctionTail(rule);
  const head = (sequence) =>
    seq(...sequence.members.slice(0, -2), ...sequence.members.at(-2).members[index].members.slice(0, -1));
  return choice(
    mapSequences(rule, head),
    mapSequences(replaceSymbol(rule, '_call_signature', $._arrow_call_signature), head)
  );
}

// The sequences that are alternatives of `rule`, below its precedences and choices.
function sequences(rule) {
  if (rule.content) return sequences(rule.content);
  return rule.type === 'CHOICE' ? rule.members.flatMap((member) => sequences(member)) : [rule];
}

function mapSequences(rule, transform) {
  if (rule.content) return { ...rule, content: mapSequences(rule.content, transform) };
  return rule.type === 'CHOICE'
    ? { ...rule, members: rule.members.map((member) => mapSequences(member, transform)) }
    : transform(rule);
}

function stringHead(index) {
  const { members } = JavaScript.grammar.rules.string;
  if (members.length !== STRING_HEADS.length) throw new Error('JavaScript strings must have two quote styles');
  return seq(...members[index].members.slice(0, -1));
}

function withExpressionOperands($, rule) {
  return replaceAliases(rule, { _binary_operand: $.expression, _unary_operand: $.expression });
}

function withoutAssignmentMembers(rule) {
  return withoutSymbol(withoutSymbol(rule, '_assignment_member'), '_assignment_subscript');
}

function withoutSymbol(rule, name) {
  return mapRule(rule, (part) =>
    part.type === 'CHOICE'
      ? { ...part, members: part.members.filter((member) => !referencesSymbol(member, name)) }
      : part
  );
}

function referencesSymbol(rule, name) {
  return (
    (rule.type === 'SYMBOL' && rule.name === name) ||
    (rule.members ?? []).some((member) => referencesSymbol(member, name)) ||
    (rule.content !== undefined && referencesSymbol(rule.content, name))
  );
}

// Replaces each alias of a symbol named in `replacements`, with the alias, by the given rule.
function replaceAliases(rule, replacements) {
  return mapRule(rule, (part) =>
    part.type === 'ALIAS' && part.content.type === 'SYMBOL' ? (replacements[part.content.name] ?? part) : part
  );
}

function replaceSymbol(rule, name, replacement) {
  return mapRule(rule, (part) => (part.type === 'SYMBOL' && part.name === name ? replacement : part));
}

function mapRule(rule, transform) {
  return transform({
    ...rule,
    ...(rule.members ? { members: rule.members.map((member) => mapRule(member, transform)) } : {}),
    ...(rule.content ? { content: mapRule(rule.content, transform) } : {}),
  });
}

function methodSignature($) {
  return functionContext((async) =>
    choice(
      ...[false, true].map((generator) =>
        seq(...methodModifiers($, async, generator), $[methodTailName('signature', async, generator)])
      )
    )
  );
}

function methodDefinition($, decorators) {
  return prec.left(
    functionContext((async) =>
      choice(
        ...[false, true].map((generator) =>
          seq(...methodModifiers($, async, generator, decorators), $[methodTailName('definition', async, generator)])
        )
      )
    )
  );
}

function methodTailName(kind, async, generator) {
  return `_${async ? 'async_' : ''}${generator ? 'generator_' : ''}method_${kind}_tail`;
}

function methodTails() {
  const rules = {};
  for (const async of [false, true]) {
    for (const generator of [false, true]) {
      rules[methodTailName('signature', async, generator)] = ($) =>
        seq(
          ...methodName($),
          functionScope(
            $,
            async,
            $._call_signature,
            generator ? 'generator_function' : 'function_signature',
            $._method_signature_end
          )
        );
      rules[methodTailName('definition', async, generator)] = ($) =>
        prec.left(
          seq(
            ...methodName($),
            choice(
              functionScope(
                $,
                async,
                seq($._call_signature, field('body', alias($._class_member_body, $.statement_block))),
                generator ? 'generator_function' : 'function_signature'
              ),
              ...(generator
                ? []
                : [
                    seq(
                      $._call_signature,
                      functionScope($, async, field('body', alias($._class_member_body, $.statement_block)), 'function')
                    ),
                  ])
            )
          )
        );
    }
  }
  return rules;
}

function methodModifiers($, async, generator, decorators) {
  return [
    ...(decorators ? [decorators] : []),
    optional($.accessibility_modifier),
    optional('static'),
    optional($.override_modifier),
    optional('readonly'),
    ...(async ? [alias($._async_keyword, 'async')] : []),
    ...(generator ? ['*'] : [optional(choice('get', 'set'))]),
  ];
}

function methodName($) {
  return [field('name', $._property_name), optional('?')];
}

function functionContext(makeRule) {
  return choice(makeRule(false), makeRule(true));
}

function functionScope($, async, content, kind = 'function_signature', end = $._function_context_end) {
  const name = kind === 'function' && !async ? 'sync_function' : `${async ? 'async_' : ''}${kind}`;
  return seq($[`_${name}_start`], content, end);
}

function decoratedExportClass($, abstract, ambient = false) {
  const keyword = abstract ? seq('abstract', 'class') : 'class';
  return prec.left(
    'declaration',
    seq(
      repeat1(field('decorator', $.decorator)),
      'export',
      ambient
        ? seq('declare', keyword, field('name', $._type_identifier))
        : choice(
            seq(keyword, field('name', $._type_identifier)),
            seq('default', keyword, field('name', optional($._type_identifier)))
          ),
      field('type_parameters', optional($.type_parameters)),
      $._class_heritage_and_body,
      optional($._automatic_semicolon)
    )
  );
}

function indexSignature($, kind = 'index') {
  const classMember = kind === 'class';
  const parameter = seq(
    field('name', choice($.identifier, alias($._reserved_identifier, $.identifier))),
    ':',
    field('index_type', $.type)
  );
  return seq(
    ...(classMember ? [optional('static')] : []),
    optional(
      classMember
        ? 'readonly'
        : seq(
            field('sign', optional(choice('-', '+'))),
            'readonly',
            ...(kind === 'mapped' ? [optional($._mapped_readonly_continuation)] : [])
          )
    ),
    '[',
    kind === 'mapped' ? $.mapped_type_clause : parameter,
    ']',
    field(
      'type',
      classMember
        ? $.type_annotation
        : choice($.type_annotation, $.omitting_type_annotation, $.adding_type_annotation, $.opting_type_annotation)
    )
  );
}

function templateLiteralType($) {
  const fragment = alias($._template_chars, $.string_fragment);
  const escape = alias($._template_escape_sequence, $.escape_sequence);
  return choice(
    seq(
      '`',
      repeat(choice(fragment, escape, $.escape_sequence, alias($._invalid_template_escape, $.escape_sequence))),
      '`'
    ),
    seq('`', repeat(choice(fragment, escape)), $.template_type, repeat(choice(fragment, escape, $.template_type)), '`')
  );
}
