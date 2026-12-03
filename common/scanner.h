#include "functionContext.h"
#include "../javascript/literal.h"
#include "tree_sitter/alloc.h"
#include "tree_sitter/parser.h"

#include <string.h>
#include "typeScriptKeywords.h"

enum TokenType {
    AUTOMATIC_SEMICOLON,
    TEMPLATE_CHARS,
    TERNARY_QMARK,
    HTML_COMMENT,
    LOGICAL_OR,
    ESCAPE_SEQUENCE,
    REGEX_PATTERN,
    JSX_TEXT,
    ARROW_FUNCTION_BLOCK_END,
    ARROW_FUNCTION_BLOCK_CONTINUATION,
    LINE_BREAK_ENDS_STATEMENT,
    LINE_BREAK_AFTER_BINDING,
    LINE_BREAK_AFTER_FIELD,
    LINE_BREAK_AFTER_MODIFIER,
    LINE_BREAK_BEFORE_ATTRIBUTES,
    STATEMENT_BOUNDARY,
    LINE_BREAK_AFTER_AWAIT,
    AWAIT_IDENTIFIER_LINE_BREAK,
    AWAIT_OPERAND_END,
    COMPLETED_ARROW_FUNCTION,
    AWAIT_YIELD_IDENTIFIER,
    AWAIT_YIELD_IDENTIFIER_START,
    AWAIT_YIELD_IDENTIFIER_CONTEXT,
    POSTFIX_UPDATE_END,
    AWAIT_KEYWORD,
    LET,
    SINGLE_STATEMENT_CONTEXT,
    RESOURCE_BINDING_START,
    RESOURCE_BINDING_CONTINUATION,
    PLAIN_RESOURCE_FOR_OF_CONTEXT,
    EXPORT_DEFAULT,
    EXPORT_DEFAULT_DECLARATION,
    DEFAULT_DECLARATION_START,
    REGEX_FLAGS_START,
    ARGUMENTLESS_NEW_END,
    CONSTRUCTOR_ASYNC_FUNCTION_START,
    SYNC_FUNCTION_START,
    ASYNC_FUNCTION_START,
    FUNCTION_CONTEXT_END,
    ARROW_CONTEXT_END,
    AWAIT_IDENTIFIER,
    GENERATOR_FUNCTION_START,
    ASYNC_GENERATOR_FUNCTION_START,
    YIELD_KEYWORD,
    YIELD_IDENTIFIER,
    FUNCTION_SIGNATURE_START,
    ASYNC_FUNCTION_SIGNATURE_START,
    CALL_ARGUMENTS_CONTEXT,
    ASYNC_KEYWORD,
    LINE_BREAK_BEFORE_FROM,
    CLASS_HERITAGE_END,
    CLASS_HERITAGE_YIELD_IDENTIFIER,
    CLASS_HERITAGE_AWAIT_IDENTIFIER,
    TEMPLATE_ESCAPE_SEQUENCE,
    DECLARATION_FUNCTION_KEYWORD,
    DECLARATION_CLASS_KEYWORD,
    FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON,
    TYPE_ARGUMENTS_END,
    TYPE_ARGUMENTS_END_BEFORE_EXPRESSION,
    NEW_TYPE_ARGUMENTS_END,
    TYPE_REFERENCE_ARGUMENTS_START,
    TYPE_IDENTIFIER_BEFORE_ANGLE,
    TYPE_MEMBER_SEMICOLON,
    HERITAGE_TYPE_START,
    HERITAGE_TYPE_END,
    KEYWORD_HERITAGE_ARGUMENTS_END,
    GLOBAL_DECLARATION_START,
    GLOBAL_DECLARATION_END,
    ERROR_RECOVERY,
    ABSTRACT_CONSTRUCTOR_PREFIX,
    JSX_CLOSING_RECOVERY_IDENTIFIER,
    PREDEFINED_PARAMETER_NAME,
    PREDEFINED_ANNOTATED_NAME,
    ARROW_PREDEFINED_RETURN_START,
    CONDITIONAL_PREDEFINED_PARAMETER_NAME,
    COMMENT_OPTIONAL_PARAMETER_MARKER,
    METHOD_SIGNATURE_END,
    FUNCTION_SIGNATURE_END,
    BARE_ASSERTION_CONTEXT,
    ANNOTATED_SIGNATURE_CONTEXT,
    TYPE_ASSERTION_CONTEXT,
    ADJACENT_TYPE_ANGLES,
    IMPORT_TYPE_ARGUMENTS_START,
    CLASS_EXTENDS_END,
    CLASS_EXTENDS_YIELD_IDENTIFIER,
    CLASS_EXTENDS_AWAIT_IDENTIFIER,
    CONST_ASSERTION_TYPE_SUFFIX,
    CONST_ASSERTION_NON_NULLABLE_SUFFIX,
    CONST_ASSERTION_NAME_END,
    CONST_ASSERTION_CONSEQUENCE_START,
    QUALIFIED_CONST_ASSERTION_END,
    AS_CONST_TYPE,
    AS_CONST_QUALIFIED_NAME,
    CONST_GENERIC_NAME,
    TYPE_ARGUMENT_START,
    TYPE_ARGUMENT_CONTINUATION_START,
    AS_LOOKUP_INDEX_START,
    ASSERTION_BINDING_IDENTIFIER_START,
    AS_INFER_CONSTRAINT_END,
    NON_POSTFIX_TYPE_SUFFIX_END,
    NONCONDITIONAL_INFER_NAME_END,
    NULLABLE_TYPE_START,
    AS_QUERY_TYPE_ARGUMENTS_START,
    AS_QUERY_NAME_END,
    AS_PARENTHESIZED_TYPE_END,
    AS_CONDITIONAL_LINE_BREAK,
    AS_TYPE_PREDICATE_START,
    AS_THIS_TYPE_PREDICATE_START,
    AS_ASSERTS_START,
    AS_ASSERTS_PREDICATE_START,
    TYPE_ARGUMENT_OPENING,
    JSDOC_UNKNOWN_TYPE_END,
    AS_CONST_ASSERTION,
    AS_PARENTHESIZED_TYPE_BOUNDARY,
    AS_LOOKUP_TYPE_BOUNDARY,
    AS_CONSTRAINT_TYPE_BOUNDARY,
    AS_CONSEQUENCE_TYPE_BOUNDARY,
    AS_TYPE_IDENTIFIER,
    AS_TYPE_REFERENCE_START,
    AS_NON_ARRAY_TYPE_REFERENCE_START,
    AS_TYPE_IDENTIFIER_BEFORE_ANGLE,
    AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE,
    AS_CONSTRUCTOR_TYPE_START,
    AS_RESERVED_TYPE_IDENTIFIER,
    AS_FORMAL_PARAMETER_BOUNDARY,
    AS_NON_ARRAY_TYPE_IDENTIFIER,
    AS_PUBLIC_IDENTIFIER,
    AS_OVERRIDE_IDENTIFIER,
    AS_PARAMETER_ARRAY_START,
    AS_PRIVATE_IDENTIFIER,
    AS_PROTECTED_IDENTIFIER,
    AS_UNIQUE_OPERAND_START,
    AS_QUERY_ROOT_START,
    AS_COMPOUND_TYPE_OPERAND_START,
    AS_INTERSECTION_TYPE_OPERAND_START,
    ESCAPED_TUPLE_LABEL,
    ESCAPED_FLOW_TUPLE_NAME,
    FLOW_TUPLE_REFERENCE_START,
    ASSERTION_LANGUAGE_BEGIN,
    FLOW_TUPLE_MEMBER_END,
    TYPESCRIPT_TYPE_OPERATOR,
    ASSERTION_LANGUAGE_END,
    MAPPED_READONLY_CONTINUATION,
    UNFINISHED_CLASS_EXTENDS_OPENING,
    KEYWORD_TYPE_PARAMETER_NAME,
};

static bool scan_let(TSLexer *lexer);
static bool scan_declaration_keyword(TSLexer *lexer, const bool *valid_symbols);
static bool scan_block_comment(TSLexer *lexer, bool *saw_newline, bool skip_contents, bool allow_line_breaks);
static bool scan_expression_trivia(TSLexer *lexer, bool *saw_newline, bool *scanned_comment);
static bool scan_async_start(TSLexer *lexer, char *keyword, unsigned capacity, const bool *valid_symbols);
static bool is_reserved_word(const char *name);
static bool assertion_binding_word_is_reserved(const char *word);

typedef struct {
    uint32_t depth;
    uint32_t flow_member_depth;
    uint32_t typescript_operator_depth;
} AssertionLanguage;

_Static_assert(FUNCTION_CONTEXT_PREFIX_SIZE == 5 + sizeof(AssertionLanguage), "Reserve the assertion state in the scanner buffer");

typedef struct {
    // Serialized because the parser restores the scanner from the state saved with each stack version's last
    // external token.
    // Nested await end tokens must not clear it before the enclosing statement consumes it.
    bool automatic_semicolon_pending;
    bool heritage_type_pending;
    bool default_declaration_pending;
    AssertionLanguage assertion_language;
    FunctionContext functions;
} Scanner;

static bool await_is_identifier(const Scanner *scanner);

static bool scan_export_default(Scanner *scanner, TSLexer *lexer);
static bool scan_default_trivia(TSLexer *lexer, bool allow_line_breaks, bool html_comments);
static bool scan_type_identifier_name(TSLexer *lexer, char *word, unsigned capacity, bool *ascii_word);
static bool scan_default_trivia_with_line_break(TSLexer *lexer, bool allow_line_breaks, bool html_comments, bool *line_break);
static void restart_after_jsx_whitespace(TSLexer *lexer);
static bool scan_jsx_closing_recovery_identifier(TSLexer *lexer);
static bool scan_type_parameter_prefix(TSLexer *lexer);
static bool scan_import_type_arguments_start(TSLexer *lexer);
static bool scan_adjacent_type_angles_after_opening(TSLexer *lexer, const bool *valid_symbols);

static inline void *external_scanner_create() { return ts_calloc(1, sizeof(Scanner)); }

static inline void external_scanner_destroy(void *payload) { ts_free(payload); }

static inline unsigned external_scanner_serialize(void *payload, char *buffer) {
    Scanner *scanner = (Scanner *)payload;
    bool assertion = scanner->assertion_language.depth != 0;
    unsigned prefix = assertion ? 3 + sizeof(AssertionLanguage) : 3;
    unsigned function_bytes = function_context_serialize(&scanner->functions, buffer + prefix);
    if (!function_bytes && !scanner->automatic_semicolon_pending && !scanner->heritage_type_pending &&
        !scanner->default_declaration_pending && !assertion) return 0;
    buffer[0] = (char)scanner->automatic_semicolon_pending;
    buffer[1] = (char)scanner->heritage_type_pending;
    buffer[2] = (char)(scanner->default_declaration_pending | (assertion << 1));
    if (assertion) memcpy(buffer + 3, &scanner->assertion_language, sizeof(AssertionLanguage));
    return prefix + function_bytes;
}

static inline void external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *scanner = (Scanner *)payload;
    scanner->automatic_semicolon_pending = length >= 1 && buffer[0];
    scanner->heritage_type_pending = length >= 2 && buffer[1];
    scanner->default_declaration_pending = length >= 3 && (buffer[2] & 1);
    unsigned prefix = 3;
    if (length >= 3 + sizeof(AssertionLanguage) && (buffer[2] & 2)) {
        memcpy(&scanner->assertion_language, buffer + 3, sizeof(AssertionLanguage));
        prefix += sizeof(AssertionLanguage);
    } else {
        scanner->assertion_language = (AssertionLanguage){0};
    }
    function_context_deserialize(&scanner->functions, length >= prefix ? buffer + prefix : buffer,
                                 length >= prefix ? length - prefix : 0);
}

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static inline bool is_line_terminator(int32_t c) {
    if ((uint32_t)c < 0x80) return c == '\n' || c == '\r';
    return c == 0x2028 || c == 0x2029;
}

// The characters of the whitespace class in the grammar's extras (which includes the line terminators). iswspace
// depends on the C library and locale and differs from that class.
static inline bool is_whitespace(int32_t c) {
    if ((uint32_t)c < 0x80) return c == ' ' || (uint32_t)(c - '\t') <= '\r' - '\t';
    switch (c) {
        case 0x85:
        case 0xA0:
        case 0x1680:
        case 0x200B:
        case 0x2028:
        case 0x2029:
        case 0x202F:
        case 0x205F:
        case 0x3000:
        case 0xFEFF:
            return true;
        default:
            return c >= 0x2000 && c <= 0x200A;
    }
}

// Counts the characters the grammar's identifiers may continue with (a backslash starts a `\u` escape), with every
// character from U+007F on other than whitespace, which suffices to tell `in` and `instanceof` from the identifiers they
// start.
static inline bool is_identifier_part(int32_t c) {
    if ((uint32_t)c < 0x7F) {
        return is_ascii_letter(c) || is_ascii_digit(c) || c == '_' || c == '$' || c == '\\';
    }
    return c >= 0x7F && !is_whitespace(c);
}

static inline int word_cmp(const char *a, const char *b) {
    unsigned i = 0;
    while (a[i] == b[i]) {
        if (!a[i]) return 0;
        i++;
    }
    return (unsigned char)a[i] - (unsigned char)b[i];
}

static const char EMPTY_WORD[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};

// `word` must point to a null-terminated buffer of at least `sizeof(TSKeyword)` bytes.
#define WORD_EQ(word, literal) \
    ((void)sizeof(char[sizeof(literal) <= sizeof(TSKeyword) ? 1 : -1]), \
     memcmp((word), (literal), sizeof(literal)) == 0)

static inline bool word_starts_with(const char *word, const char *prefix) {
    for (unsigned i = 0; prefix[i]; i++) {
        if (word[i] != prefix[i]) return false;
    }
    return true;
}

// `words` must be sorted in ascending unsigned-byte order.
static bool is_type_probe_word(const char *word, const TSKeyword *words, unsigned count) {
    unsigned char first = (unsigned char)word[0];
    if (!count || first < (unsigned char)words[0][0] || first > (unsigned char)words[count - 1][0]) return false;
    unsigned low = 0, high = count;
    while (low < high) {
        unsigned mid = low + (high - low) / 2;
        int cmp = word_cmp(word, words[mid]);
        if (cmp == 0) return true;
        if (cmp < 0) high = mid;
        else low = mid + 1;
    }
    return false;
}

#define WORD_IN_SORTED_LIST(word, list) is_type_probe_word((word), (list), sizeof(list) / sizeof((list)[0]))

// Consumes the lookahead while it matches `word`, and returns whether the whole word matched and ends there.
static bool scan_word(TSLexer *lexer, const char *word, bool skip_contents) {
    for (; *word; word++) {
        if (lexer->lookahead != *word) {
            return false;
        }
        lexer->advance(lexer, skip_contents);
    }
    return !is_identifier_part(lexer->lookahead);
}

typedef enum {
    NO_COMMENT,
    COMMENT,
    COMMENT_WITH_LINE_TERMINATOR,
} CommentResult;

// Skips the comment that the `/` at the lookahead starts, if any. A line comment ends before its line terminator, which
// the caller then sees; a block comment reports whether it contains one, since it then separates lines as well.
static CommentResult skip_comment(TSLexer *lexer, bool *scanned_comment, bool skip_input) {
    lexer->advance(lexer, skip_input);
    if (lexer->lookahead == '/') {
        while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
            lexer->advance(lexer, skip_input);
        }
        *scanned_comment = true;
        return COMMENT;
    }
    if (lexer->lookahead != '*') {
        return NO_COMMENT;
    }
    lexer->advance(lexer, skip_input);
    bool saw_line_terminator = false;
    scan_block_comment(lexer, &saw_line_terminator, skip_input, true);
    *scanned_comment = true;
    return saw_line_terminator ? COMMENT_WITH_LINE_TERMINATOR : COMMENT;
}

// Returns false at a `/` that starts no comment.
static bool scan_type_whitespace_and_comments(TSLexer *lexer, bool *scanned_comment, bool skip_input) {
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            lexer->advance(lexer, skip_input);
        }
        if (lexer->lookahead != '/') {
            return true;
        }
        if (skip_comment(lexer, scanned_comment, skip_input) == NO_COMMENT) {
            return false;
        }
    }
}

typedef enum {
    REJECT,     // Semicolon is illegal, ie a syntax error occurred
    NO_NEWLINE, // Unclear if semicolon will be legal, continue
    ACCEPT,     // Semicolon is legal, assuming a comment was encountered
    // The probe crossed a comment-related line break, so ASI cannot rely on finding it at the current lookahead.
    ACCEPT_AFTER_COMMENT_LINE_BREAK,
    ACCEPT_AFTER_COMMENT_LINE_BREAK_BEFORE_SLASH,
} WhitespaceResult;

/**
 * @param consume If false, only consume enough to check if comment indicates semicolon-legality
 */
// code-gauge-allow functionCognitiveComplexity -- Trivia comment and newline decisions share the same lexer cursor and consumption mode.
static WhitespaceResult scan_whitespace_and_comments(TSLexer *lexer, bool *scanned_content, bool consume, bool skip_contents) {
    bool saw_comment_newline = false;
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            lexer->advance(lexer, skip_contents);
        }
        if (lexer->lookahead != '/') return ACCEPT;
        lexer->advance(lexer, skip_contents);
        if (lexer->lookahead == '/') {
            lexer->advance(lexer, skip_contents);
            while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
                lexer->advance(lexer, skip_contents);
            }
            saw_comment_newline |= is_line_terminator(lexer->lookahead);
            *scanned_content = true;
            continue;
        }
        if (lexer->lookahead != '*') {
            *scanned_content = true;
            return !consume && saw_comment_newline ? ACCEPT_AFTER_COMMENT_LINE_BREAK_BEFORE_SLASH : REJECT;
        }
        lexer->advance(lexer, skip_contents);
        if (!scan_block_comment(lexer, &saw_comment_newline, skip_contents, true)) return ACCEPT;
        *scanned_content = true;
        if (!consume && lexer->lookahead != '/') {
            return saw_comment_newline ? ACCEPT_AFTER_COMMENT_LINE_BREAK : NO_NEWLINE;
        }
    }
}

static bool scan_block_comment(TSLexer *lexer, bool *saw_newline, bool skip_contents, bool allow_line_breaks) {
    while (!lexer_eof(lexer)) {
        if (lexer->lookahead == '*') {
            lexer->advance(lexer, skip_contents);
            if (lexer->lookahead == '/') {
                lexer->advance(lexer, skip_contents);
                return true;
            }
            continue;
        }
        if (is_line_terminator(lexer->lookahead)) {
            if (!allow_line_breaks) return false;
            if (saw_newline) *saw_newline = true;
        }
        lexer->advance(lexer, skip_contents);
    }
    return false;
}

// Called after an arrow function's block body and a line break: such a function cannot be continued by a member
// access, call, or operator, so the statement ends unless a `,` continues the list, a `;` ends it explicitly, or a `?`
// continues an enclosing conditional expression (`a ? b : () => {}` then `? c : d`, which V8 accepts).
static bool ends_statement_after_block_arrow(TSLexer *lexer, bool *scanned_content) {
    // REJECT means a `/` that starts no comment, i.e. a regex.
    if (scan_whitespace_and_comments(lexer, scanned_content, true, true) == REJECT) {
        return true;
    }
    return lexer->lookahead != ',' && lexer->lookahead != ';' && lexer->lookahead != '?';
}

// What a line break after the preceding token means, told by the sentinel external tokens that the grammar allows
// only at these positions; the scanner never emits them.
typedef enum {
    // Decided by the characters that follow.
    LINE_BREAK_BY_NEXT_TOKEN,
    // After restricted statement keywords or a completed type member; type operators may still continue a member.
    LINE_BREAK_ENDS,
    LINE_BREAK_AFTER_BINDING_NAME,
    LINE_BREAK_AFTER_FIELD_NAME,
    // After `static` at the start of a class member: a line break continues the member unless a `}`, a `@` (decorators
    // precede modifiers), or the end of input follows, which leaves a field named `static`.
    LINE_BREAK_AFTER_MODIFIER_WORD,
    // After `get` or `set` at the start of a class member: as after `static`, except that a `*` also ends the field,
    // since an accessor cannot be a generator.
    LINE_BREAK_AFTER_ACCESSOR_WORD,
    // After the source of an import or re-export: only the `with` of its attributes continues it.
    LINE_BREAK_BEFORE_IMPORT_ATTRIBUTES,
    // After a local export clause: only the `from` of a re-export continues it.
    LINE_BREAK_BEFORE_FROM_CLAUSE,
    LINE_BREAK_AFTER_AWAIT_KEYWORD,
    LINE_BREAK_AWAIT_OPERAND,
} LineBreakRule;

static bool scan_after_line_break(TSLexer *lexer, const bool *valid_symbols, bool after_block_arrow, LineBreakRule rule, bool *scanned_content, bool before_slash);
static bool scan_identifier(TSLexer *lexer, char *word, unsigned capacity, bool skip_contents);
static bool follows_yield_operand(TSLexer *lexer);
static bool scan_resource_binding(TSLexer *lexer, bool plain_for_of, bool after_line_break, bool *infix_operator);

// code-gauge-allow functionNcss -- ASI state machine shares lookahead and comment-break state across branches.
// code-gauge-allow functionParameterCount -- ASI probes pass caller context flags without allocating state structs.
static bool scan_automatic_semicolon(TSLexer *lexer, const bool *valid_symbols, bool comment_condition, bool after_block_arrow,
                                     LineBreakRule rule, bool *scanned_content, bool *before_line_break, bool allow_resource_binding) {
    *before_line_break = false;
    lexer->result_symbol = AUTOMATIC_SEMICOLON;
    lexer->mark_end(lexer);
    bool line_break_in_comment = false;
    bool resource_line_break = false;

    for (;;) {
        if (lexer_eof(lexer)) {
            return true;
        }

        if (lexer->lookahead == '/') {
            WhitespaceResult result = scan_whitespace_and_comments(lexer, scanned_content, false, true);
            if (result == REJECT) {
                return false;
            }
            if (result == ACCEPT_AFTER_COMMENT_LINE_BREAK_BEFORE_SLASH) {
                return scan_after_line_break(lexer, valid_symbols, after_block_arrow, rule, scanned_content, true);
            }

            if (after_block_arrow && lexer_eof(lexer)) {
                return true;
            }

            if (result == NO_NEWLINE && rule == LINE_BREAK_AFTER_AWAIT_KEYWORD) {
                return false;
            }
            if (result == ACCEPT || result == ACCEPT_AFTER_COMMENT_LINE_BREAK) {
                resource_line_break = true;
                if (after_block_arrow || rule != LINE_BREAK_BY_NEXT_TOKEN) {
                    return scan_after_line_break(lexer, valid_symbols, after_block_arrow, rule, scanned_content, false);
                }
                if (comment_condition) {
                    return scan_after_line_break(lexer, valid_symbols, false, rule, scanned_content, false);
                }
                if (result == ACCEPT && is_line_terminator(lexer->lookahead)) {
                    return false;
                }
                line_break_in_comment = result == ACCEPT_AFTER_COMMENT_LINE_BREAK;
            }
        }

        if (lexer->lookahead == '}') {
            // Automatic semicolon insertion breaks detection of object patterns
            // in a typed context:
            //   type F = ({a}: {a: number}) => number;
            // Therefore, disable automatic semicolons when followed by typing
            do {
                skip(lexer);
            } while (is_whitespace(lexer->lookahead));
            if (lexer->lookahead == ':') {
                return valid_symbols[LOGICAL_OR]; // Don't return false if we're in a ternary by checking if || is valid
            }
            return true;
        }

        if (lexer->is_at_included_range_start(lexer)) {
            return true;
        }

        if (is_line_terminator(lexer->lookahead)) {
            break;
        }

        if (!is_whitespace(lexer->lookahead)) {
            *before_line_break = true;
            if (allow_resource_binding && !resource_line_break && is_identifier_part(lexer->lookahead) &&
                !is_ascii_digit(lexer->lookahead)) {
                *scanned_content = true;
                if (scan_resource_binding(lexer, false, false, NULL)) {
                    lexer->result_symbol = RESOURCE_BINDING_START;
                    return true;
                }
                return false;
            }
            // Otherwise tree-sitter consumes the comments and calls the scanner again after them.
            return line_break_in_comment && scan_after_line_break(lexer, valid_symbols, false, rule, scanned_content, false);
        }

        skip(lexer);
    }

    skip(lexer);
    return scan_after_line_break(lexer, valid_symbols, after_block_arrow, rule, scanned_content, false);
}

static bool follows_mapped_readonly(TSLexer *lexer) {
    advance(lexer);
    if (!scan_default_trivia(lexer, true, false)) return false;
    char name[16];
    bool ascii = false;
    if (!scan_type_identifier_name(lexer, name, sizeof(name), &ascii) || !scan_default_trivia(lexer, true, false)) return false;
    return scan_identifier(lexer, name, sizeof(name), false) && WORD_EQ(name, "in");
}

// code-gauge-allow duplicateLines -- Punctuation switch mirrors operator delimiters with ASI-specific return values.
static bool scan_after_line_break(TSLexer *lexer, const bool *valid_symbols, bool after_block_arrow, LineBreakRule rule,
                                  bool *scanned_content, bool before_slash) {
    if (after_block_arrow) {
        return before_slash || ends_statement_after_block_arrow(lexer, scanned_content);
    }

    // REJECT means a `/` that starts no comment.
    before_slash = before_slash || scan_whitespace_and_comments(lexer, scanned_content, true, true) == REJECT;
    if (!before_slash && valid_symbols[MAPPED_READONLY_CONTINUATION] && lexer->lookahead == '[') {
        *scanned_content = true;
        return !follows_mapped_readonly(lexer);
    }
    // A `;` at the start of the next line ends the statement itself.
    if (!before_slash && lexer->lookahead == ';') {
        return false;
    }
    switch (rule) {
        case LINE_BREAK_AWAIT_OPERAND:
            return false;
        case LINE_BREAK_AFTER_AWAIT_KEYWORD:
            if (!before_slash && lexer->lookahead == '{') {
                lexer->result_symbol = AWAIT_IDENTIFIER_LINE_BREAK;
                return true;
            }
            if (before_slash) {
                return false;
            }
            if (is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) {
                *scanned_content = true;
                char word[16] = {0};
                bool ascii_word = scan_identifier(lexer, word, sizeof(word), true);
                if (ascii_word && WORD_EQ(word, "yield")) {
                    if (follows_yield_operand(lexer)) {
                        return true;
                    }
                    lexer->result_symbol = AWAIT_YIELD_IDENTIFIER_START;
                    return true;
                }
                bool followed_by_trivia = scan_whitespace_and_comments(lexer, scanned_content, true, true) != REJECT;
                if (followed_by_trivia && lexer->lookahead == ':') {
                    return true;
                }
                if (ascii_word && WORD_EQ(word, "async") && is_identifier_part(lexer->lookahead)) {
                    char parameter[16] = {0};
                    scan_identifier(lexer, parameter, sizeof(parameter), true);
                    scan_whitespace_and_comments(lexer, scanned_content, true, true);
                }
                if (ascii_word && WORD_EQ(word, "async") && lexer->lookahead == '(') {
                    lexer->result_symbol = AWAIT_IDENTIFIER_LINE_BREAK;
                    return true;
                }
                if (lexer->lookahead == '=') {
                    skip(lexer);
                    return lexer->lookahead != '=';
                }
                if (!ascii_word) {
                    lexer->result_symbol = AWAIT_IDENTIFIER_LINE_BREAK;
                    return true;
                }
                if (WORD_EQ(word, "import")) {
                    return lexer->lookahead != '(' && lexer->lookahead != '.';
                }
                if ((WORD_EQ(word, "using") || WORD_EQ(word, "let") ||
                     (WORD_EQ(word, "namespace") && followed_by_trivia)) && is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) {
                    char binding[16] = {0};
                    bool ascii_binding = scan_identifier(lexer, binding, sizeof(binding), true);
                    return !ascii_binding || (!WORD_EQ(binding, "in") && !WORD_EQ(binding, "instanceof"));
                }
                static const TSKeyword statements[] = {
                    "break", "case", "catch", "const", "continue", "debugger", "default", "do", "else", "enum",
                    "export", "finally", "for", "if", "return", "switch",
                    "throw", "try", "var", "while", "with",
                };
                if (WORD_IN_SORTED_LIST(word, statements)) {
                    return true;
                }
                lexer->result_symbol = AWAIT_IDENTIFIER_LINE_BREAK;
                return true;
            }
            switch (lexer->lookahead) {
                case '.':
                case '{':
                case '[':
                case '(':
                case '`':
                case '\'':
                case '"':
                case '/':
                case '+':
                case '-':
                case '!':
                case '~':
                case '<':
                    return false;
                default:
                    if (is_ascii_digit(lexer->lookahead)) {
                        return false;
                    }
                    break;
            }
            break;
        case LINE_BREAK_ENDS:
            // A token that can start a statement starts the next one; any other token is left to the rules below,
            // which keep a bare `yield` continued by an enclosing `,` or `:`, and `yield` as a script's identifier
            // continued by an operator.
            switch (lexer->lookahead) {
                case '`':
                case '[':
                case '(':
                case '+':
                case '-':
                case '<':
                    return true;
                default:
                    if (before_slash) {
                        return true;
                    }
                    break;
            }
            break;
        case LINE_BREAK_AFTER_BINDING_NAME:
            // A type annotation may also follow on the next line.
            return before_slash || (lexer->lookahead != '=' && lexer->lookahead != ',' && lexer->lookahead != ':');
        case LINE_BREAK_AFTER_FIELD_NAME:
            // Besides an initializer and a method's parameters, a `?`, a type annotation, or a method's type
            // parameters may follow on the next line; a `!` must stay on the name's line.
            switch (lexer->lookahead) {
                case '=':
                case '(':
                case '<':
                case '?':
                case ':':
                    return before_slash;
                default:
                    return true;
            }
        case LINE_BREAK_AFTER_MODIFIER_WORD:
            return !before_slash && (lexer->lookahead == '}' || lexer->lookahead == '@' || lexer_eof(lexer));
        case LINE_BREAK_BEFORE_FROM_CLAUSE:
            return before_slash || !scan_word(lexer, "from", true);
        case LINE_BREAK_BEFORE_IMPORT_ATTRIBUTES:
            if (before_slash || !scan_word(lexer, "with", true)) return true;
            return scan_whitespace_and_comments(lexer, scanned_content, true, true) == REJECT || lexer->lookahead != '{';
        case LINE_BREAK_AFTER_ACCESSOR_WORD:
            return !before_slash && (lexer->lookahead == '}' || lexer->lookahead == '@' || lexer->lookahead == '*' ||
                                     lexer_eof(lexer));
        default:
            break;
    }
    if (before_slash) {
        return !valid_symbols[LOGICAL_OR] && !valid_symbols[ERROR_RECOVERY];
    }
    if (valid_symbols[TYPE_ASSERTION_CONTEXT] && !valid_symbols[ERROR_RECOVERY] &&
        (lexer->lookahead == '(' || lexer->lookahead == '[' || lexer->lookahead == '`')) {
        return true;
    }
    if (!valid_symbols[LOGICAL_OR] &&
        (lexer->lookahead == '`' || lexer->lookahead == '<' || lexer->lookahead == '+' || lexer->lookahead == '-')) {
        return true;
    }

    switch (lexer->lookahead) {
        case '`':
        case ',':
        case ':':
        case ';':
        case '*':
        case '%':
        case '>':
        case '<':
        case '=':
        case '?':
        case '^':
        case '|':
        case '&':
        case '/':
            return false;

        case '.':
            skip(lexer);
            return is_ascii_digit(lexer->lookahead);

        case '{':
            if (valid_symbols[FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON]) {
                return false;
            }
            break;

            // Don't insert a semicolon before a '[' or '(', unless we're parsing
            // a type. Detect whether we're parsing a type or an expression using
            // the validity of a binary operator token.
        case '(':
        case '[':
            if (valid_symbols[LOGICAL_OR]) {
                return false;
            }
            break;

        // Insert a semicolon before `--` and `++`, but not before binary `+` or `-`.
        case '+':
            skip(lexer);
            return lexer->lookahead == '+';
        case '-':
            skip(lexer);
            return lexer->lookahead == '-';

        // Don't insert a semicolon before `!=`, but do insert one before a unary `!`.
        case '!':
            skip(lexer);
            return lexer->lookahead != '=';

        // A type member may be named in or instanceof. In an expression, either whole word continues the previous line.
        case 'i':
            if (valid_symbols[TYPE_MEMBER_SEMICOLON] || !valid_symbols[LOGICAL_OR]) return true;
            skip(lexer);

            if (lexer->lookahead != 'n') {
                return true;
            }
            skip(lexer);

            if (!is_identifier_part(lexer->lookahead)) {
                return false;
            }

            for (unsigned i = 0; i < 8; i++) {
                if (lexer->lookahead != "stanceof"[i]) {
                    return true;
                }
                skip(lexer);
            }

            if (!is_identifier_part(lexer->lookahead)) {
                return false;
            }
            break;

        default:
            break;
    }

    return true;
}

static bool skip_same_line_yield_trivia(TSLexer *lexer, bool *slash_operand);
static bool scan_identifier_body(TSLexer *lexer, char *word, unsigned capacity, bool skip_contents, bool strict_escape, bool *ascii_word);
static void skip_identifier_escape(TSLexer *lexer, bool skip_contents);
static bool scan_type_identifier_escape(TSLexer *lexer);

static bool follows_yield_operand(TSLexer *lexer) {
    bool slash_operand = false;
    if (!skip_same_line_yield_trivia(lexer, &slash_operand)) return false;
    if (slash_operand) return true;
    if (is_identifier_part(lexer->lookahead)) {
        char word[16] = {0};
        bool ascii_word = scan_identifier(lexer, word, sizeof(word), true);
        return !ascii_word || (!WORD_EQ(word, "in") && !WORD_EQ(word, "instanceof"));
    }
    if (lexer->lookahead == '.') {
        skip(lexer);
        return is_ascii_digit(lexer->lookahead);
    }
    if (lexer->lookahead == '+' || lexer->lookahead == '-') {
        int32_t sign = lexer->lookahead;
        skip(lexer);
        if (lexer->lookahead != sign) return false;
        skip(lexer);
        bool scanned_content = false;
        scan_whitespace_and_comments(lexer, &scanned_content, true, true);
        return !lexer_eof(lexer) && lexer->lookahead != ';' && lexer->lookahead != '}' && lexer->lookahead != ')' &&
               lexer->lookahead != ']' && lexer->lookahead != ',' && lexer->lookahead != ':';
    }
    return lexer->lookahead == '*' || lexer->lookahead == ':' || lexer->lookahead == '(' ||
           lexer->lookahead == '[' || lexer->lookahead == '{' || lexer->lookahead == '`' ||
           lexer->lookahead == '\'' || lexer->lookahead == '"' || lexer->lookahead == '!' || lexer->lookahead == '~';
}

static bool skip_same_line_yield_trivia(TSLexer *lexer, bool *slash_operand) {
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            if (is_line_terminator(lexer->lookahead)) return false;
            skip(lexer);
        }
        if (lexer->lookahead != '/') return true;
        skip(lexer);
        if (lexer->lookahead == '/') return false;
        if (lexer->lookahead != '*') {
            *slash_operand = true;
            return true;
        }
        skip(lexer);
        if (!scan_block_comment(lexer, NULL, true, false)) return false;
    }
}

static bool scan_identifier(TSLexer *lexer, char *word, unsigned capacity, bool skip_contents) {
    bool ascii_word = true;
    scan_identifier_body(lexer, word, capacity, skip_contents, false, &ascii_word);
    return ascii_word;
}

static bool scan_identifier_body(TSLexer *lexer, char *word, unsigned capacity, bool skip_contents, bool strict_escape, bool *ascii_word) {
    unsigned length = 0;
    *ascii_word = true;
    while (is_identifier_part(lexer->lookahead)) {
        if (lexer->lookahead == '\\') {
            *ascii_word = false;
            if (!strict_escape) {
                skip_identifier_escape(lexer, skip_contents);
                continue;
            }
            if (!scan_type_identifier_escape(lexer)) {
                word[length] = '\0';
                return false;
            }
            continue;
        }
        if (lexer->lookahead > 0x7F || length == capacity - 1) *ascii_word = false;
        else word[length++] = (char)lexer->lookahead;
        lexer->advance(lexer, skip_contents);
    }
    word[length] = '\0';
    return true;
}

static void skip_identifier_escape(TSLexer *lexer, bool skip_contents) {
    lexer->advance(lexer, skip_contents);
    if (lexer->lookahead != 'u') return;
    lexer->advance(lexer, skip_contents);
    if (lexer->lookahead != '{') return;
    lexer->advance(lexer, skip_contents);
    while (hex_digit_value(lexer->lookahead) >= 0) {
        lexer->advance(lexer, skip_contents);
    }
    if (lexer->lookahead == '}') {
        lexer->advance(lexer, skip_contents);
    }
}

static bool question_mark_can_start_ternary(TSLexer *lexer) {
    if (lexer->lookahead != '.') return true;
    advance(lexer);
    return is_ascii_digit(lexer->lookahead);
}

static bool scan_question_mark(TSLexer *lexer, const bool *valid_symbols) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    if (lexer->lookahead != '?') return false;
    advance(lexer);
    if (lexer->lookahead == '?') return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = TERNARY_QMARK;
    while (is_whitespace(lexer->lookahead)) advance(lexer);

    bool comment_candidate = valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER] &&
        !valid_symbols[ERROR_RECOVERY] && lexer->lookahead == '/';
    if (comment_candidate && scan_default_trivia(lexer, true, false) &&
        (lexer->lookahead == ':' || lexer->lookahead == ')' || lexer->lookahead == ',')) {
        lexer->result_symbol = COMMENT_OPTIONAL_PARAMETER_MARKER;
        return true;
    }
    if (comment_candidate) return valid_symbols[TERNARY_QMARK];
    if (lexer->lookahead == ':' || lexer->lookahead == ')' || lexer->lookahead == ',') return false;
    return valid_symbols[TERNARY_QMARK] && question_mark_can_start_ternary(lexer);
}

static bool scan_html_comment(TSLexer *lexer, bool opening_advanced) {
    while (is_whitespace(lexer->lookahead)) {
        skip(lexer);
    }

    if (!opening_advanced && lexer->lookahead != '<' && lexer->lookahead != '-') return false;
    const char *prefix = opening_advanced ? "!--" : lexer->lookahead == '<' ? "<!--" : "-->";
    for (; *prefix; prefix++) {
        if (lexer->lookahead != *prefix) return false;
        advance(lexer);
    }

    while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
        advance(lexer);
    }

    lexer->result_symbol = HTML_COMMENT;
    lexer->mark_end(lexer);

    return true;
}

static bool scan_adjacent_type_angles_suffix(TSLexer *lexer, const bool *valid_symbols) {
    if (lexer->lookahead == '!' && valid_symbols[HTML_COMMENT] && !valid_symbols[LOGICAL_OR] && !valid_symbols[ERROR_RECOVERY] &&
        !valid_symbols[ESCAPE_SEQUENCE] && !valid_symbols[REGEX_PATTERN]) return scan_html_comment(lexer, true);
    return scan_adjacent_type_angles_after_opening(lexer, valid_symbols);
}

static bool scan_adjacent_type_angles_after_opening(TSLexer *lexer, const bool *valid_symbols) {
    if (lexer->lookahead != '<') return false;
    advance(lexer);
    if (lexer->lookahead == '=') return false;
    if (!scan_type_parameter_prefix(lexer) || !valid_symbols[ADJACENT_TYPE_ANGLES]) return false;
    lexer->result_symbol = ADJACENT_TYPE_ANGLES;
    return true;
}

static bool scan_type_parameter_prefix(TSLexer *lexer) {
    if (!scan_default_trivia(lexer, true, true) || !is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char word[16] = {0};
    bool ascii_word = scan_identifier(lexer, word, sizeof(word), false);
    if (!scan_default_trivia(lexer, true, false)) return false;
    if (is_identifier_part(lexer->lookahead)) {
        if (ascii_word && (WORD_EQ(word, "const") || WORD_EQ(word, "in") || WORD_EQ(word, "out"))) return true;
        char next[16] = {0};
        return scan_identifier(lexer, next, sizeof(next), false) && WORD_EQ(next, "extends");
    }
    if (lexer->lookahead == '<') {
        advance(lexer);
        return lexer->lookahead == '!';
    }
    return lexer->lookahead == '>' || lexer->lookahead == ',' || lexer->lookahead == '=' || lexer->lookahead == ':';
}

// The reserved words that TypeScript does not read as the start of an expression: after type arguments, they end the
// type arguments like a token that cannot start an expression, while `in`, `instanceof`, `as`, and `satisfies` end them
// as binary operators.
static const TSKeyword WORDS_ENDING_TYPE_ARGUMENTS[] = {
    "as",     "break", "case",      "catch",  "const", "continue", "debugger", "default", "do",
    "else",   "enum",  "export",    "extends", "finally", "for",   "if",       "in",      "instanceof",
    "return", "satisfies", "switch", "throw", "try",   "var",      "while",    "with",
};

typedef enum {
    TYPE_ARGUMENTS_REJECTED,
    TYPE_ARGUMENTS_KEPT,
    // Kept before a token that may start an expression, which comparisons could then read as their right operand.
    TYPE_ARGUMENTS_KEPT_BEFORE_EXPRESSION,
} TypeArgumentsEnd;

// Decides, after the `>` of type arguments in an expression, whether TypeScript keeps them as type arguments rather
// than reading the `<` and `>` as comparisons (`canFollowTypeArgumentsInExpression` in TypeScript's parser): a line
// break, a binary operator, or a token that cannot start an expression must follow, and never `<`, `>`, `+`, or `-`.
// A `(` or a template literal also keeps them, but there the grammar's call and `new` rules take the type arguments
// instead of these tokens. TypeScript reads a `>` that `=` or `>` immediately follows as part of `>=` or `>>`, so it
// closes no type arguments.
//
// After `new A<T>`, a `.` or `[` continues the constructor (`new A<T>\n[0]` constructs `A<T>[0]`), so the scanner then
// ends the type arguments of an instantiation expression in the constructor rather than those of the `new`.
static TypeArgumentsEnd scan_type_arguments_end_context(TSLexer *lexer, bool *continues_member);

static bool scan_type_arguments_end(TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    bool continues_member = false;
    TypeArgumentsEnd end = scan_type_arguments_end_context(lexer, &continues_member);
    if (end == TYPE_ARGUMENTS_REJECTED) {
        return false;
    }
    if (valid_symbols[NEW_TYPE_ARGUMENTS_END] && !(continues_member && valid_symbols[TYPE_ARGUMENTS_END])) {
        lexer->result_symbol = NEW_TYPE_ARGUMENTS_END;
    } else {
        lexer->result_symbol =
            end == TYPE_ARGUMENTS_KEPT_BEFORE_EXPRESSION ? TYPE_ARGUMENTS_END_BEFORE_EXPRESSION : TYPE_ARGUMENTS_END;
    }
    return true;
}

static TypeArgumentsEnd scan_type_arguments_end_context(TSLexer *lexer, bool *continues_member) {
    if (lexer->lookahead == '=' || lexer->lookahead == '>') {
        return TYPE_ARGUMENTS_REJECTED;
    }

    bool line_break = false;
    for (;;) {
        if (is_whitespace(lexer->lookahead)) {
            line_break |= is_line_terminator(lexer->lookahead);
            skip(lexer);
        } else if (lexer->lookahead == '/') {
            bool scanned_comment = false;
            CommentResult result = skip_comment(lexer, &scanned_comment, true);
            if (result == NO_COMMENT) {
                // TypeScript reads a `/` as a division, which keeps the type arguments, and a `/=` as the start of a
                // regex, which keeps them only after a line break. Either may also start a regex that comparisons read.
                if (lexer->lookahead != '=' || line_break) {
                    return TYPE_ARGUMENTS_KEPT_BEFORE_EXPRESSION;
                }
                return TYPE_ARGUMENTS_REJECTED;
            }
            line_break |= result == COMMENT_WITH_LINE_TERMINATOR;
        } else {
            break;
        }
    }
    TypeArgumentsEnd before_expression = line_break ? TYPE_ARGUMENTS_KEPT_BEFORE_EXPRESSION : TYPE_ARGUMENTS_REJECTED;

    switch (lexer->lookahead) {
        case '(':
        case '`':
        case '>':
            return TYPE_ARGUMENTS_REJECTED;
        case '<':
            skip(lexer);
            return lexer->lookahead == '<' || lexer->lookahead == '=' ? TYPE_ARGUMENTS_KEPT : TYPE_ARGUMENTS_REJECTED;
        case '+':
        case '-': {
            int32_t sign = lexer->lookahead;
            skip(lexer);
            // `++` and `--` start an expression, `+=` and `-=` cannot.
            if (lexer->lookahead == '=') {
                return TYPE_ARGUMENTS_KEPT;
            }
            return lexer->lookahead == sign ? before_expression : TYPE_ARGUMENTS_REJECTED;
        }
        case '.':
            skip(lexer);
            if (lexer->lookahead == '.') {
                return TYPE_ARGUMENTS_KEPT;
            }
            // `.5` is a number.
            if (is_ascii_digit(lexer->lookahead)) {
                return before_expression;
            }
            *continues_member = true;
            return TYPE_ARGUMENTS_KEPT;
        case '[':
            *continues_member = true;
            return before_expression;
        case '!':
            skip(lexer);
            return lexer->lookahead == '=' ? TYPE_ARGUMENTS_KEPT : before_expression;
        case '{':
        case '~':
        case '\'':
        case '"':
        case '#':
        case '@':
            return before_expression;
        default:
            break;
    }
    if (lexer_eof(lexer) || !is_identifier_part(lexer->lookahead)) {
        return TYPE_ARGUMENTS_KEPT;
    }
    if (is_ascii_digit(lexer->lookahead)) {
        return before_expression;
    }

    char word[16];
    unsigned length = 0;
    while (lexer->lookahead >= 'a' && lexer->lookahead <= 'z' && length < sizeof(word) - 1) {
        word[length++] = (char)lexer->lookahead;
        skip(lexer);
    }
    word[length] = '\0';
    if (length == 0 || is_identifier_part(lexer->lookahead)) {
        return before_expression;
    }
    if (WORD_EQ(word, "import")) {
        // `import` starts an expression only as `import(...)`, `import.meta`, or `import<T>` (an error TypeScript
        // recovers from).
        bool scanned_comment = false;
        if (scan_type_whitespace_and_comments(lexer, &scanned_comment, true) &&
            (lexer->lookahead == '(' || lexer->lookahead == '.' || lexer->lookahead == '<')) {
            return before_expression;
        }
        return TYPE_ARGUMENTS_KEPT;
    }
    if (WORD_IN_SORTED_LIST(word, WORDS_ENDING_TYPE_ARGUMENTS)) {
        return TYPE_ARGUMENTS_KEPT;
    }
    return before_expression;
}

static int32_t scan_identifier_character(TSLexer *lexer) {
    int32_t character = lexer->lookahead;
    advance(lexer);
    if (character != '\\') return character;
    if (lexer->lookahead != 'u') return -1;
    advance(lexer);
    bool braced = lexer->lookahead == '{';
    if (braced) advance(lexer);
    uint32_t value = 0;
    unsigned digits = 0;
    while (braced ? lexer->lookahead != '}' : digits < 4) {
        int32_t digit = hex_digit_value(lexer->lookahead);
        if (digit < 0 || value > 0x10FFFF / 16) return -1;
        value = value * 16 + (uint32_t)digit;
        if (value > 0x10FFFF) return -1;
        digits++;
        advance(lexer);
    }
    if (digits == 0) return -1;
    if (braced) advance(lexer);
    return (int32_t)value;
}

static bool global_augmentation_word_follows(TSLexer *lexer);

static bool scan_global_declaration_start(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    for (const char *word = "global"; *word; word++) {
        if (scan_identifier_character(lexer) != *word) return false;
    }
    if (is_identifier_part(lexer->lookahead)) return false;
    lexer->mark_end(lexer);
    bool scanned_comment = false;
    if (!scan_type_whitespace_and_comments(lexer, &scanned_comment, false)) return false;
    if (lexer->lookahead != '{' && !global_augmentation_word_follows(lexer)) return false;
    lexer->result_symbol = GLOBAL_DECLARATION_START;
    return true;
}

static bool global_augmentation_word_follows(TSLexer *lexer) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char next_word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    unsigned length = 0;
    while (is_identifier_part(lexer->lookahead)) {
        int32_t character = scan_identifier_character(lexer);
        if (!is_identifier_part(character) || character == '\\' || (length == 0 && is_ascii_digit(character))) {
            return false;
        }
        if (character > 0x7F || length == sizeof(next_word) - 1) return true;
        next_word[length++] = (char)character;
    }
    // TypeScript starts a global augmentation before a brace, an Identifier token, or export,
    // including across line breaks; contextual keyword tokens do not satisfy that lookahead.
    return !WORD_IN_SORTED_LIST(next_word, TS_GLOBAL_KEYWORDS);
}

static bool scan_global_declaration_end(TSLexer *lexer) {
    lexer->mark_end(lexer);
    bool saw_line_break = false;
    if (!scan_expression_trivia(lexer, &saw_line_break, NULL) || !saw_line_break || lexer->lookahead == '{') {
        return false;
    }
    lexer->result_symbol = GLOBAL_DECLARATION_END;
    return true;
}

// code-gauge-allow duplicateLines -- Expression-end lookahead switch differs in skip vs advance cursor semantics.
static bool scan_expression_end(TSLexer *lexer, bool after_postfix, bool *statement_end, const bool *valid_symbols, bool *scanned_content) {
    lexer->mark_end(lexer);
    lexer->result_symbol = after_postfix ? POSTFIX_UPDATE_END : AWAIT_OPERAND_END;
    bool saw_newline = false;
    *scanned_content = false;
    if (!scan_expression_trivia(lexer, &saw_newline, scanned_content)) {
        return valid_symbols[AWAIT_OPERAND_END] || after_postfix;
    }
    if (valid_symbols[RESOURCE_BINDING_START] || valid_symbols[RESOURCE_BINDING_CONTINUATION] ||
        valid_symbols[PLAIN_RESOURCE_FOR_OF_CONTEXT]) {
        bool first_binding = valid_symbols[RESOURCE_BINDING_START] || valid_symbols[PLAIN_RESOURCE_FOR_OF_CONTEXT];
        if (is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) {
            *scanned_content = true;
            bool infix_operator = false;
            bool binding = scan_resource_binding(lexer, valid_symbols[PLAIN_RESOURCE_FOR_OF_CONTEXT], saw_newline && first_binding, &infix_operator);
            if (binding) {
                lexer->result_symbol = valid_symbols[RESOURCE_BINDING_START] ? RESOURCE_BINDING_START : RESOURCE_BINDING_CONTINUATION;
                return true;
            }
            return (infix_operator || (saw_newline && first_binding)) && valid_symbols[AWAIT_OPERAND_END];
        }
        if (!valid_symbols[AWAIT_OPERAND_END]) {
            return !*scanned_content && (valid_symbols[TERNARY_QMARK] || valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER]) && lexer->lookahead == '?' && scan_question_mark(lexer, valid_symbols);
        }
    }
    if (after_postfix && lexer->lookahead != '(' && lexer->lookahead != '[' && lexer->lookahead != '`') {
        if (lexer->lookahead == '.') {
            *scanned_content = true;
            skip(lexer);
            return saw_newline && is_ascii_digit(lexer->lookahead);
        }
        return true;
    }
    switch (lexer->lookahead) {
        case '(':
        case '[':
        case '`':
            *statement_end = after_postfix && saw_newline;
            return *statement_end;
        case '?':
            *scanned_content = true;
            skip(lexer);
            return lexer->lookahead != '.';
        case 'i': {
            *scanned_content = true;
            char word[16] = {0};
            bool ascii_word = scan_identifier(lexer, word, sizeof(word), true);
            return saw_newline || (ascii_word && (WORD_EQ(word, "in") || WORD_EQ(word, "instanceof")));
        }
        case '!':
            *scanned_content = true;
            skip(lexer);
            return after_postfix || saw_newline || lexer->lookahead == '=';
        case '<':
            return after_postfix;
        case '=':
        case '*':
        case '%':
        case '>':
        case '^':
        case '|':
        case '&':
            return true;
        case '.':
            *scanned_content = true;
            skip(lexer);
            return is_ascii_digit(lexer->lookahead);
        case '+':
        case '-': {
            *scanned_content = true;
            int32_t sign = lexer->lookahead;
            skip(lexer);
            return lexer->lookahead != sign || saw_newline;
        }
        case ';':
        case ',':
        case ':':
        case ')':
        case ']':
        case '}':
            return true;
        default:
            return lexer_eof(lexer) || saw_newline;
    }
}

// code-gauge-allow functionNcss -- Decodes escaped resource binding identifiers inline with contextual checks.
static bool scan_resource_binding(TSLexer *lexer, bool plain_for_of, bool after_line_break, bool *infix_operator) {
    char word[16] = {0};
    unsigned length = 0;
    bool ascii_word = true;
    bool escaped = false;
    while (is_identifier_part(lexer->lookahead)) {
        uint32_t character = (uint32_t)lexer->lookahead;
        if (character == '\\') {
            escaped = true;
            advance(lexer);
            if (lexer->lookahead != 'u') return false;
            advance(lexer);
            bool braced = lexer->lookahead == '{';
            if (braced) advance(lexer);
            character = 0;
            unsigned digits = 0;
            int digit;
            while ((digit = hex_digit_value(lexer->lookahead)) >= 0 && (braced || digits < 4)) {
                character = character > 0x7F ? 0x80 : character * 16 + (unsigned)digit;
                advance(lexer);
                digits++;
            }
            if (braced) {
                if (digits == 0 || lexer->lookahead != '}') return false;
                advance(lexer);
            } else if (digits != 4) {
                return false;
            }
        } else {
            advance(lexer);
        }
        if (character > 0x7F || length == sizeof(word) - 1) {
            ascii_word = false;
        } else {
            word[length++] = (char)character;
        }
    }
    if (infix_operator) {
        *infix_operator = !escaped && ascii_word && (WORD_EQ(word, "in") || WORD_EQ(word, "instanceof"));
    }
    if (ascii_word && plain_for_of && WORD_EQ(word, "of")) {
        bool scanned_content = false;
        return scan_whitespace_and_comments(lexer, &scanned_content, true, false) != REJECT &&
            (lexer->lookahead == '=' || lexer->lookahead == ':');
    }
    return !after_line_break && (!ascii_word || !assertion_binding_word_is_reserved(word));
}

#ifndef JAVASCRIPT_SCRIPT_GOAL
#define JAVASCRIPT_SCRIPT_GOAL false
#endif

static bool scan_yield(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols, bool await_operand) {
    bool scanned_content = false;
    if (scan_whitespace_and_comments(lexer, &scanned_content, true, true) == REJECT || scanned_content) return false;
    for (const char *word = "yield"; *word; word++) {
        if (lexer->lookahead != *word) return false;
        advance(lexer);
    }
    if (is_identifier_part(lexer->lookahead)) return false;
    bool identifier = (scanner->functions.depth || JAVASCRIPT_SCRIPT_GOAL || valid_symbols[CLASS_EXTENDS_YIELD_IDENTIFIER]) && !function_context_generator(&scanner->functions);
    TSSymbol identifier_symbol = valid_symbols[CLASS_EXTENDS_YIELD_IDENTIFIER] ? CLASS_EXTENDS_YIELD_IDENTIFIER : YIELD_IDENTIFIER;
    TSSymbol symbol = await_operand ? AWAIT_YIELD_IDENTIFIER : identifier ? identifier_symbol : YIELD_KEYWORD;
    bool forbidden_identifier = symbol == YIELD_KEYWORD && valid_symbols[CLASS_EXTENDS_YIELD_IDENTIFIER];
    if (!valid_symbols[symbol] && !forbidden_identifier) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = symbol;
    return true;
}

static bool scan_await_or_async(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    char keyword[16] = {0};
    if (!scan_identifier(lexer, keyword, sizeof(keyword), false)) return false;
    if (WORD_EQ(keyword, "async")) return scan_async_start(lexer, keyword, sizeof(keyword), valid_symbols);
    if (!WORD_EQ(keyword, "await")) return false;
    bool identifier = await_is_identifier(scanner) || (valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER] && !scanner->functions.depth);
    TSSymbol identifier_symbol = valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER] ? CLASS_EXTENDS_AWAIT_IDENTIFIER : AWAIT_IDENTIFIER;
    TSSymbol symbol = identifier ? identifier_symbol : AWAIT_KEYWORD;
    bool forbidden_identifier = !identifier && valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER];
    if (!valid_symbols[symbol] && !forbidden_identifier) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = symbol;
    return true;
}

static bool scan_annotated_type_colons(TSLexer *lexer, bool allow_expression, bool first, bool untyped_return, bool enclosing_conditional, bool *requires_conditional_parameter);
enum TypeGroupEnd {
    TYPE_GROUP_END_MASK = 0xff,
    TYPE_PARAMETER_GROUP_END = '>' | (1 << 8),
    FUNCTION_PARAMETER_GROUP_END = ')' | (2 << 8),
    METHOD_TYPE_PARAMETER_GROUP_END = '>' | (3 << 8),
    METHOD_PARAMETER_GROUP_END = ')' | (4 << 8),
    OBJECT_PROPERTY_GROUP_END = '}' | (5 << 8),
    COMPUTED_PROPERTY_GROUP_END = ']' | (6 << 8),
    PROPERTY_NAME_GROUP = 7 << 8,
    TYPE_SUBSTITUTION_GROUP_END = '}' | (8 << 8),
    TYPE_OPERAND_GROUP_END = ')' | (9 << 8),
    UNTYPED_PARAMETER_GROUP_END = ')' | (10 << 8),
    TYPE_GROUP_ROLE_MASK = 0xffff,
    TYPE_EXPRESSION_GROUP = 1 << 16,
    TYPE_EXPRESSION_OPERAND = 1 << 17,
    TYPE_EXPRESSION_PROPERTY = 1 << 18,
    TYPE_EXPRESSION_EMPTY_GROUP = 1 << 19,
    TYPE_EXPRESSION_BODY = 1 << 20,
    TYPE_EXPRESSION_FUNCTION = 1 << 21,
    TYPE_EXPRESSION_METHOD_BODY = 1 << 22,
    TYPE_EXPRESSION_TYPE = 1 << 23,
    TYPE_GROUP_PARAMETER = 1 << 24,
    TYPE_QUERY_ARGUMENT_GROUP = 1 << 25,
    TYPE_GROUP_FORMAL_BINDING = 1 << 26,
};
typedef enum {
    TYPE_GROUP_NO_PREFIX,
    TYPE_GROUP_PRIMARY_PREFIX = 1 << 0,
    TYPE_GROUP_CONSTRUCTOR_PREFIX = 1 << 1,
    TYPE_GROUP_ABSTRACT_PREFIX = 1 << 2,
    TYPE_GROUP_MEMBER_QUERY_PREFIX = 1 << 3,
    TYPE_GROUP_IMPORT_QUERY_PREFIX = 1 << 4,
    TYPE_GROUP_TYPE_PREFIX = 1 << 5,
    TYPE_GROUP_READONLY_PREFIX = 1 << 6,
    TYPE_GROUP_UNIQUE_PREFIX = 1 << 7,
    TYPE_GROUP_ASSERTS_PREFIX = 1 << 8,
    TYPE_GROUP_PREDICATE_PREFIX = 1 << 9,
    TYPE_GROUP_PARENTHESIZED_HEADER = 1 << 10,
    TYPE_GROUP_ASSERTION_PREDICATE = 1 << 12,
    TYPE_GROUP_DEFAULT_IDENTIFIER = 1 << 11,
    TYPE_GROUP_ASSERTION_SUBJECT = 1 << 13,
    TYPE_GROUP_REFERENCE_LINE_BREAK = 1 << 14,
} TypeGroupPrefix;
typedef enum {
    TYPE_PARAMETER_PATTERN_NONE,
    TYPE_PARAMETER_PATTERN_NAME,
    TYPE_PARAMETER_PATTERN_MODIFIER,
    TYPE_PARAMETER_PATTERN_NON_PATTERN,
    TYPE_PARAMETER_PATTERN_INVALID,
    TYPE_PARAMETER_PATTERN_TYPE_ONLY,
    TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN,
    TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME,
    TYPE_PARAMETER_PATTERN_MEMBER_NAME,
    TYPE_PARAMETER_PATTERN_MASK = 15,
    TYPE_PARAMETER_PATTERN_INVALID_SLOT = 1 << 4,
    TYPE_PARAMETER_PATTERN_REST_SLOT = 1 << 5,
    TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT = 1 << 6,
    TYPE_PARAMETER_PATTERN_COMPLETED_BINDING = 1 << 7,
    TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE = 1 << 8,
    TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT = 1 << 9,
} TypeParameterPattern;
enum TypeGroupCompletion {
    TYPE_GROUP_RETURN_OPERAND = 1,
    TYPE_GROUP_RETURN_IDENTIFIER = 2,
    TYPE_GROUP_TRAILING_LINE_BREAK = 4,
};
typedef enum {
    TYPE_PREDICATE_SUBJECT_NONE,
    TYPE_PREDICATE_SUBJECT_NAME,
    TYPE_PREDICATE_SUBJECT_COMPOSED,
} TypePredicateSubject;
typedef enum {
    TYPE_RETURN_NONE,
    TYPE_RETURN_FUNCTION,
    TYPE_RETURN_CONSTRUCTOR,
} TypeReturnOwner;
enum TypeObjectQueryOwner {
    TYPE_OBJECT_QUERY_PARENTHESIZED = 1,
    TYPE_OBJECT_QUERY_RETURN = 2,
};
typedef struct {
    int32_t context;
    TypeGroupPrefix prefix;
    TypePredicateSubject predicate_subject;
    unsigned parameter_pattern;
    unsigned conditional_depth;
    bool question_pending;
    bool conditional_candidate;
    bool conditional_branch;
    bool infer_name;
    bool infer_constraint;
    bool property;
    bool operand_required;
    bool exact_object;
    bool binding_type;
    bool default_value;
    bool default_parameter;
    bool default_declaration_header;
    bool default_type;
    bool nonreference_type;
    bool query_call_operand;
    bool query_argument_ancestor;
    TypeReturnOwner return_owner;
    unsigned object_query_owner;
    bool expression_only;
    bool parameter_header;
} TypeGroupFrame;

static bool scan_type_group(TSLexer *lexer, int32_t close, bool type_operands, bool html_comments, unsigned *completion, bool complete_conditionals, bool *unsafe_conditional);
static bool scan_type_html_comment_tail(TSLexer *lexer, int32_t opening);
static bool scan_type_identifier_operand(TSLexer *lexer);
static bool starts_non_identifier_type_operand(int32_t c);
static bool scan_type_question_tail(TSLexer *lexer, bool conditional);
static bool scan_type_numeric_operand(TSLexer *lexer);
static bool is_type_probe_punctuation(int32_t c);
static bool is_nonreference_type_word(const char *word);
static bool is_type_predicate_name_word(int32_t first, const char *word, bool ascii_word);
static bool is_type_operator_word(const char *word);
static bool is_query_argument_expression(const TypeGroupFrame *stack, unsigned size);
static TypeGroupPrefix update_type_group_prefix(TypeGroupPrefix prefix, const char *word, bool first, bool *unsafe_conditional);
static bool scan_type_identifier_escape(TSLexer *lexer);

static bool const_assertion_type_can_end(TSLexer *lexer, bool line_break);
static bool type_end_word_can_follow(TSLexer *lexer);

static bool scan_as_const_type(TSLexer *lexer, const bool *valid_symbols, const TSLexerCheckpoint *name_start);
static bool whole_const_assertion_can_end(TSLexer *lexer, bool trivia, bool line_break);

typedef enum {
    ASSERTION_RETURN_NONE,
    ASSERTION_RETURN_MATCH,
    ASSERTION_RETURN_STOP,
} AssertionReturnResult;

static AssertionReturnResult scan_assertion_return_prefix(TSLexer *lexer, const bool *valid_symbols, const char *word, bool ascii_word, const TSLexerCheckpoint *name_start, bool *line_break);
static bool can_scan_type_predicate(const bool *valid_symbols, bool is_this, bool line_break, TSSymbol *symbol);

typedef enum {
    ASSERTION_IDENTIFIER_INVALID,
    ASSERTION_IDENTIFIER_WORD,
    ASSERTION_IDENTIFIER_OTHER,
} AssertionIdentifier;

typedef enum {
    ASSERTION_REFERENCE_NONE,
    ASSERTION_REFERENCE_MATCH,
    ASSERTION_REFERENCE_INVALID,
} AssertionReferenceResult;

typedef struct {
    bool valid;
    TSSymbol symbol;
    TSLexerCheckpoint start;
    TSLexerCheckpoint end;
} AssertionNameFallback;

static AssertionIdentifier scan_assertion_identifier(TSLexer *lexer, char *word, bool *escaped);
static bool scan_assertion_name_tail(TSLexer *lexer);
static bool scan_assertion_formal_parameter_boundary(TSLexer *lexer, const bool *valid_symbols);
static bool assertion_type_identifier_allowed(const char *word, AssertionIdentifier kind, bool ascii_word, bool non_array);
static TSSymbol assertion_type_identifier_symbol(const bool *valid_symbols, const char *word, AssertionIdentifier kind, bool ascii_word);
static AssertionReferenceResult scan_assertion_reference_start(TSLexer *lexer, const bool *valid_symbols, const char *word, AssertionIdentifier kind, bool line_break, const TSLexerCheckpoint *start);

typedef enum {
    PARAMETER_PROBE_WORD_NONE,
    PARAMETER_PROBE_WORD_AWAIT,
    PARAMETER_PROBE_WORD_YIELD,
} ParameterProbeWord;

typedef struct {
    bool expression_start;
    bool property_name;
    bool ambiguous_slash;
    ParameterProbeWord contextual_word;
} ParameterProbe;

static int32_t next_parameter_probe_token(TSLexer *lexer, ParameterProbe *probe);
static void scan_parameter_probe_word(TSLexer *lexer, ParameterProbe *probe);
static int32_t scan_parameter_probe_slash(TSLexer *lexer, ParameterProbe *probe);
static void skip_parameter_probe_literal(TSLexer *lexer, int32_t quote);
static bool parameter_probe_keyword_starts_expression(const char *word);
static bool skip_parameter_probe_regex(TSLexer *lexer);

// Like TypeScript's `skipParameterStart`, reads `([a]: A) => B` as a parameter list rather than a parenthesized tuple:
// a bracketed group holding a default or followed by `:`, `,`, `?`, `=`, or `) =>` is a binding pattern.
// code-gauge-allow functionNcss -- Keeps balanced-group traversal and its terminating parameter lookahead together.
static bool bracket_group_starts_parameter(TSLexer *lexer) {
    unsigned depth = 0;
    bool angle = false;
    ParameterProbe probe = {.expression_start = true};
    do {
        switch (next_parameter_probe_token(lexer, &probe)) {
            case 0: return false;
            case '[': case '{': case '(': depth++; break;
            case ']': case '}': case ')': depth--; break;
            case '<': angle |= depth == 1; break;
            case '=':
                // Type-parameter defaults sit after a `<`; a binding default can contain arbitrary expressions.
                if (depth == 1 && !angle && lexer->lookahead != '>' && lexer->lookahead != '=') return true;
                break;
            default: break;
        }
    } while (depth > 0);
    if (!scan_default_trivia(lexer, true, false)) return false;
    switch (lexer->lookahead) {
        case ':': case ',': case '?': return true;
        case '=':
            advance(lexer);
            return lexer->lookahead != '>';
        case ')':
            advance(lexer);
            if (!scan_default_trivia(lexer, true, false) || lexer->lookahead != '=') return false;
            advance(lexer);
            return lexer->lookahead == '>';
        default: return false;
    }
}

// code-gauge-allow functionNcss -- Keeps lexical goal updates with the token dispatch that determines them.
static int32_t next_parameter_probe_token(TSLexer *lexer, ParameterProbe *probe) {
    int32_t c = lexer->lookahead;
    if (!c) return 0;
    if (is_whitespace(c)) {
        advance(lexer);
        return -1;
    }
    if (is_identifier_part(c)) {
        scan_parameter_probe_word(lexer, probe);
        return -1;
    }
    if (c == '/') return scan_parameter_probe_slash(lexer, probe);
    advance(lexer);
    switch (c) {
        case '\'': case '"': case '`':
            skip_parameter_probe_literal(lexer, c);
            probe->contextual_word = PARAMETER_PROBE_WORD_NONE;
            probe->expression_start = false;
            break;
        case '<':
            probe->ambiguous_slash = true;
            probe->expression_start = true;
            break;
        case '!':
            probe->expression_start |= lexer->lookahead == '=';
            break;
        case '*': {
            bool exponentiation = lexer->lookahead == '*';
            if (exponentiation) advance(lexer);
            if (!exponentiation || probe->contextual_word != PARAMETER_PROBE_WORD_AWAIT)
                probe->contextual_word = PARAMETER_PROBE_WORD_NONE;
            probe->expression_start = true;
            break;
        }
        case '+': case '-':
            if (lexer->lookahead == c) {
                advance(lexer);
            } else {
                probe->contextual_word = PARAMETER_PROBE_WORD_NONE;
                probe->expression_start = true;
            }
            break;
        default:
            probe->contextual_word = PARAMETER_PROBE_WORD_NONE;
            probe->expression_start = c != ']' && c != '}' && c != ')' && c != '.';
            break;
    }
    probe->property_name = c == '.' || c == '#';
    return c;
}

static void scan_parameter_probe_word(TSLexer *lexer, ParameterProbe *probe) {
    char word[16] = {0};
    bool keyword_candidate = scan_identifier(lexer, word, sizeof(word), false) && !probe->property_name;
    probe->property_name = false;
    bool prefix = keyword_candidate && parameter_probe_keyword_starts_expression(word);
    if (keyword_candidate && WORD_EQ(word, "await")) {
        probe->contextual_word = PARAMETER_PROBE_WORD_AWAIT;
    } else if (keyword_candidate && WORD_EQ(word, "yield")) {
        probe->contextual_word = PARAMETER_PROBE_WORD_YIELD;
    } else if (!keyword_candidate || (!WORD_EQ(word, "in") && !WORD_EQ(word, "instanceof"))) {
        probe->contextual_word = PARAMETER_PROBE_WORD_NONE;
    }
    probe->expression_start = prefix;
}

static int32_t scan_parameter_probe_slash(TSLexer *lexer, ParameterProbe *probe) {
    bool comment = false;
    if (skip_comment(lexer, &comment, false) != NO_COMMENT) return -1;
    // Angle syntax and contextual await/yield words need parser context to distinguish regexes from division.
    probe->ambiguous_slash |= probe->contextual_word != PARAMETER_PROBE_WORD_NONE;
    if (probe->ambiguous_slash) return -1;
    if (probe->expression_start) {
        if (!skip_parameter_probe_regex(lexer)) return 0;
        while (is_identifier_part(lexer->lookahead)) advance(lexer);
    }
    probe->expression_start = !probe->expression_start;
    probe->property_name = false;
    return -1;
}

static void skip_parameter_probe_literal(TSLexer *lexer, int32_t quote) {
    while (lexer->lookahead != quote && !lexer_eof(lexer)) {
        if (lexer->lookahead == '\\') advance(lexer);
        advance(lexer);
    }
    if (!lexer_eof(lexer)) advance(lexer);
}

static bool parameter_probe_keyword_starts_expression(const char *word) {
    return WORD_EQ(word, "return") || WORD_EQ(word, "throw") || WORD_EQ(word, "typeof") ||
        WORD_EQ(word, "void") || WORD_EQ(word, "delete") || WORD_EQ(word, "new") ||
        WORD_EQ(word, "in") || WORD_EQ(word, "instanceof");
}

static bool is_keyword_type_parameter_name(const char *word);
static bool scan_keyword_type_parameter_name(TSLexer *lexer, const char *word);

static bool skip_parameter_probe_regex(TSLexer *lexer) {
    bool character_class = false;
    while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (c == '\\') {
            if (lexer_eof(lexer) || is_line_terminator(lexer->lookahead)) return false;
            advance(lexer);
        } else if (c == '[') {
            character_class = true;
        } else if (c == ']') {
            character_class = false;
        } else if (c == '/' && !character_class) {
            return true;
        }
    }
    return false;
}

static bool scan_type_reference_arguments_start(TSLexer *lexer, const bool *valid_symbols, bool heritage, AssertionNameFallback *fallback) {
    bool conditional_parameter = valid_symbols[CONDITIONAL_PREDEFINED_PARAMETER_NAME];
    bool assertion_return = valid_symbols[AS_TYPE_PREDICATE_START] || valid_symbols[AS_THIS_TYPE_PREDICATE_START] || valid_symbols[AS_ASSERTS_START] || valid_symbols[AS_ASSERTS_PREDICATE_START];
    bool unqualified = valid_symbols[TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[CONST_GENERIC_NAME] || conditional_parameter;
    bool allow_type_arguments = valid_symbols[TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[CONST_GENERIC_NAME] || valid_symbols[TYPE_REFERENCE_ARGUMENTS_START];
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    lexer->mark_end(lexer);
    if (valid_symbols[AS_FORMAL_PARAMETER_BOUNDARY] && lexer->lookahead == ')') return scan_assertion_formal_parameter_boundary(lexer, valid_symbols);
    if (valid_symbols[AS_PARAMETER_ARRAY_START] && lexer->lookahead == '[') {
        if (valid_symbols[AS_FORMAL_PARAMETER_BOUNDARY] && bracket_group_starts_parameter(lexer)) return false;
        lexer->result_symbol = AS_PARAMETER_ARRAY_START;
        return true;
    }
    TSLexerCheckpoint name_start;
    lexer->get_mark_end_checkpoint(lexer, &name_start);
    bool comment = false;
    bool private_name = lexer->lookahead == '#';
    if (private_name) advance(lexer);
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char word[16] = {0};
    bool ascii_word = true;
    AssertionIdentifier name_kind = ASSERTION_IDENTIFIER_INVALID;
    if (valid_symbols[ESCAPED_TUPLE_LABEL] || valid_symbols[AS_TYPE_REFERENCE_START] || valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START] || valid_symbols[AS_CONSTRUCTOR_TYPE_START] || valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE]) {
        bool escaped = false;
        if (private_name) return false;
        name_kind = scan_assertion_identifier(lexer, word, &escaped);
        if (name_kind == ASSERTION_IDENTIFIER_INVALID) return false;
        if (valid_symbols[ESCAPED_TUPLE_LABEL] && name_kind == ASSERTION_IDENTIFIER_WORD &&
            assertion_binding_word_is_reserved(word) && !WORD_EQ(word, "function")) {
            bool flow_keyword = !WORD_EQ(word, "const") && !WORD_EQ(word, "extends") &&
                             !WORD_EQ(word, "true") && !WORD_EQ(word, "false") && !WORD_EQ(word, "null") &&
                             !WORD_EQ(word, "typeof") && !WORD_EQ(word, "void");
            bool flow_name = flow_keyword && valid_symbols[ESCAPED_FLOW_TUPLE_NAME];
            bool raw_flow_name = flow_keyword && !WORD_EQ(word, "this") && !WORD_EQ(word, "import") && !WORD_EQ(word, "new");
            if (escaped || raw_flow_name) {
                lexer->mark_end(lexer);
                if (flow_name && valid_symbols[FLOW_TUPLE_REFERENCE_START] && scan_default_trivia(lexer, true, false) &&
                    lexer->lookahead != ':' && lexer->lookahead != '?' && lexer->lookahead != ',' && lexer->lookahead != ']') {
                    lexer->mark_end_at(lexer, &name_start);
                    lexer->result_symbol = FLOW_TUPLE_REFERENCE_START;
                    return true;
                }
                if (!escaped) return false;
                lexer->result_symbol = flow_name ? ESCAPED_FLOW_TUPLE_NAME : ESCAPED_TUPLE_LABEL;
                return true;
            }
        }
        ascii_word = name_kind == ASSERTION_IDENTIFIER_WORD && !escaped;
    } else if (assertion_return || valid_symbols[TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[CONST_GENERIC_NAME] || valid_symbols[AS_CONST_TYPE] || valid_symbols[AS_CONST_ASSERTION] || valid_symbols[AS_CONST_QUALIFIED_NAME]) {
        if (private_name || !scan_type_identifier_name(lexer, word, sizeof(word), &ascii_word)) return false;
    } else {
        ascii_word = scan_identifier(lexer, word, sizeof(word), false);
    }
    if (valid_symbols[KEYWORD_TYPE_PARAMETER_NAME] && !private_name && ascii_word && is_keyword_type_parameter_name(word)) {
        return scan_keyword_type_parameter_name(lexer, word);
    }
    if (valid_symbols[AS_CONSTRUCTOR_TYPE_START] && name_kind == ASSERTION_IDENTIFIER_WORD && WORD_EQ(word, "new")) {
        lexer->mark_start(lexer, &name_start);
        lexer->mark_end_at(lexer, &name_start);
        lexer->result_symbol = AS_CONSTRUCTOR_TYPE_START;
        return true;
    }
    if ((valid_symbols[AS_CONST_TYPE] || valid_symbols[AS_CONST_ASSERTION] || valid_symbols[AS_CONST_QUALIFIED_NAME]) && ascii_word && WORD_EQ(word, "const")) return scan_as_const_type(lexer, valid_symbols, &name_start);
    TSLexerCheckpoint name_end;
    lexer->get_checkpoint(lexer, &name_end);
    if (fallback && (valid_symbols[AS_TYPE_REFERENCE_START] || valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START]) && assertion_type_identifier_allowed(word, name_kind, ascii_word, valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START])) {
        fallback->symbol = assertion_type_identifier_symbol(valid_symbols, word, name_kind, ascii_word);
        fallback->valid = valid_symbols[fallback->symbol];
        fallback->start = name_start;
        fallback->end = name_end;
    }
    if (unqualified && (valid_symbols[PREDEFINED_PARAMETER_NAME] || valid_symbols[PREDEFINED_ANNOTATED_NAME] || conditional_parameter) && !private_name && ascii_word &&
        (WORD_EQ(word, "bigint") || WORD_EQ(word, "unknown") || WORD_EQ(word, "never") || WORD_EQ(word, "unique") || WORD_EQ(word, "infer") || WORD_EQ(word, "readonly") || WORD_EQ(word, "keyof"))) {
        lexer->mark_end(lexer);
        if (!scan_default_trivia(lexer, true, true)) return false;
        // A qualified name (`(bigint.M)`) is a type reference, never a parameter.
        if (lexer->lookahead == '.') goto reference;
        bool optional_parameter = lexer->lookahead == '?';
        if (WORD_EQ(word, "readonly") && !optional_parameter) return false;
        if (optional_parameter) {
            advance(lexer);
            if (!scan_default_trivia(lexer, true, false)) return false;
        }
        bool untyped_parameter = lexer->lookahead == ')' || lexer->lookahead == ',';
        // TypeScript reads `(name?` as a parameter list even before a type (`(unique ? A)` misses `,` and `=>`); a tuple's
        // optional element (`[unknown?]`) and the other delimiters below keep their own readings.
        if (optional_parameter && !untyped_parameter &&
            lexer->lookahead != 0 && lexer->lookahead != ':' && lexer->lookahead != ']' &&
            lexer->lookahead != '>' && lexer->lookahead != '=' && lexer->lookahead != ';' &&
            lexer->lookahead != '}') {
            if (!valid_symbols[PREDEFINED_PARAMETER_NAME]) return false;
            lexer->result_symbol = PREDEFINED_PARAMETER_NAME;
            return true;
        }
        if (untyped_parameter && !optional_parameter && (WORD_EQ(word, "infer") || WORD_EQ(word, "readonly") || WORD_EQ(word, "keyof"))) return false;
        if (!untyped_parameter && lexer->lookahead != ':') return false;
        if (!untyped_parameter && (optional_parameter || valid_symbols[PREDEFINED_ANNOTATED_NAME])) {
            advance(lexer);
            if (!scan_default_trivia(lexer, true, false)) return false;
            while (lexer->lookahead == '?') {
                advance(lexer);
                if (!scan_default_trivia(lexer, true, false)) return false;
            }
            if (lexer_eof(lexer)) return false;
            switch (lexer->lookahead) {
                case ')':
                case ']':
                case '}':
                case ',':
                case ';':
                case '=':
                case ':':
                case '>':
                    return false;
                default:
                    break;
            }
            if (!scan_annotated_type_colons(lexer, false, true, false, false, NULL)) return false;
        }
        if (untyped_parameter) {
            if (!valid_symbols[PREDEFINED_PARAMETER_NAME] && !conditional_parameter) return false;
            lexer->result_symbol = conditional_parameter ? CONDITIONAL_PREDEFINED_PARAMETER_NAME : PREDEFINED_PARAMETER_NAME;
        } else if (!optional_parameter && valid_symbols[PREDEFINED_ANNOTATED_NAME]) {
            lexer->result_symbol = PREDEFINED_ANNOTATED_NAME;
        } else if (valid_symbols[PREDEFINED_PARAMETER_NAME]) {
            lexer->result_symbol = PREDEFINED_PARAMETER_NAME;
        } else {
            return false;
        }
        bool arrow = scan_type_group(lexer, untyped_parameter ? UNTYPED_PARAMETER_GROUP_END : ')', false, true, NULL, false, NULL) &&
                     scan_default_trivia(lexer, true, false) && lexer->lookahead == '=';
        if (arrow) {
            advance(lexer);
            arrow = lexer->lookahead == '>';
            if (arrow) advance(lexer);
        }
        // As above, `(keyof ?)` stays a parameter list that misses `=>`.
        if (!arrow) return optional_parameter && untyped_parameter;
        if (WORD_EQ(word, "bigint")) {
            if (untyped_parameter && valid_symbols[PREDEFINED_PARAMETER_NAME]) lexer->result_symbol = PREDEFINED_PARAMETER_NAME;
            return true;
        }
        if (optional_parameter || untyped_parameter) {
            if (!scan_default_trivia(lexer, true, false) || lexer_eof(lexer)) return false;
            if (untyped_parameter) {
                while (lexer->lookahead == '|' || lexer->lookahead == '&' || lexer->lookahead == '?') {
                    advance(lexer);
                    if (!scan_default_trivia(lexer, true, false) || lexer_eof(lexer)) return false;
                }
            }
            switch (lexer->lookahead) {
                case ')':
                case ']':
                case '}':
                case ',':
                case ';':
                case ':':
                case '=':
                case '>':
                    return false;
                default:
                    break;
            }
        }
        bool return_identifier = false;
        if (untyped_parameter) {
            int32_t operand = lexer->lookahead;
            if (operand == '%' || operand == '^' || operand == '!' || operand == '~' || operand == '@' || operand == '#') return false;
            if (operand == '\\') {
                if (!scan_type_identifier_operand(lexer)) return false;
                return_identifier = true;
            } else if (operand == '.' || operand == '-' || operand == '+') {
                advance(lexer);
                if (operand != '.') {
                    if (!scan_default_trivia(lexer, true, false)) return false;
                    if (lexer->lookahead == '.') advance(lexer);
                }
                if (!is_ascii_digit(lexer->lookahead)) return false;
            }
        }
        bool requires_conditional_parameter = false;
        if (!scan_annotated_type_colons(lexer, !untyped_parameter, !return_identifier, untyped_parameter, conditional_parameter, &requires_conditional_parameter)) return false;
        if (untyped_parameter && !requires_conditional_parameter) {
            if (!valid_symbols[PREDEFINED_PARAMETER_NAME]) return false;
            lexer->result_symbol = PREDEFINED_PARAMETER_NAME;
        }
        return true;
    }
reference:;
    bool abstract_prefix = valid_symbols[ABSTRACT_CONSTRUCTOR_PREFIX] && ascii_word && WORD_EQ(word, "abstract");
    bool line_break = false;
    if (valid_symbols[AS_TYPE_REFERENCE_START] || valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START]) {
        if (!scan_expression_trivia(lexer, &line_break, NULL)) return false;
        AssertionReferenceResult reference = scan_assertion_reference_start(lexer, valid_symbols, word, name_kind, line_break, &name_start);
        if (reference != ASSERTION_REFERENCE_NONE) {
            if (fallback && reference == ASSERTION_REFERENCE_INVALID) fallback->valid = false;
            return reference == ASSERTION_REFERENCE_MATCH;
        }
    }
    if (assertion_return) {
        AssertionReturnResult return_prefix = scan_assertion_return_prefix(lexer, valid_symbols, word, ascii_word, &name_start, &line_break);
        if (return_prefix == ASSERTION_RETURN_MATCH) return true;
        if (return_prefix == ASSERTION_RETURN_STOP || (line_break && !heritage && !abstract_prefix)) return false;
    }
    if (!allow_type_arguments && !valid_symbols[ABSTRACT_CONSTRUCTOR_PREFIX]) return false;
    if (unqualified && ascii_word) {
        static const TSKeyword keywords[] = {
            "any", "bigint", "boolean", "false", "import", "infer", "keyof", "never", "new", "null", "number",
            "object", "readonly", "string", "symbol", "this", "true", "typeof", "undefined", "unique", "unknown", "void",
        };
        bool as_name = valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE];
        bool non_array_name = valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE];
        if (WORD_IN_SORTED_LIST(word, keywords) && !(as_name && WORD_EQ(word, "new")) &&
            !(non_array_name && is_type_operator_word(word))) {
            return false;
        }
    }
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            if (is_line_terminator(lexer->lookahead)) {
                line_break = true;
                if (!heritage && !abstract_prefix) return false;
            }
            advance(lexer);
        }
        if (lexer->lookahead != '/') break;
        CommentResult result = skip_comment(lexer, &comment, true);
        if (result == COMMENT_WITH_LINE_TERMINATOR) line_break = true;
        if (result != COMMENT && !((heritage || abstract_prefix) && result == COMMENT_WITH_LINE_TERMINATOR)) return false;
    }
    if (abstract_prefix && lexer->lookahead == 'n') {
        char next[16] = {0};
        if (!scan_identifier(lexer, next, sizeof(next), false) || !WORD_EQ(next, "new")) return false;
        lexer->result_symbol = ABSTRACT_CONSTRUCTOR_PREFIX;
        return true;
    }
    if (!allow_type_arguments || (line_break && !heritage) || lexer->lookahead != '<') return false;
    advance(lexer);
    if (lexer->lookahead == '=') return false;
    if (unqualified) {
        lexer->mark_start(lexer, &name_start);
        lexer->mark_end_at(lexer, &name_end);
    }
    if (unqualified && ascii_word && WORD_EQ(word, "const")) {
        if (!valid_symbols[CONST_GENERIC_NAME]) return false;
        lexer->result_symbol = CONST_GENERIC_NAME;
    } else {
        if (unqualified) {
            if (valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE]) lexer->result_symbol = AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE;
            else if (valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE]) lexer->result_symbol = AS_TYPE_IDENTIFIER_BEFORE_ANGLE;
            else if (valid_symbols[TYPE_IDENTIFIER_BEFORE_ANGLE]) lexer->result_symbol = TYPE_IDENTIFIER_BEFORE_ANGLE;
            else return false;
        } else lexer->result_symbol = TYPE_REFERENCE_ARGUMENTS_START;
    }
    return true;
}

static bool is_keyword_type_parameter_name(const char *word) {
    return is_type_operator_word(word) || WORD_EQ(word, "any") || WORD_EQ(word, "number") || WORD_EQ(word, "boolean") ||
        WORD_EQ(word, "string") || WORD_EQ(word, "symbol") || WORD_EQ(word, "unknown") || WORD_EQ(word, "never") ||
        WORD_EQ(word, "object") || WORD_EQ(word, "undefined");
}

static bool parameter_list_follows(TSLexer *lexer);
static bool scan_ellipsis(TSLexer *lexer);

// After `<`, the keyword may also start a type, so it names a type parameter only where no type can continue: before `=`,
// before `,` or `>` for a type operator, and before `>` and a parameter list for a predefined type. Deciding here keeps
// the parser from also holding the type reading, which inside an ambiguous `async <T>` head exceeds its version limit.
// Before `extends`, a type operator may take a type named `extends` (`<keyof extends>x`), and before `,`, a predefined
// type may be a type argument (`implements readonly<string, (<T>() => T)>`).
static bool scan_keyword_type_parameter_name(TSLexer *lexer, const char *word) {
    lexer->mark_end(lexer);
    if (!scan_default_trivia(lexer, true, false)) return false;
    lexer->result_symbol = KEYWORD_TYPE_PARAMETER_NAME;
    if (lexer->lookahead == '=') return true;
    if (is_type_operator_word(word)) return lexer->lookahead == ',' || lexer->lookahead == '>';
    if (lexer->lookahead != '>') return false;
    advance(lexer);
    return scan_default_trivia(lexer, true, false) && lexer->lookahead == '(' && parameter_list_follows(lexer);
}

// Whether the parenthesized list cannot be a parenthesized expression: `()`, `(...`, `(x:`, `(x?:`, or `(x) =>`.
static bool parameter_list_follows(TSLexer *lexer) {
    advance(lexer);
    if (!scan_default_trivia(lexer, true, false)) return false;
    if (lexer->lookahead == ')') return true;
    if (lexer->lookahead == '.') return scan_ellipsis(lexer);
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char parameter[2];
    scan_identifier(lexer, parameter, sizeof(parameter), false);
    if (!scan_default_trivia(lexer, true, false)) return false;
    if (lexer->lookahead == '?') advance(lexer);
    if (lexer->lookahead == ':') return true;
    if (lexer->lookahead != ')') return false;
    advance(lexer);
    if (!scan_default_trivia(lexer, true, false) || lexer->lookahead != '=') return false;
    advance(lexer);
    return lexer->lookahead == '>';
}

static bool scan_ellipsis(TSLexer *lexer) {
    for (int dot = 0; dot < 3; dot++) {
        if (lexer->lookahead != '.') return false;
        advance(lexer);
    }
    return true;
}

static bool is_type_operator_word(const char *word) {
    return WORD_EQ(word, "keyof") || WORD_EQ(word, "readonly") || WORD_EQ(word, "unique") || WORD_EQ(word, "infer");
}

static bool assertion_type_identifier_allowed(const char *word, AssertionIdentifier kind, bool ascii_word, bool non_array) {
    if (kind == ASSERTION_IDENTIFIER_OTHER) return true;
    if (kind != ASSERTION_IDENTIFIER_WORD || (!non_array && is_type_operator_word(word)) || WORD_EQ(word, "typeof") || WORD_EQ(word, "import")) return false;
    return !is_nonreference_type_word(word) && (!ascii_word || !WORD_EQ(word, "const"));
}

static TSSymbol assertion_type_identifier_symbol(const bool *valid_symbols, const char *word, AssertionIdentifier kind, bool ascii_word) {
    if (valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START]) return AS_NON_ARRAY_TYPE_IDENTIFIER;
    if (ascii_word) {
        if (WORD_EQ(word, "public")) return AS_PUBLIC_IDENTIFIER;
        if (WORD_EQ(word, "private")) return AS_PRIVATE_IDENTIFIER;
        if (WORD_EQ(word, "protected")) return AS_PROTECTED_IDENTIFIER;
        if (WORD_EQ(word, "override")) return AS_OVERRIDE_IDENTIFIER;
    }
    return kind == ASSERTION_IDENTIFIER_WORD && assertion_binding_word_is_reserved(word) ? AS_RESERVED_TYPE_IDENTIFIER : AS_TYPE_IDENTIFIER;
}

static bool assertion_reference_word_allowed(const char *word, AssertionIdentifier kind, bool non_array, bool qualified) {
    if (kind == ASSERTION_IDENTIFIER_OTHER) return true;
    if (kind != ASSERTION_IDENTIFIER_WORD || (!non_array && is_type_operator_word(word))) return false;
    static const TSKeyword special[] = {"false", "function", "import", "null", "this", "true", "typeof", "void"};
    if (is_type_probe_word(word, special, sizeof(special) / sizeof(special[0]))) return false;
    return qualified || !is_nonreference_type_word(word);
}

static AssertionReferenceResult scan_assertion_reference_start(TSLexer *lexer, const bool *valid_symbols, const char *word, AssertionIdentifier kind, bool line_break, const TSLexerCheckpoint *start) {
    bool qualified = lexer->lookahead == '.';
    if (!qualified && (line_break || lexer->lookahead != '<')) return ASSERTION_REFERENCE_NONE;
    TSSymbol symbol = valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START] && assertion_reference_word_allowed(word, kind, true, qualified) ? AS_NON_ARRAY_TYPE_REFERENCE_START : AS_TYPE_REFERENCE_START;
    if (!valid_symbols[symbol] || !assertion_reference_word_allowed(word, kind, symbol == AS_NON_ARRAY_TYPE_REFERENCE_START, qualified)) return ASSERTION_REFERENCE_NONE;
    if (qualified && !scan_assertion_name_tail(lexer)) return ASSERTION_REFERENCE_INVALID;
    if (!qualified) {
        advance(lexer);
        if (lexer->lookahead == '=') return ASSERTION_REFERENCE_NONE;
    }
    lexer->mark_start(lexer, start);
    lexer->mark_end_at(lexer, start);
    lexer->result_symbol = symbol;
    return ASSERTION_REFERENCE_MATCH;
}

static bool assertion_binding_word_is_reserved(const char *word) {
    return WORD_IN_SORTED_LIST(word, TS_BINDING_RESERVED_KEYWORDS);
}

static AssertionReturnResult scan_assertion_return_prefix(TSLexer *lexer, const bool *valid_symbols, const char *word, bool ascii_word, const TSLexerCheckpoint *name_start, bool *line_break) {
    bool is_this = ascii_word && WORD_EQ(word, "this");
    if (ascii_word && !is_this && assertion_binding_word_is_reserved(word)) return ASSERTION_RETURN_NONE;
    if (!scan_expression_trivia(lexer, line_break, NULL)) return ASSERTION_RETURN_STOP;
    bool name_follows = is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead);
    TSSymbol predicate_symbol = AS_TYPE_PREDICATE_START;
    bool probe_is = lexer->lookahead == 'i' && can_scan_type_predicate(valid_symbols, is_this, *line_break, &predicate_symbol);
    if (probe_is && scan_word(lexer, "is", false)) {
        lexer->result_symbol = predicate_symbol;
    } else if (valid_symbols[AS_ASSERTS_START] && !*line_break && ascii_word && WORD_EQ(word, "asserts") && name_follows) {
        lexer->result_symbol = AS_ASSERTS_START;
    } else {
        return probe_is ? ASSERTION_RETURN_STOP : ASSERTION_RETURN_NONE;
    }
    lexer->mark_start(lexer, name_start);
    lexer->mark_end_at(lexer, name_start);
    return ASSERTION_RETURN_MATCH;
}

static bool can_scan_type_predicate(const bool *valid_symbols, bool is_this, bool line_break, TSSymbol *symbol) {
    bool this_predicate = valid_symbols[AS_THIS_TYPE_PREDICATE_START] && is_this;
    if (valid_symbols[AS_ASSERTS_PREDICATE_START]) {
        *symbol = AS_ASSERTS_PREDICATE_START;
        return true;
    }
    if (line_break || (!this_predicate && !valid_symbols[AS_TYPE_PREDICATE_START])) return false;
    *symbol = this_predicate ? AS_THIS_TYPE_PREDICATE_START : AS_TYPE_PREDICATE_START;
    return true;
}

static bool scan_as_const_type(TSLexer *lexer, const bool *valid_symbols, const TSLexerCheckpoint *name_start) {
    lexer->mark_end(lexer);
    bool line_break = false;
    bool trivia = scan_expression_trivia(lexer, &line_break, NULL);
    lexer->mark_start(lexer, name_start);
    if (trivia && lexer->lookahead == '.') {
        if (!valid_symbols[AS_CONST_QUALIFIED_NAME] || !scan_assertion_name_tail(lexer)) return false;
        lexer->mark_start(lexer, name_start);
        lexer->result_symbol = AS_CONST_QUALIFIED_NAME;
        return true;
    }
    if (trivia && !line_break && lexer->lookahead == '<') {
        advance(lexer);
        if (lexer->lookahead != '=') {
            if (!valid_symbols[CONST_GENERIC_NAME]) return false;
            lexer->result_symbol = CONST_GENERIC_NAME;
            return true;
        }
    }
    if (valid_symbols[AS_CONST_ASSERTION] && whole_const_assertion_can_end(lexer, trivia, line_break)) {
        lexer->result_symbol = AS_CONST_ASSERTION;
        return true;
    }
    if (!valid_symbols[AS_CONST_TYPE]) return false;
    lexer->result_symbol = AS_CONST_TYPE;
    return true;
}

static bool whole_const_assertion_can_end(TSLexer *lexer, bool trivia, bool line_break) {
    if (!trivia) return true;
    if (line_break || lexer->lookahead != '!') return const_assertion_type_can_end(lexer, line_break);
    advance(lexer);
    return lexer->lookahead == '=';
}

static bool scan_type_identifier_name(TSLexer *lexer, char *word, unsigned capacity, bool *ascii_word) {
    return scan_identifier_body(lexer, word, capacity, false, true, ascii_word);
}

static bool scan_type_identifier_escape(TSLexer *lexer) {
    advance(lexer);
    if (lexer->lookahead != 'u') return false;
    advance(lexer);
    if (lexer->lookahead == '{') {
        advance(lexer);
        if (hex_digit_value(lexer->lookahead) < 0) return false;
        do advance(lexer); while (hex_digit_value(lexer->lookahead) >= 0);
        if (lexer->lookahead != '}') return false;
        advance(lexer);
    } else {
        for (unsigned digits = 0; digits < 4; digits++) {
            if (hex_digit_value(lexer->lookahead) < 0) return false;
            advance(lexer);
        }
    }
    return true;
}


static bool grow_type_group_stack(TypeGroupFrame **stack, const TypeGroupFrame *inline_stack, unsigned *capacity);

// code-gauge-allow functionParameterCount -- Balanced type-group scanner threads mode flags without heap state.
static bool scan_type_group(TSLexer *lexer, int32_t close, bool type_operands, bool html_comments, unsigned *completion, bool complete_conditionals, bool *unsafe_conditional) {
    if (completion) *completion = 0;
    TypeGroupFrame inline_stack[32];
    unsigned size = 1, capacity = 32;
    TypeGroupFrame *stack = inline_stack;
    stack[0] = (TypeGroupFrame){.context = type_operands && close == '}' ? OBJECT_PROPERTY_GROUP_END : type_operands && (close & ~(TYPE_QUERY_ARGUMENT_GROUP | TYPE_GROUP_FORMAL_BINDING)) == ')' ? TYPE_OPERAND_GROUP_END | TYPE_GROUP_PARAMETER | (close & (TYPE_QUERY_ARGUMENT_GROUP | TYPE_GROUP_FORMAL_BINDING)) : close};
    bool result = false;
    bool slot_named = true, slot_annotation = false;
    bool first_operand = close != UNTYPED_PARAMETER_GROUP_END, operand_pending = false, query_operand = false, parameter_position = close != TYPE_SUBSTITUTION_GROUP_END, member_line_break = false;
    if (type_operands && close == '}' && lexer->lookahead == '|') {
        stack[0].exact_object = true;
        advance(lexer);
    }
    while (!lexer_eof(lexer)) {
        TypeGroupFrame *group = &stack[size - 1];
        int32_t c = lexer->lookahead, context = group->context;
        bool reference_line_break = group->prefix & TYPE_GROUP_REFERENCE_LINE_BREAK;
        if (!is_whitespace(c) && c != '/') group->prefix &= ~TYPE_GROUP_REFERENCE_LINE_BREAK;
        if (context & TYPE_EXPRESSION_TYPE) {
            if ((context & TYPE_EXPRESSION_METHOD_BODY) && !first_operand && c == '{') {
                stack[size - 1].context &= ~(TYPE_EXPRESSION_TYPE | TYPE_EXPRESSION_METHOD_BODY);
                stack[size - 1].context |= TYPE_EXPRESSION_BODY;
            } else if (((context & TYPE_GROUP_ROLE_MASK) == METHOD_PARAMETER_GROUP_END || (context & TYPE_GROUP_ROLE_MASK) == FUNCTION_PARAMETER_GROUP_END) && c == ',') {
                stack[size - 1].context &= ~TYPE_EXPRESSION_TYPE;
            }
            context = stack[size - 1].context;
        }
        int32_t frame = context & TYPE_EXPRESSION_TYPE ? context & TYPE_GROUP_ROLE_MASK : context & ~(TYPE_GROUP_PARAMETER | TYPE_QUERY_ARGUMENT_GROUP | TYPE_GROUP_FORMAL_BINDING);
        int32_t end = frame & TYPE_GROUP_END_MASK, push = 0;
        bool exact_object = false, optional_chain_dot = false;
        bool constructor_header = group->nonreference_type && (group->prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && c == '=';
        TypePredicateSubject previous_predicate_subject = group->predicate_subject;
        unsigned previous_parameter_pattern = group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK;
        bool completed_rest_default = group->default_parameter && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) && previous_parameter_pattern == TYPE_PARAMETER_PATTERN_NAME && !group->conditional_depth;
        if (close == UNTYPED_PARAMETER_GROUP_END && size == 1 && slot_named && !slot_annotation &&
            (is_identifier_part(c) || c == '\\')) break;
        if (close == UNTYPED_PARAMETER_GROUP_END && size == 1 && !slot_named) {
            if (c == ',') break;
            if (c != ')' && c != '/' && !is_whitespace(c)) {
                if (c == '.') {
                    unsigned dots = 0;
                    while (dots < 3 && lexer->lookahead == '.') {
                        advance(lexer);
                        dots++;
                    }
                    if (dots != 3 || !scan_default_trivia(lexer, true, false)) break;
                    if (lexer->lookahead != '[' && lexer->lookahead != '{' && !scan_type_identifier_operand(lexer)) break;
                    slot_named = true;
                    continue;
                }
                if ((is_identifier_part(c) && !is_ascii_digit(c)) || c == '\\') {
                    if (!scan_type_identifier_operand(lexer)) break;
                    slot_named = true;
                    continue;
                }
                if (c == '[' || c == '{') slot_named = true;
                else break;
            }
        }
        bool completed_parenthesized_operand = group->prefix & TYPE_GROUP_PARENTHESIZED_HEADER;
        if (!is_whitespace(c) && c != '/') group->prefix &= ~TYPE_GROUP_PARENTHESIZED_HEADER;
        bool check_type_operands = type_operands && !(frame & TYPE_EXPRESSION_GROUP);
        bool check_expression_operands = type_operands && (frame & TYPE_EXPRESSION_GROUP);
        bool computed_expression = check_type_operands && frame == COMPUTED_PROPERTY_GROUP_END && parameter_position;
        bool parameter_pattern_position = complete_conditionals && check_type_operands && !group->default_value &&
            ((parameter_position && ((end == ')' && (((context & TYPE_GROUP_PARAMETER) && group->return_owner == TYPE_RETURN_NONE) || frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END)) || frame == ']')) || (frame == OBJECT_PROPERTY_GROUP_END && (group->binding_type || (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT)) && !is_query_argument_expression(stack, size)));
        bool formal_binding_owner = ((context & TYPE_GROUP_FORMAL_BINDING) || (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) || frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END) &&
            (parameter_position || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type));
        bool ambiguous_parameter_context = parameter_pattern_position && (context & TYPE_GROUP_PARAMETER) && !formal_binding_owner;
        if (complete_conditionals && check_type_operands && !group->default_value &&
            !computed_expression && (frame != OBJECT_PROPERTY_GROUP_END || group->binding_type) &&
            !is_query_argument_expression(stack, size) && unsafe_conditional &&
            ((query_operand && !is_whitespace(c) && c != '/' && (!is_identifier_part(c) || is_ascii_digit(c))) ||
             (group->infer_name && starts_non_identifier_type_operand(c)))) *unsafe_conditional = true;
        if (complete_conditionals && check_type_operands && !group->default_value && !computed_expression &&
            (group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && !(group->prefix & TYPE_GROUP_ASSERTION_SUBJECT) && !is_whitespace(c) && c != '/' && !is_identifier_part(c) && c != '\\' &&
            (frame == TYPE_OPERAND_GROUP_END || frame == '>' || (frame == ']' && !(context & TYPE_GROUP_PARAMETER)) || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type) ||
             ((frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END) && !parameter_position)) &&
            !(parameter_position && end == ')' && (c == ')' || c == ',' || c == ':' || c == '?' || c == '=')) &&
            !is_query_argument_expression(stack, size)) {
            if (frame == TYPE_OPERAND_GROUP_END && parameter_position && (context & TYPE_GROUP_PARAMETER) && group->return_owner == TYPE_RETURN_NONE) { group->expression_only = true; group->parameter_header = true; }
            else if (unsafe_conditional) *unsafe_conditional = true;
        }
        if (complete_conditionals && check_type_operands && (group->prefix & TYPE_GROUP_IMPORT_QUERY_PREFIX) &&
            !(group->prefix & TYPE_GROUP_MEMBER_QUERY_PREFIX) && !is_whitespace(c) && c != '/') {
            if (c != '(') {
                if (c != '<' && unsafe_conditional) *unsafe_conditional = true;
                group->prefix &= ~TYPE_GROUP_IMPORT_QUERY_PREFIX;
            }
        }
        if (complete_conditionals && check_type_operands && group->nonreference_type && !is_whitespace(c) && c != '/') {
            if (unsafe_conditional && (((group->prefix & TYPE_GROUP_PRIMARY_PREFIX) && c == '=') ||
                ((group->prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && c != '='))) *unsafe_conditional = true;
            if (unsafe_conditional && (c == '|' || c == '&') &&
                (group->prefix & (TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX)) == (TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX) &&
                ((frame == TYPE_OPERAND_GROUP_END && (context & TYPE_GROUP_PARAMETER) && group->return_owner == TYPE_RETURN_NONE) || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type)) &&
                !is_query_argument_expression(stack, size)) *unsafe_conditional = true;
            bool query_call = group->prefix & TYPE_GROUP_MEMBER_QUERY_PREFIX;
            if ((group->prefix & TYPE_GROUP_IMPORT_QUERY_PREFIX) && (c == '.' || c == '[') && frame != OBJECT_PROPERTY_GROUP_END && unsafe_conditional) *unsafe_conditional = true;
            group->prefix = c == end ? group->prefix & (TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX) : TYPE_GROUP_NO_PREFIX;
            if ((c == '<' || c == '(' || (c == '.' && !query_call)) && unsafe_conditional) *unsafe_conditional = true;
            if (c != '[') group->nonreference_type = false;
        }
        if (end == '\'' || end == '"' || end == '`') {
            advance(lexer);
            if (c == end) {
                size--;
                if ((frame & ~TYPE_GROUP_END_MASK) == PROPERTY_NAME_GROUP) parameter_position = true;
                else if (complete_conditionals && check_type_operands && !group->default_value && size > 0 &&
                         (stack[size - 1].context & TYPE_GROUP_ROLE_MASK) != COMPUTED_PROPERTY_GROUP_END) {
                    if ((stack[size - 1].prefix & (TYPE_GROUP_CONSTRUCTOR_PREFIX | TYPE_GROUP_ABSTRACT_PREFIX)) && unsafe_conditional) *unsafe_conditional = true;
                    stack[size - 1].prefix = TYPE_GROUP_NO_PREFIX;
                    stack[size - 1].nonreference_type = true;
                }
                continue;
            }
            if (c == '\\' && !lexer_eof(lexer)) advance(lexer);
            else if (end == '`' && c == '$' && lexer->lookahead == '{') {
                advance(lexer);
                push = check_type_operands || check_expression_operands ? TYPE_SUBSTITUTION_GROUP_END : '}';
                if (check_type_operands) {
                    first_operand = true;
                    operand_pending = false;
                    query_operand = false;
                    parameter_position = false;
                }
            }
        } else {
            if (member_line_break && !is_whitespace(c) && c != '/') {
                if (is_identifier_part(c) || c == '\'' || c == '"' || c == '<' || c == '(' || c == '[') {
                    first_operand = true;
                    parameter_position = true;
                }
                group->binding_type = false;
                member_line_break = false;
            }
            if (((check_type_operands && (operand_pending || (first_operand && frame == COMPUTED_PROPERTY_GROUP_END && !parameter_position))) || (check_expression_operands && (frame & TYPE_EXPRESSION_OPERAND))) && c == '\\') {
                if (complete_conditionals && group->default_value && !group->default_type && (group->prefix & TYPE_GROUP_DEFAULT_IDENTIFIER) && unsafe_conditional) *unsafe_conditional = true;
                if (!scan_type_identifier_operand(lexer)) break;
                if (group->default_value) group->prefix &= ~TYPE_GROUP_DEFAULT_IDENTIFIER;
                stack[size - 1].context &= ~(TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_PROPERTY | TYPE_EXPRESSION_EMPTY_GROUP | TYPE_EXPRESSION_BODY);
                operand_pending = false;
                first_operand = false;
                query_operand = false;
                if (complete_conditionals && check_type_operands) group->operand_required = false;
                if (complete_conditionals && check_type_operands && !group->default_value) {
                    if ((group->prefix & (TYPE_GROUP_CONSTRUCTOR_PREFIX | TYPE_GROUP_ABSTRACT_PREFIX)) && unsafe_conditional) *unsafe_conditional = true;
                    group->prefix = TYPE_GROUP_NO_PREFIX;
                    group->nonreference_type = group->infer_name;
                    group->infer_constraint = group->infer_name;
                    group->infer_name = false;
                    group->property = false;
                    if (!computed_expression && !is_query_argument_expression(stack, size)) group->predicate_subject = previous_predicate_subject == TYPE_PREDICATE_SUBJECT_NONE ? TYPE_PREDICATE_SUBJECT_NAME : TYPE_PREDICATE_SUBJECT_COMPOSED;
                }
                continue;
            }
            if (check_type_operands && is_identifier_part(c)) {
                char word[16] = {0};
                bool ascii_word = false;
                bool object_member_name = frame == OBJECT_PROPERTY_GROUP_END && parameter_position;
                if (complete_conditionals && !group->default_value && !computed_expression && is_ascii_digit(c)) {
                    if (!scan_type_numeric_operand(lexer)) break;
                    if (!object_member_name && !query_operand && is_identifier_part(lexer->lookahead) && unsafe_conditional) *unsafe_conditional = true;
                } else ascii_word = scan_identifier(lexer, word, sizeof(word), false);
                if (complete_conditionals && frame == TYPE_OPERAND_GROUP_END && parameter_position && first_operand && group->prefix == TYPE_GROUP_NO_PREFIX &&
                    !group->property && !query_operand && !group->default_value && ascii_word &&
                    is_type_probe_word(word, TS_PARAMETER_HEADER_KEYWORDS, sizeof(TS_PARAMETER_HEADER_KEYWORDS) / sizeof(TS_PARAMETER_HEADER_KEYWORDS[0]))) {
                    group->parameter_header = true;
                }
                if (complete_conditionals && frame == TYPE_OPERAND_GROUP_END && !group->default_value && !computed_expression &&
                    !group->property && !query_operand && ascii_word) {
                    if ((group->prefix & TYPE_GROUP_ASSERTS_PREFIX) && parameter_position) group->expression_only = true;
                    if ((group->prefix & TYPE_GROUP_ASSERTION_PREDICATE) && !WORD_EQ(word, "is")) group->expression_only = true;
                }
                TypePredicateSubject previous_subject = group->predicate_subject;
                bool predicate_word = ascii_word && WORD_EQ(word, "is") && !group->property && !query_operand && previous_subject != TYPE_PREDICATE_SUBJECT_NONE;
                bool unique_completion = ascii_word && WORD_EQ(word, "symbol") && (group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && previous_subject == TYPE_PREDICATE_SUBJECT_NAME && !group->property && !query_operand;
                bool assertion_unique_completion = unique_completion && (group->prefix & TYPE_GROUP_ASSERTION_SUBJECT);
                if (complete_conditionals && !group->default_value && !computed_expression && (frame == '>' || (frame == ']' && !(context & TYPE_GROUP_PARAMETER))) &&
                    (group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && !unique_completion && !predicate_word && !is_query_argument_expression(stack, size) && unsafe_conditional) *unsafe_conditional = true;
                bool assertion_subject = (group->prefix & TYPE_GROUP_ASSERTS_PREFIX) && !object_member_name && !query_operand && !group->property;
                bool assertion_is = assertion_subject && ascii_word && WORD_EQ(word, "is");
                if (complete_conditionals && !group->default_value && !computed_expression && (!object_member_name || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type)) && !is_query_argument_expression(stack, size)) {
                    if (predicate_word && previous_subject != TYPE_PREDICATE_SUBJECT_NAME && unsafe_conditional) *unsafe_conditional = true;
                    if ((group->prefix & TYPE_GROUP_ASSERTION_SUBJECT) && !unique_completion && !(ascii_word && WORD_EQ(word, "is")) && unsafe_conditional) *unsafe_conditional = true;
                    group->predicate_subject = predicate_word ? TYPE_PREDICATE_SUBJECT_NONE :
                        is_type_predicate_name_word(c, word, ascii_word) && !group->property && !query_operand &&
                        (previous_subject == TYPE_PREDICATE_SUBJECT_NONE || assertion_subject || unique_completion) ? TYPE_PREDICATE_SUBJECT_NAME : TYPE_PREDICATE_SUBJECT_COMPOSED;
                }
                if (complete_conditionals && frame == TYPE_OPERAND_GROUP_END && parameter_position && !group->default_value && !query_operand && ascii_word && WORD_EQ(word, "is") && (previous_parameter_pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || previous_parameter_pattern == TYPE_PARAMETER_PATTERN_INVALID || (group->parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT))) group->expression_only = true;
                bool assertion_predicate = (group->prefix & TYPE_GROUP_ASSERTS_PREFIX) && ascii_word &&
                    is_type_probe_word(word, TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS, sizeof(TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS) / sizeof(TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS[0]));
                if (complete_conditionals && check_type_operands && !group->default_value && (end == ')' || frame == ']') && group->property && previous_parameter_pattern == TYPE_PARAMETER_PATTERN_NAME && !is_query_argument_expression(stack, size)) group->parameter_header = true;
                if (parameter_pattern_position && !group->property) {
                    bool ambiguous_parameter_owner = ambiguous_parameter_context && !is_query_argument_expression(stack, size);
                    unsigned pattern = group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK;
                    bool modifier = ascii_word && (WORD_EQ(word, "public") || WORD_EQ(word, "private") || WORD_EQ(word, "protected") || WORD_EQ(word, "override") || WORD_EQ(word, "readonly"));
                    if (pattern == TYPE_PARAMETER_PATTERN_NAME || pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_INVALID || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY || pattern == TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME || pattern == TYPE_PARAMETER_PATTERN_MEMBER_NAME) pattern = TYPE_PARAMETER_PATTERN_INVALID;
                    else if (modifier) pattern = TYPE_PARAMETER_PATTERN_MODIFIER;
                    else if (ascii_word && ambiguous_parameter_owner && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) &&
                        (WORD_EQ(word, "unique") || (is_type_probe_word(word, TS_TYPE_ONLY_ATOM_KEYWORDS, sizeof(TS_TYPE_ONLY_ATOM_KEYWORDS) / sizeof(TS_TYPE_ONLY_ATOM_KEYWORDS[0])) && !is_type_probe_word(word, TS_NON_PARAMETER_PATTERN_KEYWORDS, sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS) / sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS[0]))))) {
                        pattern = TYPE_PARAMETER_PATTERN_TYPE_ONLY;
                        if (frame == ']' || frame == OBJECT_PROPERTY_GROUP_END) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                    }
                    else if (ascii_word && ambiguous_parameter_owner && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) && !WORD_EQ(word, "this") && is_nonreference_type_word(word) && !is_type_probe_word(word, TS_NON_PARAMETER_PATTERN_KEYWORDS, sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS) / sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS[0]))) pattern = TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME;
                    else if (ascii_word && ambiguous_parameter_owner && frame == OBJECT_PROPERTY_GROUP_END && WORD_EQ(word, "this")) pattern = TYPE_PARAMETER_PATTERN_MEMBER_NAME;
                    else if (frame == ']' && ascii_word && is_type_probe_word(word, TS_TYPE_ONLY_ATOM_KEYWORDS, sizeof(TS_TYPE_ONLY_ATOM_KEYWORDS) / sizeof(TS_TYPE_ONLY_ATOM_KEYWORDS[0]))) pattern = is_type_probe_word(word, TS_NON_PARAMETER_PATTERN_KEYWORDS, sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS) / sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS[0])) ? TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN : TYPE_PARAMETER_PATTERN_TYPE_ONLY;
                    else pattern = is_ascii_digit(c) || (ascii_word && (is_type_probe_word(word, TS_NON_PARAMETER_PATTERN_KEYWORDS, sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS) / sizeof(TS_NON_PARAMETER_PATTERN_KEYWORDS[0])) || ((frame == ']' || frame == OBJECT_PROPERTY_GROUP_END || (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT)) && WORD_EQ(word, "this")))) ? TYPE_PARAMETER_PATTERN_NON_PATTERN : TYPE_PARAMETER_PATTERN_NAME;
                    group->parameter_pattern = (group->parameter_pattern & (TYPE_PARAMETER_PATTERN_INVALID_SLOT | TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE | TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT | TYPE_PARAMETER_PATTERN_REST_SLOT)) | pattern;
                }
                bool type_operator = ascii_word && (WORD_EQ(word, "typeof") || WORD_EQ(word, "keyof") || WORD_EQ(word, "readonly") || WORD_EQ(word, "infer"));
                bool parenthesized_query = complete_conditionals && query_operand && frame == TYPE_OPERAND_GROUP_END && parameter_position &&
                    !(group->prefix & TYPE_GROUP_TYPE_PREFIX) && !group->default_value && !computed_expression && !object_member_name;
                bool object_query = complete_conditionals && query_operand && frame == OBJECT_PROPERTY_GROUP_END && group->binding_type && !parameter_position && !group->default_value && !is_query_argument_expression(stack, size);
                bool ambiguous_object_query = object_query && group->object_query_owner == TYPE_OBJECT_QUERY_PARENTHESIZED;
                if ((parenthesized_query || ambiguous_object_query) && ascii_word && unsafe_conditional && is_type_probe_word(word, TS_NON_IDENTIFIER_QUERY_KEYWORDS, sizeof(TS_NON_IDENTIFIER_QUERY_KEYWORDS) / sizeof(TS_NON_IDENTIFIER_QUERY_KEYWORDS[0]))) *unsafe_conditional = true;
                if (complete_conditionals && frame == TYPE_OPERAND_GROUP_END && !group->default_value && !computed_expression &&
                    !group->property && !query_operand && ascii_word) {
                    bool ambiguous_start = first_operand && parameter_position && !(group->prefix & (TYPE_GROUP_PRIMARY_PREFIX | TYPE_GROUP_TYPE_PREFIX | TYPE_GROUP_PREDICATE_PREFIX | TYPE_GROUP_CONSTRUCTOR_PREFIX | TYPE_GROUP_ABSTRACT_PREFIX));
                    if ((ambiguous_start && ((group->prefix & TYPE_GROUP_READONLY_PREFIX) || is_type_probe_word(word, TS_NON_IDENTIFIER_QUERY_KEYWORDS, sizeof(TS_NON_IDENTIFIER_QUERY_KEYWORDS) / sizeof(TS_NON_IDENTIFIER_QUERY_KEYWORDS[0]))) && is_type_probe_word(word, TS_EXPRESSION_ONLY_TYPE_KEYWORDS, sizeof(TS_EXPRESSION_ONLY_TYPE_KEYWORDS) / sizeof(TS_EXPRESSION_ONLY_TYPE_KEYWORDS[0]))) ||
                        ((group->prefix & TYPE_GROUP_ASSERTS_PREFIX) && is_type_probe_word(word, TS_NON_ASSERTION_IDENTIFIER_KEYWORDS, sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS) / sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS[0])))) group->expression_only = true;
                }
                if (query_operand && ascii_word && WORD_EQ(word, "typeof")) break;
                if (frame == COMPUTED_PROPERTY_GROUP_END && !parameter_position && operand_pending && ascii_word && WORD_EQ(word, "as")) {
                    if (!scan_default_trivia(lexer, true, false)) break;
                    if (is_identifier_part(lexer->lookahead)) {
                        char next[16] = {0};
                        if (!scan_identifier(lexer, next, sizeof(next), false) || (!WORD_EQ(next, "extends") && !WORD_EQ(next, "as"))) break;
                        operand_pending = false;
                        query_operand = false;
                        first_operand = true;
                        continue;
                    }
                    if (lexer->lookahead != ']' && lexer->lookahead != '[' && lexer->lookahead != '<' && lexer->lookahead != '.' && lexer->lookahead != '|' && lexer->lookahead != '&' && lexer->lookahead != '?') break;
                }
                if (complete_conditionals && frame == TYPE_OPERAND_GROUP_END && !group->default_value &&
                    !computed_expression && !group->property && !query_operand && !first_operand && !operand_pending &&
                    !(ascii_word && (WORD_EQ(word, "extends") || WORD_EQ(word, "is"))) &&
                    !(group->prefix & (TYPE_GROUP_ASSERTS_PREFIX | TYPE_GROUP_PREDICATE_PREFIX)) &&
                    !((group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && ascii_word && WORD_EQ(word, "symbol"))) {
                    group->expression_only = true;
                }
                if (complete_conditionals && !group->default_value && !computed_expression && !object_member_name) {
                    bool predicate = ascii_word && WORD_EQ(word, "is") && !group->property && !query_operand && !first_operand && (!(group->prefix & TYPE_GROUP_ASSERTS_PREFIX) || assertion_is);
                    if (group->return_owner != TYPE_RETURN_FUNCTION && ((predicate && !operand_pending) || assertion_subject ||
                        ((group->prefix & TYPE_GROUP_PREDICATE_PREFIX) && previous_subject == TYPE_PREDICATE_SUBJECT_NONE && !(ascii_word && WORD_EQ(word, "extends")))) &&
                        !is_query_argument_expression(stack, size) && unsafe_conditional) *unsafe_conditional = true;
                    bool predicate_operator = (group->prefix & TYPE_GROUP_PREDICATE_PREFIX) && (type_operator || (ascii_word && WORD_EQ(word, "unique")));
                    group->prefix = (predicate || predicate_operator) ? TYPE_GROUP_PREDICATE_PREFIX : update_type_group_prefix(group->prefix, ascii_word ? word : EMPTY_WORD, (first_operand || ((group->prefix & TYPE_GROUP_PREDICATE_PREFIX) && previous_subject == TYPE_PREDICATE_SUBJECT_NONE && ascii_word && WORD_EQ(word, "new"))) && !group->property && !query_operand, unsafe_conditional);
                }
                if (assertion_subject && !assertion_is) group->prefix = TYPE_GROUP_ASSERTION_SUBJECT | (assertion_predicate ? TYPE_GROUP_ASSERTION_PREDICATE : 0) | (ascii_word && WORD_EQ(word, "unique") ? TYPE_GROUP_UNIQUE_PREFIX : 0);
                if (assertion_unique_completion) group->prefix = TYPE_GROUP_ASSERTION_SUBJECT | TYPE_GROUP_ASSERTION_PREDICATE;
                if (complete_conditionals && first_operand && !group->property && !group->default_value && !computed_expression && !object_member_name) {
                    if (!query_operand && frame == TYPE_OPERAND_GROUP_END && ascii_word && WORD_EQ(word, "import") && unsafe_conditional) *unsafe_conditional = true;
                    group->query_call_operand = ascii_word && (WORD_EQ(word, "typeof") || WORD_EQ(word, "import"));
                }
                group->nonreference_type = complete_conditionals && !group->default_value && !computed_expression && !query_operand && !object_member_name && !assertion_subject && !assertion_unique_completion && !(predicate_word && previous_subject == TYPE_PREDICATE_SUBJECT_NAME) && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) &&
                    (is_ascii_digit(c) || (!group->property && (group->infer_name || (ascii_word && is_nonreference_type_word(word)))));
                if ((formal_binding_owner || group->property) && parameter_pattern_position && frame == OBJECT_PROPERTY_GROUP_END && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                if ((parenthesized_query || (complete_conditionals && query_operand && frame == OBJECT_PROPERTY_GROUP_END && group->binding_type && !parameter_position && !group->default_value && !is_query_argument_expression(stack, size))) && ascii_word && WORD_EQ(word, "import")) group->prefix = TYPE_GROUP_IMPORT_QUERY_PREFIX;
                if (complete_conditionals && query_operand && !group->default_value && !computed_expression && !object_member_name && ascii_word && WORD_EQ(word, "this")) {
                    group->nonreference_type = true;
                    group->prefix = TYPE_GROUP_MEMBER_QUERY_PREFIX;
                }
                bool default_operator = ascii_word && (WORD_EQ(word, "as") || WORD_EQ(word, "satisfies") || WORD_EQ(word, "in") || WORD_EQ(word, "instanceof"));
                bool default_identifier = complete_conditionals && group->default_value && !group->default_type && !group->property && !object_member_name && !default_operator &&
                    !(parameter_position && (frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END)) && first_operand &&
                    !(ascii_word && is_type_probe_word(word, TS_EXPRESSION_PREFIX_KEYWORDS, sizeof(TS_EXPRESSION_PREFIX_KEYWORDS) / sizeof(TS_EXPRESSION_PREFIX_KEYWORDS[0])));
                if (complete_conditionals && group->default_value && !group->default_type && (group->prefix & TYPE_GROUP_DEFAULT_IDENTIFIER) &&
                    !default_operator && unsafe_conditional) *unsafe_conditional = true;
                if (group->default_value) group->prefix = default_identifier ? TYPE_GROUP_DEFAULT_IDENTIFIER : TYPE_GROUP_NO_PREFIX;
                if (group->default_parameter && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT)) {
                    bool pending = default_operator || (first_operand && ascii_word && (type_operator || is_type_probe_word(word, TS_EXPRESSION_PREFIX_KEYWORDS, sizeof(TS_EXPRESSION_PREFIX_KEYWORDS) / sizeof(TS_EXPRESSION_PREFIX_KEYWORDS[0]))));
                    group->parameter_pattern = (group->parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | (pending ? TYPE_PARAMETER_PATTERN_NONE : TYPE_PARAMETER_PATTERN_NAME);
                }
                bool default_member = complete_conditionals && group->default_value && group->property;
                bool default_assertion = complete_conditionals && group->default_value && !group->property &&
                    !(frame == OBJECT_PROPERTY_GROUP_END && parameter_position) && ascii_word &&
                    (WORD_EQ(word, "as") || WORD_EQ(word, "satisfies"));
                if (complete_conditionals && group->default_value) {
                    group->operand_required = false;
                    bool member_name = frame == OBJECT_PROPERTY_GROUP_END && parameter_position;
                    if (!group->property && !member_name && ascii_word && WORD_EQ(word, "extends") &&
                        !group->default_declaration_header && !group->default_type && end != '>') break;
                    if (!group->property && !member_name && ascii_word && (WORD_EQ(word, "class") || WORD_EQ(word, "function"))) {
                        group->default_declaration_header = true;
                    }
                    if (default_assertion) group->default_type = true;
                    if (group->default_type || end == '>') {
                        if (!group->property && ascii_word && WORD_EQ(word, "extends") &&
                            !group->default_declaration_header && !group->infer_constraint &&
                            !(parameter_position && (frame == TYPE_PARAMETER_GROUP_END || frame == METHOD_TYPE_PARAMETER_GROUP_END))) {
                            group->question_pending = true;
                        }
                        group->infer_constraint = group->infer_name;
                        group->infer_name = !group->property && ascii_word && WORD_EQ(word, "infer");
                    }
                    group->property = false;
                }
                bool computed_key = frame == COMPUTED_PROPERTY_GROUP_END && parameter_position;
                if (computed_key && !first_operand && !(ascii_word && WORD_EQ(word, "in"))) {
                    stack[size - 1].context |= TYPE_EXPRESSION_GROUP;
                    if (ascii_word && WORD_EQ(word, "instanceof")) stack[size - 1].context |= TYPE_EXPRESSION_OPERAND;
                }
                bool mapped_operand = frame == COMPUTED_PROPERTY_GROUP_END && ascii_word &&
                    ((WORD_EQ(word, "in") && parameter_position && (!first_operand || operand_pending)) ||
                     (WORD_EQ(word, "as") && !parameter_position && !first_operand && !operand_pending));
                bool prefix = !computed_key && !default_member && first_operand && type_operator;
                if (complete_conditionals && group->default_value && group->default_type) {
                    group->operand_required = prefix || (!default_member && first_operand && ascii_word &&
                        (WORD_EQ(word, "new") || WORD_EQ(word, "import") || WORD_EQ(word, "unique")));
                }
                bool extends_operand = !computed_key && !default_member && ascii_word && WORD_EQ(word, "extends") &&
                    (!complete_conditionals || (!first_operand && !operand_pending && !group->property));
                if (complete_conditionals && !group->default_value) {
                    group->operand_required = prefix || extends_operand || mapped_operand ||
                        (!computed_key && !group->property && first_operand && ascii_word &&
                         (WORD_EQ(word, "new") || WORD_EQ(word, "import")));
                    bool constraint_position = parameter_position && (frame == TYPE_PARAMETER_GROUP_END || frame == METHOD_TYPE_PARAMETER_GROUP_END);
                    if (extends_operand && !constraint_position) {
                        if (group->infer_constraint) group->conditional_candidate = true;
                        else group->question_pending = true;
                    }
                    group->infer_constraint = group->infer_name;
                    group->infer_name = prefix && WORD_EQ(word, "infer");
                    group->property = false;
                }
                operand_pending = prefix;
                query_operand = prefix && WORD_EQ(word, "typeof");
                first_operand = default_assertion || (prefix && !query_operand && !WORD_EQ(word, "infer")) || extends_operand || mapped_operand || (!computed_key && first_operand && ascii_word && (WORD_EQ(word, "new") || WORD_EQ(word, "abstract")));
                if (extends_operand || mapped_operand) {
                    parameter_position = false;
                    if (frame == TYPE_OPERAND_GROUP_END) stack[size - 1].context &= ~TYPE_GROUP_PARAMETER;
                }
                continue;
            }
            if (check_expression_operands && is_identifier_part(c)) {
                char word[16] = {0};
                bool ascii_word = scan_identifier(lexer, word, sizeof(word), false);
                bool expression_prefix = !(frame & TYPE_EXPRESSION_PROPERTY) && ascii_word &&
                    (WORD_EQ(word, "in") || WORD_EQ(word, "instanceof") || WORD_EQ(word, "typeof") || WORD_EQ(word, "new") || WORD_EQ(word, "void") || WORD_EQ(word, "delete"));
                bool member_name = (frame & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END && (frame & TYPE_EXPRESSION_PROPERTY);
                stack[size - 1].context &= ~(TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_EMPTY_GROUP | TYPE_EXPRESSION_BODY);
                if (!member_name) stack[size - 1].context &= ~TYPE_EXPRESSION_PROPERTY;
                if (!(frame & TYPE_EXPRESSION_PROPERTY) && ascii_word && WORD_EQ(word, "function")) stack[size - 1].context |= TYPE_EXPRESSION_FUNCTION;
                if (expression_prefix) stack[size - 1].context |= TYPE_EXPRESSION_OPERAND;
                first_operand = expression_prefix;
                operand_pending = false;
                query_operand = false;
                continue;
            }
            if (c == '/') {
                bool comment = false;
                CommentResult comment_result = skip_comment(lexer, &comment, false);
                if (comment_result == NO_COMMENT) break;
                if (comment_result == COMMENT_WITH_LINE_TERMINATOR) group->prefix |= TYPE_GROUP_REFERENCE_LINE_BREAK;
                if (comment_result == COMMENT_WITH_LINE_TERMINATOR && frame == OBJECT_PROPERTY_GROUP_END && !first_operand && !operand_pending) {
                    member_line_break = true;
                }
                continue;
            }
            if (is_line_terminator(c)) group->prefix |= TYPE_GROUP_REFERENCE_LINE_BREAK;
            if (is_line_terminator(c) && frame == OBJECT_PROPERTY_GROUP_END && !first_operand && !operand_pending) {
                member_line_break = true;
            }
            if (complete_conditionals && group->default_value && !group->default_type && !is_whitespace(c)) {
                if (c == '\\' && (group->prefix & TYPE_GROUP_DEFAULT_IDENTIFIER) && unsafe_conditional) *unsafe_conditional = true;
                group->prefix &= ~TYPE_GROUP_DEFAULT_IDENTIFIER;
            }
            if (complete_conditionals && group->default_value && !computed_expression &&
                (c == end || c == ',' || c == ';') &&
                (group->question_pending || group->conditional_depth ||
                 (group->conditional_branch && first_operand) ||
                 (group->default_parameter && group->operand_required))) break;
            if (complete_conditionals && group->default_value && !is_whitespace(c)) {
                if (c == ':' && parameter_position && end == ')' && !group->conditional_depth) group->default_type = true;
                if (c == ':' && group->conditional_depth) {
                    if (first_operand) break;
                    group->conditional_depth--;
                }
                if (c == ',' || c == ';') group->conditional_branch = false;
                if (c == ',' && (frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END)) group->default_type = false;
                group->property = c == '.';
                if (c == '{') {
                    if (group->default_declaration_header || !first_operand) group->default_type = false;
                    group->default_declaration_header = false;
                }
            }
            if (complete_conditionals && check_type_operands && !group->default_value && !is_whitespace(c) &&
                (group->prefix & (TYPE_GROUP_ASSERTION_PREDICATE | TYPE_GROUP_CONSTRUCTOR_PREFIX)) &&
                ((group->prefix & TYPE_GROUP_ASSERTION_PREDICATE) || c == '.' || (group->return_owner == TYPE_RETURN_FUNCTION && (c == end || c == ',' || c == ';'))) && unsafe_conditional) *unsafe_conditional = true;
            if (complete_conditionals && check_type_operands && !group->default_value && !is_query_argument_expression(stack, size) &&
                (group->prefix & TYPE_GROUP_ASSERTION_SUBJECT) && (c == '<' || c == '(' || c == '[' || c == '.' || c == '{') && unsafe_conditional) *unsafe_conditional = true;
            if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END && reference_line_break && c == '<' &&
                !first_operand && !operand_pending && !group->default_value && !group->query_call_operand && !is_query_argument_expression(stack, size) && unsafe_conditional) *unsafe_conditional = true;
            if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END && group->return_owner == TYPE_RETURN_FUNCTION &&
                !group->default_value && !is_query_argument_expression(stack, size) && (group->prefix & TYPE_GROUP_ASSERTS_PREFIX) && group->predicate_subject == TYPE_PREDICATE_SUBJECT_NAME &&
                (c == '(' || c == '[' || c == '.' || c == '{') && unsafe_conditional) *unsafe_conditional = true;
            if (complete_conditionals && (end == ')' || frame == ']' || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type && !is_query_argument_expression(stack, size))) && !group->default_value) {
                unsigned pattern = group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK;
                if ((group->parameter_pattern & TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT) && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT) && end == ')' && c == ':') group->parameter_pattern &= ~(TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE | TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT);
                if ((group->parameter_pattern & TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE) && (c == ',' || c == '=')) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                if (pattern == TYPE_PARAMETER_PATTERN_MEMBER_NAME && (c == '.' || c == '[')) { pattern = TYPE_PARAMETER_PATTERN_NAME; group->parameter_pattern = (group->parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | pattern; }
                if (pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY && (c == '.' || c == '[' || c == '=')) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                if (pattern == TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME && (c == '.' || c == '[' || c == '=' || c == ':' || c == '?')) {
                    pattern = frame == ']' && c == '?' ? TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN : TYPE_PARAMETER_PATTERN_NAME;
                    group->parameter_pattern = (group->parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | pattern;
                }
                if (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type && (context & TYPE_GROUP_PARAMETER) && !(context & TYPE_GROUP_FORMAL_BINDING) && c == '[' && (pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN)) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                if (frame != OBJECT_PROPERTY_GROUP_END && (c == '.' || c == '[' || c == '(')) group->parameter_pattern &= ~TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                if ((c == '.' || (c == '[' && !first_operand)) && (pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN)) group->parameter_pattern = (group->parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | TYPE_PARAMETER_PATTERN_NAME;
                if (c == ',' || c == ':' || c == '=') {
                    if (c == '=' && (((group->parameter_pattern & TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT) && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_COMPLETED_BINDING)) || (frame == ']' && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT)))) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                    if (c == '=' && first_operand && parameter_position && pattern == TYPE_PARAMETER_PATTERN_NONE) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                    if (pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_INVALID || pattern == TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME || pattern == TYPE_PARAMETER_PATTERN_MEMBER_NAME) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                    group->parameter_pattern &= TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT | TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE | TYPE_PARAMETER_PATTERN_INVALID_SLOT | (frame == OBJECT_PROPERTY_GROUP_END ? TYPE_PARAMETER_PATTERN_COMPLETED_BINDING : 0) | (c == '=' ? TYPE_PARAMETER_PATTERN_REST_SLOT | TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT : 0);
                }
            }
            if (complete_conditionals && check_type_operands && frame == ']' && (context & TYPE_GROUP_PARAMETER) &&
                parameter_position && !first_operand && c == '?' && !group->default_value && !group->question_pending && !group->conditional_depth) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
            if (complete_conditionals && check_type_operands && frame == ']' && (context & TYPE_GROUP_PARAMETER) &&
                parameter_position && !first_operand && c == '?' && !group->default_value &&
                (group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) != TYPE_PARAMETER_PATTERN_TYPE_ONLY &&
                (group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) != TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN && !is_query_argument_expression(stack, size)) group->expression_only = true;
            bool binding_frame = parameter_position && (frame == OBJECT_PROPERTY_GROUP_END || frame == COMPUTED_PROPERTY_GROUP_END || frame == TYPE_PARAMETER_GROUP_END || frame == METHOD_TYPE_PARAMETER_GROUP_END || frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END);
            bool completed_name = (parameter_position || (group->parameter_header && !group->default_value && end == ')' && !is_query_argument_expression(stack, size))) &&
                ((frame == OBJECT_PROPERTY_GROUP_END && !group->binding_type && (c == end || c == ',' || c == ';')) ||
                 (end == ')' && (c == end || c == ',' || c == '?') &&
                  (frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END ||
                   (frame == TYPE_OPERAND_GROUP_END && ((context & TYPE_GROUP_PARAMETER) || group->parameter_header)))));
            if (complete_conditionals && frame == ']' && group->expression_only && !group->default_value && group->operand_required &&
                (c == end || c == ',' || c == ';')) {
                if (unsafe_conditional) *unsafe_conditional = true;
                group->operand_required = false;
                group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
            }
            if (complete_conditionals && check_type_operands && !computed_expression && !group->default_value &&
                (c == end || c == ',' || c == ';') && group->operand_required && !completed_name) break;
            if (complete_conditionals && check_type_operands && !group->default_value && !computed_expression &&
                (c == end || c == ',' || c == ';') && !completed_name && (group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && !(group->prefix & TYPE_GROUP_ASSERTION_SUBJECT) &&
                (frame == TYPE_OPERAND_GROUP_END || frame == '>' || (frame == ']' && !(context & TYPE_GROUP_PARAMETER)) || (frame == OBJECT_PROPERTY_GROUP_END && group->binding_type) ||
                 ((frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END) && !parameter_position)) &&
                !is_query_argument_expression(stack, size) && unsafe_conditional) *unsafe_conditional = true;
            if (complete_conditionals && completed_name && c == '?') group->parameter_pattern |= TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT;
            if (complete_conditionals && completed_name) {
                group->operand_required = false;
                if (c == ',') operand_pending = false;
            }
            if (complete_conditionals && check_type_operands && !group->default_value && !is_whitespace(c)) {
                group->infer_name = false;
                group->infer_constraint = false;
                if ((c == end || c == ',' || c == ';') && (group->question_pending || group->conditional_depth || (group->conditional_branch && (first_operand || group->property)))) break;
                if (c == '?' && group->conditional_candidate) group->question_pending = true;
                if (c == '?' || c == ',' || c == ';') group->conditional_candidate = false;
                if (c == '?' && frame == TYPE_OPERAND_GROUP_END && (!(context & TYPE_GROUP_PARAMETER) || group->return_owner != TYPE_RETURN_NONE) && !group->question_pending && !group->conditional_depth && !is_query_argument_expression(stack, size)) group->expression_only = true;
                if (c == '?' && group->question_pending) {
                    if (first_operand || operand_pending || group->property) break;
                    group->question_pending = false;
                    group->conditional_depth++;
                    group->conditional_branch = true;
                } else if (c == ':' && (!binding_frame || group->conditional_depth)) {
                    if (group->question_pending || (group->conditional_branch && (first_operand || group->property))) break;
                    if (group->conditional_depth) group->conditional_depth--;
                }
                if (c == ',' || c == ';') group->conditional_branch = false;
                group->property = c == '.';
            }
            if (complete_conditionals && !group->default_value && !is_whitespace(c) && c != '/' && c != end && !is_query_argument_expression(stack, size)) group->predicate_subject = (c == ',' || c == ':' || c == ';') ? TYPE_PREDICATE_SUBJECT_NONE : TYPE_PREDICATE_SUBJECT_COMPOSED;
            bool expression_operand = (frame & TYPE_EXPRESSION_OPERAND) != 0;
            bool parameter_default = (parameter_position || (group->parameter_header && !is_query_argument_expression(stack, size))) && end == ')' && c == '=';
            if (complete_conditionals && check_type_operands && !computed_expression && !group->default_value &&
                (frame != OBJECT_PROPERTY_GROUP_END || group->binding_type) && is_type_probe_punctuation(c)) {
                if ((c != '+' && c != '-') || (!first_operand && !operand_pending)) break;
                if ((group->prefix & TYPE_GROUP_ABSTRACT_PREFIX) && frame == TYPE_OPERAND_GROUP_END && !is_query_argument_expression(stack, size)) group->expression_only = true;
                advance(lexer);
                if (!scan_default_trivia(lexer, true, false)) break;
                if (lexer->lookahead == '.') advance(lexer);
                if (!is_ascii_digit(lexer->lookahead)) break;
                continue;
            }
            if (frame == OBJECT_PROPERTY_GROUP_END) {
                if (c == ':' && !group->default_value) { group->binding_type = true; group->parameter_pattern &= ~TYPE_PARAMETER_PATTERN_COMPLETED_BINDING; }
                else if (c == ',' || c == ';') group->binding_type = false;
            }
            if (c == ',' && group->default_parameter) {
                group->parameter_pattern &= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
                group->default_value = false;
                group->default_parameter = false;
                group->default_declaration_header = false;
                group->default_type = false;
            }
            bool consumed_operator = check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && (!complete_conditionals || group->exact_object) && c == '|';
            if (consumed_operator) {
                advance(lexer);
                if (lexer->lookahead == '}') {
                    c = '}';
                    consumed_operator = false;
                }
            }
            if (check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && first_operand && !parameter_position && (c == '}' || c == ',' || c == ';')) break;
            if (check_type_operands && operand_pending && (c == '.' || c == '-' || c == '+') && !(parameter_position && frame == COMPUTED_PROPERTY_GROUP_END)) {
                if (query_operand || !first_operand) break;
                advance(lexer);
                if (c != '.') {
                    if (!scan_default_trivia(lexer, true, false)) break;
                    if (lexer->lookahead == '.') advance(lexer);
                }
                if (!is_ascii_digit(lexer->lookahead)) break;
                operand_pending = false;
                first_operand = false;
                parameter_position = false;
                continue;
            }
            if (check_type_operands && operand_pending && !binding_frame && (c == ':' || c == '?' || c == ',' || c == ';')) {
                if (!parameter_position || (frame == TYPE_OPERAND_GROUP_END && !(context & TYPE_GROUP_PARAMETER)) || (end != ')' && end != ']') || (c != ':' && c != '?')) break;
                advance(lexer);
                if (!scan_default_trivia(lexer, true, false)) break;
                if (c == '?') {
                    if (lexer->lookahead != ':') break;
                    advance(lexer);
                    if (!scan_default_trivia(lexer, true, false)) break;
                }
                int32_t operand = lexer->lookahead;
                if (lexer_eof(lexer) || operand == ')' || operand == ']' || operand == '}' || operand == ',' || operand == ';' || operand == ':' || operand == '=' || operand == '>') break;
                if (frame == TYPE_OPERAND_GROUP_END) stack[size - 1].context = FUNCTION_PARAMETER_GROUP_END;
                first_operand = true;
                operand_pending = false;
                query_operand = false;
                parameter_position = false;
                continue;
            }
            if (check_type_operands && operand_pending && (c == '%' || c == '^' || c == '!' || c == '~' || c == '@' || c == '#' || (c == '=' && !binding_frame && !parameter_default) || (c == '>' && !binding_frame) || c == '|' || c == '&')) break;
            if (check_type_operands && operand_pending && parameter_default && !binding_frame) stack[size - 1].context = FUNCTION_PARAMETER_GROUP_END;
            if (check_type_operands && (context & TYPE_GROUP_PARAMETER) && c == ':' && frame == TYPE_OPERAND_GROUP_END && (!group->default_value || !group->conditional_branch)) stack[size - 1].context = FUNCTION_PARAMETER_GROUP_END;
            bool expression_annotation = check_expression_operands && c == ':' &&
                ((end == ')' && (first_operand || (context & TYPE_GROUP_PARAMETER))) || (context & TYPE_EXPRESSION_METHOD_BODY));
            if (expression_annotation) {
                stack[size - 1].context &= ~TYPE_EXPRESSION_OPERAND;
                stack[size - 1].context |= TYPE_EXPRESSION_TYPE;
            }
            if (complete_conditionals && check_type_operands && !computed_expression && !group->default_value &&
                (frame != OBJECT_PROPERTY_GROUP_END || group->binding_type) && (c == '|' || c == '&' || c == '.')) {
                group->operand_required = true;
            }
            if (!consumed_operator) advance(lexer);
            if (complete_conditionals && completed_rest_default && c == '=' && lexer->lookahead != '=' && lexer->lookahead != '>') group->parameter_pattern |= TYPE_PARAMETER_PATTERN_INVALID_SLOT;
            if (complete_conditionals && group->default_parameter && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT) && !is_whitespace(c) &&
                c != '.' && c != '[' && !(c == '!' && lexer->lookahead != '=')) group->parameter_pattern &= ~TYPE_PARAMETER_PATTERN_MASK;
            if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END &&
                (c == '&' || c == '|' || c == '?') && lexer->lookahead == c &&
                !computed_expression && !group->default_value && !is_query_argument_expression(stack, size)) group->expression_only = true;
            if (parameter_pattern_position && end == ')' && (c == '|' || c == '&') && !group->binding_type && !is_query_argument_expression(stack, size)) group->parameter_pattern = TYPE_PARAMETER_PATTERN_INVALID_SLOT | TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN;
            if (complete_conditionals && check_type_operands && frame == ']' && (context & TYPE_GROUP_PARAMETER) && (c == '|' || c == '&') &&
                !group->default_value && !is_query_argument_expression(stack, size)) group->parameter_pattern = (group->parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT) | TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN;
            if (complete_conditionals && check_type_operands && frame == ']' && c == '=' && lexer->lookahead != '>' &&
                !group->default_value && !is_query_argument_expression(stack, size)) {
                group->expression_only = true;
                group->operand_required = true;
            }
            if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END &&
                ((c == '=' && lexer->lookahead != '>') || c == ',') && !computed_expression && !group->default_value &&
                !is_query_argument_expression(stack, size)) {
                group->expression_only = true;
                group->parameter_header = true;
            }
            if (complete_conditionals && group->default_value && c == '?' && !computed_expression &&
                !(lexer->lookahead == ':' && parameter_position &&
                  (binding_frame || (context & TYPE_GROUP_PARAMETER)))) {
                if (lexer->lookahead == '?') advance(lexer);
                else {
                    bool optional_chain = lexer->lookahead == '.';
                    if (optional_chain) {
                        advance(lexer);
                        optional_chain = !is_ascii_digit(lexer->lookahead);
                        group->property = optional_chain;
                        optional_chain_dot = optional_chain;
                    }
                    if (!optional_chain) {
                        group->question_pending = false;
                        group->conditional_depth++;
                        group->conditional_branch = true;
                    }
                }
            }
            if (complete_conditionals && check_type_operands && !group->default_value && frame == OBJECT_PROPERTY_GROUP_END && (context & TYPE_GROUP_PARAMETER) && !group->binding_type && c == '=' && lexer->lookahead != '=' && lexer->lookahead != '>' && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT)) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
            if (!group->default_value && lexer->lookahead != '>' &&
                (parameter_default || (check_type_operands && c == '=' &&
                 (frame == FUNCTION_PARAMETER_GROUP_END || frame == METHOD_PARAMETER_GROUP_END)) ||
                 (complete_conditionals && check_type_operands && c == '=' && frame == OBJECT_PROPERTY_GROUP_END && group->binding_type && (previous_parameter_pattern == TYPE_PARAMETER_PATTERN_NAME || previous_parameter_pattern == TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME) && !is_query_argument_expression(stack, size)))) {
                if (complete_conditionals && ((group->operand_required && !parameter_default) ||
                    group->question_pending || group->conditional_depth ||
                    (group->conditional_branch && (first_operand || group->property)))) break;
                if (frame == OBJECT_PROPERTY_GROUP_END && (context & TYPE_GROUP_PARAMETER)) group->parameter_pattern |= TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                group->operand_required = complete_conditionals;
                group->conditional_branch = false;
                group->default_value = true;
                group->default_parameter = true;
                group->default_declaration_header = false;
                group->default_type = false;
            }
            if (complete_conditionals && check_type_operands && !computed_expression && !group->default_value && c == '?' &&
                !scan_type_question_tail(lexer, group->conditional_depth != 0)) break;
            if (check_type_operands && frame == TYPE_OPERAND_GROUP_END && (c == '|' || c == '&' || c == '=' || c == '<' || (c == '[' && !first_operand))) stack[size - 1].context &= ~TYPE_GROUP_PARAMETER;
            if (complete_conditionals && check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && (context & TYPE_GROUP_PARAMETER) && parameter_position && first_operand && c == '.' && lexer->lookahead == '.') {
                advance(lexer);
                if (lexer->lookahead != '.') break;
                advance(lexer);
                group->parameter_pattern |= TYPE_PARAMETER_PATTERN_REST_SLOT | TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                group->property = false;
                continue;
            }
            if (check_type_operands && frame == TYPE_OPERAND_GROUP_END && parameter_position && first_operand && c == '.' && lexer->lookahead == '.') {
                advance(lexer);
                if (lexer->lookahead != '.') break;
                advance(lexer);
                if (complete_conditionals && !group->default_value) { group->expression_only = true; group->parameter_header = true; group->parameter_pattern |= TYPE_PARAMETER_PATTERN_REST_SLOT; group->property = false; }
                continue;
            }
            if (complete_conditionals && check_type_operands && frame == ']' && parameter_position && first_operand && c == '.' && lexer->lookahead == '.') {
                advance(lexer);
                if (lexer->lookahead != '.') break;
                advance(lexer);
                group->parameter_pattern |= TYPE_PARAMETER_PATTERN_REST_SLOT;
                group->property = false;
                continue;
            }
            if (c == '=' && lexer->lookahead != '>') stack[size - 1].context &= ~TYPE_EXPRESSION_TYPE;
            if (check_expression_operands && end == ')') {
                if (c == '=' || c == '?' || c == ':') stack[size - 1].context &= ~TYPE_GROUP_PARAMETER;
                else if (c == ',') stack[size - 1].context |= TYPE_GROUP_PARAMETER;
            }
            bool expression_postfix = (computed_expression || check_expression_operands) && (c == '+' || c == '-') && lexer->lookahead == c && !expression_operand && !first_operand;
            if (html_comments && (c == '<' || c == '-') && scan_type_html_comment_tail(lexer, c)) break;
            if (complete_conditionals && check_type_operands && query_operand &&
                (c == '(' || c == '[' || c == '{' || c == '<') && unsafe_conditional) *unsafe_conditional = true;
            if (c == end) {
                bool expression_arrow = (context & TYPE_EXPRESSION_GROUP) && ((frame & TYPE_GROUP_ROLE_MASK) == FUNCTION_PARAMETER_GROUP_END || (check_expression_operands && expression_operand && (frame & TYPE_EXPRESSION_EMPTY_GROUP) && end == ')'));
                if ((context & TYPE_EXPRESSION_METHOD_BODY) || (check_expression_operands && expression_operand && !expression_arrow)) break;
                if (check_type_operands && frame == COMPUTED_PROPERTY_GROUP_END && !parameter_position && first_operand) break;
                if (check_type_operands && (frame == TYPE_PARAMETER_GROUP_END || frame == METHOD_TYPE_PARAMETER_GROUP_END)) {
                    if (!scan_default_trivia(lexer, true, false) || lexer->lookahead != '(') break;
                    advance(lexer);
                    stack[size - 1].context = frame == METHOD_TYPE_PARAMETER_GROUP_END ? METHOD_PARAMETER_GROUP_END : FUNCTION_PARAMETER_GROUP_END;
                    group->conditional_branch = false;
                    operand_pending = false;
                    first_operand = true;
                    query_operand = false;
                    parameter_position = true;
                    continue;
                }
                if (check_type_operands && operand_pending && parameter_position && (frame == OBJECT_PROPERTY_GROUP_END || frame == COMPUTED_PROPERTY_GROUP_END || frame == METHOD_PARAMETER_GROUP_END)) operand_pending = false;
                if (frame == METHOD_PARAMETER_GROUP_END && operand_pending) break;
                if (expression_arrow && end == ')') {
                    if (!scan_default_trivia(lexer, true, false)) break;
                    if (lexer->lookahead == ':') expression_arrow = false;
                }
                unsigned pattern = group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK;
                bool invalid_parameter = (group->parameter_pattern & (TYPE_PARAMETER_PATTERN_INVALID_SLOT | TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE)) || pattern == TYPE_PARAMETER_PATTERN_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN || pattern == TYPE_PARAMETER_PATTERN_INVALID || pattern == TYPE_PARAMETER_PATTERN_PUNCTUATED_NAME || pattern == TYPE_PARAMETER_PATTERN_MEMBER_NAME ||
                    (frame == OBJECT_PROPERTY_GROUP_END && (context & TYPE_GROUP_PARAMETER) && !(context & TYPE_GROUP_FORMAL_BINDING) && !(group->parameter_pattern & TYPE_PARAMETER_PATTERN_COMPLETED_BINDING));
                bool closing_line_break = false;
                if (complete_conditionals && check_type_operands && invalid_parameter && end == ')' &&
                    scan_default_trivia_with_line_break(lexer, true, false, &closing_line_break) && lexer->lookahead == '=' && unsafe_conditional) *unsafe_conditional = true;
                bool parameter_header = (group->parameter_header || (completed_name && (group->prefix & TYPE_GROUP_UNIQUE_PREFIX))) && !invalid_parameter && end == ')' &&
                    scan_default_trivia_with_line_break(lexer, true, false, &closing_line_break) && lexer->lookahead == '=';
                bool return_identifier = false;
                bool arrow_header = expression_arrow || frame == FUNCTION_PARAMETER_GROUP_END || (check_type_operands && (operand_pending || (frame == TYPE_OPERAND_GROUP_END && first_operand)));
                if (arrow_header) {
                    if (end != ')' || (operand_pending && !parameter_position)) break;
                    if (!scan_default_trivia(lexer, true, false) || lexer->lookahead != '=') break;
                    advance(lexer);
                    if (lexer->lookahead != '>') break;
                    advance(lexer);
                    bool return_operand = scan_default_trivia(lexer, true, false);
                    while (!expression_arrow && return_operand && (lexer->lookahead == '|' || lexer->lookahead == '&')) {
                        advance(lexer);
                        return_operand = scan_default_trivia(lexer, true, false);
                    }
                    if (!return_operand || lexer_eof(lexer)) break;
                    int32_t operand = lexer->lookahead;
                    if (expression_arrow) {
                        if (operand == ')' || operand == ']' || operand == '}' || operand == ',' || operand == ';' || operand == ':' || operand == '=' || operand == '>' || operand == '|' || operand == '&' || operand == '?') break;
                    } else if (operand == '\\') {
                        if (!scan_type_identifier_operand(lexer)) break;
                        return_identifier = true;
                    } else if (operand == '.' || operand == '-' || operand == '+') {
                        advance(lexer);
                        if (operand != '.') {
                            if (!scan_default_trivia(lexer, true, false)) break;
                            if (lexer->lookahead == '.') advance(lexer);
                        }
                        if (!is_ascii_digit(lexer->lookahead)) break;
                    } else if (operand == '%' || operand == '^' || operand == '!' || operand == '~' || operand == '@' || operand == '#' || operand == ')' || operand == ']' || operand == '}' || operand == ',' || operand == ';' || operand == ':' || operand == '=' || operand == '>' || operand == '|' || operand == '&' || operand == '?') break;
                }
                if (complete_conditionals && check_type_operands && arrow_header && invalid_parameter && unsafe_conditional) *unsafe_conditional = true;
                operand_pending = arrow_header && !return_identifier;
                first_operand = operand_pending;
                query_operand = false;
                if (arrow_header) parameter_position = false;
                if (complete_conditionals && group->default_value && frame == METHOD_PARAMETER_GROUP_END && size > 1) {
                    if (!scan_default_trivia(lexer, true, false)) break;
                    if (lexer->lookahead == ':') stack[size - 2].default_type = true;
                }
                if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END &&
                    !is_query_argument_expression(stack, size) && !arrow_header && !parameter_header && group->expression_only && unsafe_conditional) *unsafe_conditional = true;
                if (complete_conditionals && check_type_operands && !group->default_value && !is_query_argument_expression(stack, size) &&
                    frame == TYPE_OPERAND_GROUP_END && (group->prefix & TYPE_GROUP_UNIQUE_PREFIX) && !(group->prefix & TYPE_GROUP_ASSERTION_SUBJECT) && !arrow_header && !parameter_header && unsafe_conditional) *unsafe_conditional = true;
                if (complete_conditionals && check_type_operands && !group->default_value && group->expression_only &&
                    (frame == ']' || frame == OBJECT_PROPERTY_GROUP_END) && !is_query_argument_expression(stack, size)) {
                    if (size == 1 || invalid_parameter) { if (unsafe_conditional) *unsafe_conditional = true; }
                    else { stack[size - 2].expression_only = true; stack[size - 2].parameter_header = true; }
                }
                closing_line_break = closing_line_break && !arrow_header && !parameter_header && lexer->lookahead != '=';
                if (--size == 0) {
                    if (completion && closing_line_break) *completion |= TYPE_GROUP_TRAILING_LINE_BREAK;
                    if (completion && arrow_header) *completion |= return_identifier ? TYPE_GROUP_RETURN_IDENTIFIER : TYPE_GROUP_RETURN_OPERAND;
                    result = true;
                    break;
                }
                if (closing_line_break && (stack[size - 1].context & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END) member_line_break = true;
                if ((arrow_header || frame == METHOD_PARAMETER_GROUP_END) && (stack[size - 1].object_query_owner & TYPE_OBJECT_QUERY_PARENTHESIZED)) stack[size - 1].object_query_owner |= TYPE_OBJECT_QUERY_RETURN;
                if (complete_conditionals && check_type_operands) {
                    if (arrow_header) {
                        stack[size - 1].predicate_subject = return_identifier ? TYPE_PREDICATE_SUBJECT_NAME : TYPE_PREDICATE_SUBJECT_NONE;
                        stack[size - 1].return_owner = (stack[size - 1].prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) ? TYPE_RETURN_CONSTRUCTOR : TYPE_RETURN_FUNCTION;
                    }
                    if (arrow_header && !stack[size - 1].default_value && (stack[size - 1].context & TYPE_GROUP_ROLE_MASK) == TYPE_OPERAND_GROUP_END && !is_query_argument_expression(stack, size)) stack[size - 1].context &= ~TYPE_GROUP_FORMAL_BINDING;
                    if (stack[size - 1].default_parameter && (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_REST_SLOT)) {
                        if (arrow_header && !stack[size - 1].default_type) stack[size - 1].parameter_pattern &= ~TYPE_PARAMETER_PATTERN_REST_SLOT;
                        else if (frame == TYPE_OPERAND_GROUP_END && !arrow_header) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | TYPE_PARAMETER_PATTERN_NAME;
                    }
                    if (arrow_header && !stack[size - 1].default_value && (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT) | TYPE_PARAMETER_PATTERN_NON_PATTERN;
                    if (frame == OBJECT_PROPERTY_GROUP_END && invalid_parameter && (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME) {
                        stack[size - 1].parameter_pattern |= TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE;
                        if (!group->binding_type && pattern == TYPE_PARAMETER_PATTERN_NONE && !(group->parameter_pattern & (TYPE_PARAMETER_PATTERN_INVALID_SLOT | TYPE_PARAMETER_PATTERN_OPTIONAL_SLOT))) stack[size - 1].parameter_pattern |= TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT;
                    }
                    if (frame == ']' && (context & TYPE_GROUP_PARAMETER) && invalid_parameter && (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT) | TYPE_PARAMETER_PATTERN_NON_PATTERN;
                    if ((stack[size - 1].context & TYPE_GROUP_ROLE_MASK) == ']' && (stack[size - 1].context & TYPE_GROUP_PARAMETER) &&
                        (frame == '>' || (frame == ']' && !(context & TYPE_GROUP_PARAMETER) && pattern == TYPE_PARAMETER_PATTERN_NONE))) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT) | TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN;
                    if ((stack[size - 1].context & TYPE_GROUP_ROLE_MASK) == ']' && (stack[size - 1].context & TYPE_GROUP_PARAMETER) &&
                        ((frame == ']' && (context & TYPE_GROUP_PARAMETER)) || frame == OBJECT_PROPERTY_GROUP_END)) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | (invalid_parameter ? TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN : TYPE_PARAMETER_PATTERN_TYPE_ONLY);
                    if (frame == '>' && (stack[size - 1].context & TYPE_GROUP_END_MASK) == ')' && !stack[size - 1].default_value &&
                        (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME && !is_query_argument_expression(stack, size)) stack[size - 1].parameter_pattern = (stack[size - 1].parameter_pattern & ~TYPE_PARAMETER_PATTERN_MASK) | TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN;
                    if (!stack[size - 1].default_value && !(stack[size - 1].prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && (stack[size - 1].context & TYPE_GROUP_END_MASK) == ')' &&
                        (stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_NAME && !is_query_argument_expression(stack, size) &&
                        ((frame == TYPE_OPERAND_GROUP_END && !arrow_header) || frame == OBJECT_PROPERTY_GROUP_END ||
                         (frame == ']' && ((context & TYPE_GROUP_PARAMETER) || !first_operand)))) stack[size - 1].parameter_header = true;
                    if (!arrow_header && ((context & TYPE_GROUP_FORMAL_BINDING) || (frame == ']' && !(context & TYPE_GROUP_PARAMETER) && !(stack[size - 1].parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT)) || (!invalid_parameter && pattern != TYPE_PARAMETER_PATTERN_TYPE_ONLY && pattern != TYPE_PARAMETER_PATTERN_TYPE_ONLY_NON_PATTERN)) && (stack[size - 1].context & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END && stack[size - 1].binding_type && !stack[size - 1].default_value) stack[size - 1].parameter_pattern |= TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                    if (((frame == ']' && (context & TYPE_GROUP_PARAMETER) && !invalid_parameter) || (frame == OBJECT_PROPERTY_GROUP_END && !invalid_parameter && (group->parameter_pattern & TYPE_PARAMETER_PATTERN_COMPLETED_BINDING))) && !stack[size - 1].default_value && (stack[size - 1].context & TYPE_GROUP_END_MASK) == ')' && !is_query_argument_expression(stack, size)) stack[size - 1].parameter_pattern |= TYPE_PARAMETER_PATTERN_COMPLETED_BINDING;
                    TypeGroupPrefix prefix = stack[size - 1].prefix;
                    bool parenthesized_operand = frame == TYPE_OPERAND_GROUP_END && !arrow_header && !(context & TYPE_QUERY_ARGUMENT_GROUP);
                    if (unsafe_conditional && (((prefix & TYPE_GROUP_PRIMARY_PREFIX) && arrow_header) ||
                        ((prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && !arrow_header && !parenthesized_operand) ||
                        ((prefix & TYPE_GROUP_ABSTRACT_PREFIX) && end == ')'))) *unsafe_conditional = true;
                    if (parenthesized_operand && prefix != TYPE_GROUP_NO_PREFIX) stack[size - 1].nonreference_type = true;
                    if (!parenthesized_operand) stack[size - 1].prefix &= TYPE_GROUP_IMPORT_QUERY_PREFIX;
                    else stack[size - 1].prefix |= TYPE_GROUP_PARENTHESIZED_HEADER;
                    if (parenthesized_operand && (group->prefix & (TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX)) == (TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX)) stack[size - 1].prefix |= TYPE_GROUP_IMPORT_QUERY_PREFIX | TYPE_GROUP_MEMBER_QUERY_PREFIX;
                }
                if (complete_conditionals && check_type_operands && frame == ')' && !(context & TYPE_QUERY_ARGUMENT_GROUP) && !is_query_argument_expression(stack, size) && !arrow_header && unsafe_conditional) *unsafe_conditional = true;
                if (complete_conditionals && check_type_operands && !group->default_value && !arrow_header && !(context & TYPE_QUERY_ARGUMENT_GROUP) &&
                    (frame == TYPE_OPERAND_GROUP_END || frame == OBJECT_PROPERTY_GROUP_END || frame == '>' || frame == ']')) {
                    stack[size - 1].nonreference_type = true;
                }
                if (complete_conditionals && check_type_operands && !group->default_value && (context & TYPE_QUERY_ARGUMENT_GROUP)) {
                    stack[size - 1].prefix |= TYPE_GROUP_MEMBER_QUERY_PREFIX;
                    stack[size - 1].nonreference_type = true;
                }
                if (expression_arrow) stack[size - 1].context |= TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_BODY;
                if ((context & TYPE_EXPRESSION_GROUP) && (frame & TYPE_GROUP_ROLE_MASK) == METHOD_PARAMETER_GROUP_END) stack[size - 1].context |= TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_METHOD_BODY;
                continue;
            }
            if (c == '\'' || c == '"' || c == '`') {
                if (group->return_owner != TYPE_RETURN_FUNCTION && (group->prefix & TYPE_GROUP_PREDICATE_PREFIX) && previous_predicate_subject == TYPE_PREDICATE_SUBJECT_NONE && unsafe_conditional) *unsafe_conditional = true;
                if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END && !group->default_value && !computed_expression && !group->property && !query_operand && !first_operand && !operand_pending && previous_predicate_subject != TYPE_PREDICATE_SUBJECT_NONE && !(group->prefix & (TYPE_GROUP_ASSERTS_PREFIX | TYPE_GROUP_PREDICATE_PREFIX))) group->expression_only = true;
                push = c | (check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && parameter_position ? PROPERTY_NAME_GROUP : 0);
                if (c == '`' && frame == COMPUTED_PROPERTY_GROUP_END && parameter_position) push |= TYPE_EXPRESSION_GROUP;
            }
            else if (c == '=') {
                if (lexer->lookahead == '>') {
                    group->return_owner = constructor_header ? TYPE_RETURN_CONSTRUCTOR : TYPE_RETURN_FUNCTION;
                    if (group->object_query_owner & TYPE_OBJECT_QUERY_PARENTHESIZED) group->object_query_owner |= TYPE_OBJECT_QUERY_RETURN;
                    group->predicate_subject = TYPE_PREDICATE_SUBJECT_NONE;
                    if (complete_conditionals && check_type_operands && completed_parenthesized_operand && !group->default_value && previous_parameter_pattern == TYPE_PARAMETER_PATTERN_NAME) group->parameter_pattern = (group->parameter_pattern & TYPE_PARAMETER_PATTERN_INVALID_SLOT) | TYPE_PARAMETER_PATTERN_NON_PATTERN;
                    if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END &&
                        !group->default_value && !completed_parenthesized_operand) group->expression_only = true;
                    advance(lexer);
                    if (context & TYPE_EXPRESSION_TYPE) {
                        stack[size - 1].context &= ~TYPE_EXPRESSION_TYPE;
                        stack[size - 1].context |= TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_BODY;
                    }
                    if (check_expression_operands || computed_expression) stack[size - 1].context |= TYPE_EXPRESSION_BODY;
                }
            }
            else if (c == '<') push = check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && parameter_position ? METHOD_TYPE_PARAMETER_GROUP_END : check_type_operands && first_operand ? TYPE_PARAMETER_GROUP_END : '>';
            else if (c == '(') {
                push = check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && parameter_position ? METHOD_PARAMETER_GROUP_END : check_type_operands && !binding_frame && (operand_pending || first_operand) ? TYPE_OPERAND_GROUP_END : ')';
                if (check_type_operands && (group->prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX)) push |= TYPE_GROUP_FORMAL_BINDING;
                if (check_type_operands && group->query_call_operand && !group->default_value && push == ')') push |= TYPE_QUERY_ARGUMENT_GROUP;
            }
            else if (c == '[') {
                push = check_type_operands && frame == OBJECT_PROPERTY_GROUP_END && parameter_position ? COMPUTED_PROPERTY_GROUP_END : ']';
                if (push == ']' && parameter_pattern_position && first_operand) push |= TYPE_GROUP_PARAMETER;
            }
            else if (c == '{') {
                if (complete_conditionals && check_type_operands && frame == TYPE_OPERAND_GROUP_END &&
                    !group->default_value && !first_operand && !operand_pending) {
                    group->expression_only = true;
                }
                push = check_type_operands ? OBJECT_PROPERTY_GROUP_END : '}';
                if (check_type_operands && parameter_pattern_position && first_operand) push |= TYPE_GROUP_PARAMETER;
                if (check_type_operands && !computed_expression && lexer->lookahead == '|') {
                    advance(lexer);
                    exact_object = true;
                }
            }
            else if (c == ')' || c == ']' || c == '}' || (c == ';' && end == '>')) break;
            if (computed_expression && !is_whitespace(c) && !(c == ':' && !first_operand)) stack[size - 1].context |= TYPE_EXPRESSION_GROUP;
            if (push && computed_expression) push |= TYPE_EXPRESSION_GROUP;
            if ((computed_expression || check_expression_operands) && !is_whitespace(c)) {
                bool member_name = (frame & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END && (frame & TYPE_EXPRESSION_PROPERTY);
                bool method_body = c == '{' && (frame & TYPE_EXPRESSION_METHOD_BODY) && !first_operand;
                if (c == '{' && !(frame & TYPE_EXPRESSION_BODY) && !method_body) push = OBJECT_PROPERTY_GROUP_END | TYPE_EXPRESSION_GROUP | TYPE_EXPRESSION_PROPERTY;
                if (method_body) stack[size - 1].context &= ~TYPE_EXPRESSION_METHOD_BODY;
                if (c == '(' && (member_name || (frame & TYPE_EXPRESSION_FUNCTION))) {
                    push = METHOD_PARAMETER_GROUP_END | TYPE_EXPRESSION_GROUP | TYPE_GROUP_PARAMETER;
                    stack[size - 1].context &= ~TYPE_EXPRESSION_FUNCTION;
                }
                if (c == ',' && (frame & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END) stack[size - 1].context |= TYPE_EXPRESSION_PROPERTY;
                if (c == '(') push |= TYPE_GROUP_PARAMETER;
                if (push) stack[size - 1].context &= ~TYPE_EXPRESSION_BODY;
                stack[size - 1].context &= ~TYPE_EXPRESSION_EMPTY_GROUP;
                if (expression_postfix && lexer->lookahead == c) advance(lexer);
                if (!expression_postfix && (c == '+' || c == '-' || (c == '*' && !member_name && !(frame & TYPE_EXPRESSION_FUNCTION)) || c == '%' || c == '^' || c == '|' || c == '&' || c == '=' || c == '>' || c == '?' || c == '~' || (c == '!' && lexer->lookahead == '=') || (c == ':' && (end != '}' || (frame & TYPE_GROUP_ROLE_MASK) == TYPE_SUBSTITUTION_GROUP_END || (frame & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END)) || (c == ',' && end == ']' && (frame & TYPE_GROUP_ROLE_MASK) == COMPUTED_PROPERTY_GROUP_END))) {
                    stack[size - 1].context |= TYPE_EXPRESSION_OPERAND;
                    stack[size - 1].context &= ~TYPE_EXPRESSION_PROPERTY;
                } else if (c == '.') {
                    stack[size - 1].context |= TYPE_EXPRESSION_PROPERTY;
                    if (is_ascii_digit(lexer->lookahead)) stack[size - 1].context &= ~TYPE_EXPRESSION_OPERAND;
                } else if (push) {
                    stack[size - 1].context &= ~TYPE_EXPRESSION_OPERAND;
                    if (!member_name || c != '[') stack[size - 1].context &= ~TYPE_EXPRESSION_PROPERTY;
                    if (c == '(' && (push & TYPE_GROUP_ROLE_MASK) != METHOD_PARAMETER_GROUP_END && ((expression_operand && !(frame & TYPE_EXPRESSION_PROPERTY)) || (computed_expression && first_operand))) push |= TYPE_EXPRESSION_OPERAND | TYPE_EXPRESSION_EMPTY_GROUP;
                }
            }
            if (!is_whitespace(c)) {
                if (close == UNTYPED_PARAMETER_GROUP_END && size == 1) {
                    if (c == ',') {
                        slot_named = false;
                        slot_annotation = false;
                    } else if (c == ':' || c == '=') slot_annotation = true;
                }
                bool member_separator = c == ';' && frame == OBJECT_PROPERTY_GROUP_END;
                first_operand = c == '(' || c == '[' || c == '{' || c == '<' || c == ',' || c == '|' || c == '&' || c == '?' || c == ':' || c == '=' || member_separator;
                parameter_position = c == '(' || c == '[' || c == '{' || c == ',' || member_separator || push == TYPE_PARAMETER_GROUP_END || push == METHOD_TYPE_PARAMETER_GROUP_END || (c == '?' && (frame == OBJECT_PROPERTY_GROUP_END || frame == TYPE_OPERAND_GROUP_END) && parameter_position);
                if (optional_chain_dot) {
                    first_operand = false;
                    parameter_position = false;
                }
                operand_pending = expression_annotation;
                query_operand = false;
            }
        }
        if (push) {
            if (formal_binding_owner) push |= TYPE_GROUP_FORMAL_BINDING;
            if (parameter_pattern_position) {
                unsigned pattern = (group->parameter_pattern & TYPE_PARAMETER_PATTERN_MASK) == TYPE_PARAMETER_PATTERN_INVALID ? TYPE_PARAMETER_PATTERN_INVALID : c == '\'' || c == '"' || c == '`' ? TYPE_PARAMETER_PATTERN_NON_PATTERN : TYPE_PARAMETER_PATTERN_NAME;
                group->parameter_pattern = (group->parameter_pattern & (TYPE_PARAMETER_PATTERN_INVALID_SLOT | TYPE_PARAMETER_PATTERN_OBJECT_CANDIDATE | TYPE_PARAMETER_PATTERN_ANNOTATABLE_OBJECT | TYPE_PARAMETER_PATTERN_REST_SLOT)) | pattern;
            }
            group->operand_required = false;
            if (size == capacity && !grow_type_group_stack(&stack, inline_stack, &capacity)) break;
            if ((push & TYPE_GROUP_ROLE_MASK) == TYPE_OPERAND_GROUP_END && !(push & TYPE_EXPRESSION_GROUP)) push |= TYPE_GROUP_PARAMETER;
            bool default_value = stack[size - 1].default_value;
            bool default_type = stack[size - 1].default_type || (default_value && c == '<');
            bool default_declaration_header = default_value && c == '<' && stack[size - 1].default_declaration_header;
            bool query_argument_ancestor = is_query_argument_expression(stack, size);
            unsigned object_query_owner = ((push & TYPE_GROUP_ROLE_MASK) == OBJECT_PROPERTY_GROUP_END || ((push & TYPE_GROUP_ROLE_MASK) == ']' && (push & TYPE_GROUP_PARAMETER))) &&
                !(push & (TYPE_GROUP_FORMAL_BINDING | TYPE_EXPRESSION_GROUP)) && !default_value && !query_argument_ancestor &&
                ((frame == TYPE_OPERAND_GROUP_END && (stack[size - 1].context & TYPE_GROUP_PARAMETER) && stack[size - 1].return_owner == TYPE_RETURN_NONE) ||
                 ((frame == ']' || (frame == OBJECT_PROPERTY_GROUP_END && stack[size - 1].binding_type)) && stack[size - 1].object_query_owner == TYPE_OBJECT_QUERY_PARENTHESIZED)) ? TYPE_OBJECT_QUERY_PARENTHESIZED : 0;
            stack[size++] = (TypeGroupFrame){.context = push | (frame & TYPE_EXPRESSION_GROUP), .default_value = default_value, .exact_object = exact_object, .default_type = default_type, .default_declaration_header = default_declaration_header, .query_argument_ancestor = query_argument_ancestor, .object_query_owner = object_query_owner};
        }
    }
    if (stack != inline_stack) ts_free(stack);
    return result;
}

static bool grow_type_group_stack(TypeGroupFrame **stack, const TypeGroupFrame *inline_stack, unsigned *capacity) {
    unsigned next_capacity = *capacity * 2;
    TypeGroupFrame *grown;
    if (*stack == inline_stack) {
        grown = ts_malloc(next_capacity * sizeof(TypeGroupFrame));
        if (grown) memcpy(grown, inline_stack, *capacity * sizeof(TypeGroupFrame));
    } else {
        grown = ts_realloc(*stack, next_capacity * sizeof(TypeGroupFrame));
    }
    if (!grown) return false;
    *stack = grown;
    *capacity = next_capacity;
    return true;
}

// code-gauge-allow duplicateLines -- Annotated type delimiter cases mirror punctuation boundaries with return-type state.
static bool scan_annotated_type_colons(TSLexer *lexer, bool allow_expression, bool first, bool untyped_return, bool enclosing_conditional, bool *requires_conditional_parameter) {
    unsigned conditional_depth = 0;
    bool saw_extends = false, conditional_question_pending = false, infer_name = false, infer_constraint = false;
    bool query_operand = false, type_query_return = false, member_property = false, predicate_name = false, return_operand = first, abstract_constructor = false, predicate_start = first;
    bool nonreference_type = false, unsafe_conditional = false, query_call_operand = false, assertion_predicate = false;
    TypeReturnOwner return_owner = untyped_return ? TYPE_RETURN_FUNCTION : TYPE_RETURN_NONE;
    TypePredicateSubject predicate_subject = untyped_return && !first ? TYPE_PREDICATE_SUBJECT_NAME : TYPE_PREDICATE_SUBJECT_NONE;
    TypeGroupPrefix group_prefix = TYPE_GROUP_NO_PREFIX;
    bool trailing_group_line_break = false;
    while (!lexer_eof(lexer)) {
        bool line_break = false;
        if (!scan_default_trivia_with_line_break(lexer, true, false, &line_break)) return !untyped_return || (!return_operand && !member_property && conditional_depth == 0 && !conditional_question_pending);
        line_break |= trailing_group_line_break;
        trailing_group_line_break = false;
        int32_t c = lexer->lookahead;
        bool pending_contextual_predicate = untyped_return && (group_prefix & TYPE_GROUP_PREDICATE_PREFIX);
        bool constructor_header = nonreference_type && (group_prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && c == '=';
        if (untyped_return && ((query_operand && (!is_identifier_part(c) || is_ascii_digit(c))) ||
            (infer_name && starts_non_identifier_type_operand(c)))) unsafe_conditional = true;
        if (untyped_return && assertion_predicate && !is_identifier_part(c)) unsafe_conditional = true;
        if (untyped_return && (group_prefix & TYPE_GROUP_ASSERTION_SUBJECT) && (c == '<' || c == '(' || c == '[' || c == '.' || c == '{')) unsafe_conditional = true;
        if (nonreference_type) {
            if (untyped_return && (((group_prefix & TYPE_GROUP_PRIMARY_PREFIX) && c == '=') ||
                ((group_prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && c != '='))) unsafe_conditional = true;
            bool query_call = group_prefix & TYPE_GROUP_MEMBER_QUERY_PREFIX;
            group_prefix = TYPE_GROUP_NO_PREFIX;
            if (c == '<' || c == '(' || (c == '.' && !query_call)) unsafe_conditional = true;
            if (c != '[') nonreference_type = false;
        }
        if (lexer_eof(lexer) || c == ')' || c == ']' || c == '}' || c == ',' || c == ';' || c == '>') return !untyped_return || (!return_operand && !member_property && conditional_depth == 0 && !conditional_question_pending);
        if (is_identifier_part(c)) {
            char word[16] = {0};
            bool ascii_word = false;
            if (untyped_return && is_ascii_digit(c)) {
                if (!scan_type_numeric_operand(lexer)) return false;
                if (!query_operand && is_identifier_part(lexer->lookahead)) unsafe_conditional = true;
            } else ascii_word = scan_identifier(lexer, word, sizeof(word), false);
            if (untyped_return && line_break && conditional_depth == 0 && !conditional_question_pending && !return_operand && !member_property &&
                !(ascii_word && (WORD_EQ(word, "is") || WORD_EQ(word, "extends") ||
                                  (abstract_constructor && WORD_EQ(word, "new"))))) return true;
            if (pending_contextual_predicate && !(ascii_word && WORD_EQ(word, "extends"))) {
                if (return_owner == TYPE_RETURN_CONSTRUCTOR) unsafe_conditional = true;
                first = true;
                return_operand = true;
                predicate_subject = TYPE_PREDICATE_SUBJECT_NONE;
            }
            if (untyped_return && !member_property && ascii_word && (WORD_EQ(word, "new") || WORD_EQ(word, "import"))) {
                if (predicate_name || !scan_default_trivia(lexer, true, false)) return false;
                if (lexer->lookahead != '(' && !(WORD_EQ(word, "new") && lexer->lookahead == '<')) return false;
            }
            if (untyped_return && predicate_name && ascii_word && is_type_probe_word(word, TS_NON_ASSERTION_IDENTIFIER_KEYWORDS, sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS) / sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS[0]))) unsafe_conditional = true;
            if (untyped_return && assertion_predicate && !(ascii_word && WORD_EQ(word, "is"))) unsafe_conditional = true;
            assertion_predicate = untyped_return && predicate_name && ascii_word && is_type_probe_word(word, TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS, sizeof(TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS) / sizeof(TS_ASSERTION_PREDICATE_SUBJECT_KEYWORDS[0]));
            TypePredicateSubject previous_subject = predicate_subject;
            TypeGroupPrefix previous_prefix = group_prefix;
            bool predicate_word = ascii_word && WORD_EQ(word, "is") && !member_property && !query_operand && previous_subject != TYPE_PREDICATE_SUBJECT_NONE;
            bool unique_completion = ascii_word && WORD_EQ(word, "symbol") && (previous_prefix & TYPE_GROUP_UNIQUE_PREFIX) && previous_subject == TYPE_PREDICATE_SUBJECT_NAME && !member_property && !query_operand;
            bool assertion_unique_completion = unique_completion && (previous_prefix & TYPE_GROUP_ASSERTION_SUBJECT);
            bool assertion_subject = untyped_return && predicate_name;
            bool assertion_is = assertion_subject && ascii_word && WORD_EQ(word, "is");
            if (untyped_return) {
                if (predicate_word && previous_subject != TYPE_PREDICATE_SUBJECT_NAME) unsafe_conditional = true;
                if ((group_prefix & TYPE_GROUP_ASSERTION_SUBJECT) && !unique_completion && !(ascii_word && WORD_EQ(word, "is"))) unsafe_conditional = true;
                predicate_subject = predicate_word ? TYPE_PREDICATE_SUBJECT_NONE :
                    is_type_predicate_name_word(c, word, ascii_word) && !member_property && !query_operand &&
                    (previous_subject == TYPE_PREDICATE_SUBJECT_NONE || assertion_subject || unique_completion) ? TYPE_PREDICATE_SUBJECT_NAME : TYPE_PREDICATE_SUBJECT_COMPOSED;
            }
            if (untyped_return) group_prefix = update_type_group_prefix(group_prefix, ascii_word ? word : EMPTY_WORD, first && !query_operand && !member_property && !predicate_name, &unsafe_conditional);
            if (assertion_subject && !assertion_is) group_prefix = TYPE_GROUP_ASSERTION_SUBJECT | (ascii_word && WORD_EQ(word, "unique") ? TYPE_GROUP_UNIQUE_PREFIX : 0);
            if (assertion_unique_completion) { group_prefix = TYPE_GROUP_ASSERTION_SUBJECT; assertion_predicate = true; }
            if (untyped_return && first && !query_operand && !member_property) {
                query_call_operand = ascii_word && (WORD_EQ(word, "typeof") || WORD_EQ(word, "import"));
            }
            nonreference_type = untyped_return && !query_operand && !assertion_subject && !assertion_unique_completion &&
                (is_ascii_digit(c) || (!member_property && (infer_name || (ascii_word && is_nonreference_type_word(word)))));
            abstract_constructor = return_operand && !member_property && ascii_word && WORD_EQ(word, "abstract");
            bool contextual_predicate = return_operand && previous_subject == TYPE_PREDICATE_SUBJECT_NAME &&
                (infer_name || (previous_prefix & (TYPE_GROUP_PRIMARY_PREFIX | TYPE_GROUP_READONLY_PREFIX))) &&
                !member_property && ascii_word && WORD_EQ(word, "is");
            bool predicate_operator = (!return_operand || assertion_is) && !member_property && ascii_word && WORD_EQ(word, "is");
            if (untyped_return && return_owner == TYPE_RETURN_CONSTRUCTOR && (predicate_operator || assertion_subject)) unsafe_conditional = true;
            if (contextual_predicate) {
                group_prefix = TYPE_GROUP_PREDICATE_PREFIX;
                predicate_subject = TYPE_PREDICATE_SUBJECT_NAME;
            }
            bool extends_operand = ascii_word && WORD_EQ(word, "extends") &&
                (!untyped_return || (!return_operand && !member_property));
            bool asserts_prefix = !member_property && (predicate_start || !return_operand) && ascii_word && WORD_EQ(word, "asserts");
            bool type_prefix = first || !return_operand;
            bool infer_extends = infer_constraint;
            infer_constraint = infer_name;
            infer_name = untyped_return && !member_property && type_prefix && ascii_word && WORD_EQ(word, "infer");
            return_operand = !member_property && ascii_word &&
                (asserts_prefix || predicate_operator || extends_operand || (type_prefix && (WORD_EQ(word, "infer") ||
                 WORD_EQ(word, "typeof") || WORD_EQ(word, "keyof") || WORD_EQ(word, "readonly") ||
                 WORD_EQ(word, "new") || WORD_EQ(word, "import"))));
            if (assertion_is) return_operand = false;
            predicate_name = untyped_return && asserts_prefix;
            predicate_start = false;
            member_property = false;
            if (query_operand) {
                if (untyped_return && ascii_word && WORD_EQ(word, "this")) {
                    nonreference_type = true;
                    group_prefix = TYPE_GROUP_MEMBER_QUERY_PREFIX;
                }
                if (ascii_word && WORD_EQ(word, "typeof")) return false;
                query_operand = false;
            } else if (!allow_expression && first && ascii_word) {
                if (WORD_EQ(word, "unique")) {
                    if (!scan_default_trivia(lexer, true, false) || !scan_identifier(lexer, word, sizeof(word), false) || !WORD_EQ(word, "symbol")) return false;
                    nonreference_type = untyped_return;
                } else if (WORD_EQ(word, "typeof") || WORD_EQ(word, "keyof") || WORD_EQ(word, "readonly") || WORD_EQ(word, "infer")) {
                    type_query_return |= WORD_EQ(word, "typeof");
                    if (!scan_default_trivia(lexer, true, false) || lexer_eof(lexer)) return false;
                    switch (lexer->lookahead) {
                        case '\\':
                            if (!scan_type_identifier_operand(lexer)) return false;
                            query_operand = false;
                            first = false;
                            return_operand = false;
                            group_prefix = TYPE_GROUP_NO_PREFIX;
                            nonreference_type = infer_name;
                            infer_constraint = infer_name;
                            infer_name = false;
                            continue;
                        case '-':
                        case '+':
                            if (WORD_EQ(word, "typeof") || WORD_EQ(word, "infer")) return false;
                            advance(lexer);
                            if (!scan_default_trivia(lexer, true, false)) return false;
                            if (lexer->lookahead == '.') advance(lexer);
                            if (!is_ascii_digit(lexer->lookahead)) return false;
                            break;
                        case '.':
                            if (WORD_EQ(word, "typeof") || WORD_EQ(word, "infer")) return false;
                            advance(lexer);
                            if (!is_ascii_digit(lexer->lookahead)) return false;
                            break;
                        case '%':
                        case '^':
                        case '!':
                        case '~':
                        case '@':
                        case '#':
                        case ')':
                        case ']':
                        case '}':
                        case ',':
                        case ';':
                        case ':':
                        case '=':
                        case '>':
                        case '|':
                        case '&':
                        case '?':
                            return false;
                        default:
                            break;
                    }
                    query_operand = WORD_EQ(word, "typeof");
                    first = !query_operand && !WORD_EQ(word, "infer");
                    continue;
                }
            }
            if (extends_operand) {
                saw_extends = true;
                if (untyped_return && !infer_extends) conditional_question_pending = true;
            }
            first = !allow_expression && ((untyped_return && predicate_operator) || extends_operand || (first && ascii_word && (WORD_EQ(word, "new") || WORD_EQ(word, "abstract"))));
            continue;
        }
        if (pending_contextual_predicate && (c == '\\' || c == '\'' || c == '"' || c == '`' || c == '+' || c == '-' || c == '{')) {
            if (return_owner == TYPE_RETURN_CONSTRUCTOR) unsafe_conditional = true;
            first = true;
            return_operand = true;
            predicate_subject = TYPE_PREDICATE_SUBJECT_NONE;
        }
        bool generic_parameters = !allow_expression && first && c == '<';
        bool parenthesized_type = c == '(' && first;
        bool pending_operand = return_operand || member_property;
        if (untyped_return && (c == ':' || (c == '?' && saw_extends)) && pending_operand) return false;
        if (untyped_return && is_type_probe_punctuation(c)) {
            if (line_break && !pending_operand && !conditional_depth && !conditional_question_pending &&
                (c == '+' || c == '-' || c == '!' || c == '~' || c == '#' || c == '@')) return true;
            if ((c != '+' && c != '-') || !return_operand) return false;
            advance(lexer);
            if (!scan_default_trivia(lexer, true, false)) return false;
            if (lexer->lookahead == '.') advance(lexer);
            if (!is_ascii_digit(lexer->lookahead)) return false;
            continue;
        }
        if (untyped_return && !is_whitespace(c)) predicate_subject = (c == ',' || c == ':' || c == ';') ? TYPE_PREDICATE_SUBJECT_NONE : TYPE_PREDICATE_SUBJECT_COMPOSED;
        advance(lexer);
        if (untyped_return && c == '?') {
            if (enclosing_conditional && !saw_extends && (type_query_return || unsafe_conditional) && lexer->lookahead == '.') return false;
            if (enclosing_conditional && !saw_extends && lexer->lookahead == '.' && requires_conditional_parameter) *requires_conditional_parameter = true;
            if (!scan_type_question_tail(lexer, saw_extends || enclosing_conditional)) return false;
            if (!saw_extends) return !pending_operand;
        }
        if ((c == '<' || c == '-') && scan_type_html_comment_tail(lexer, c)) return false;
        member_property = c == '.';
        predicate_name = false;
        infer_name = false;
        infer_constraint = false;
        first = false;
        return_operand = false;
        abstract_constructor = false;
        predicate_start = false;
        if (c == ':') {
            if (conditional_depth == 0) return false;
            conditional_depth--;
            first = !allow_expression;
            return_operand = first;
        } else if (c == '?' && (saw_extends || allow_expression)) {
            conditional_question_pending = false;
            if (allow_expression && lexer->lookahead == '?') advance(lexer);
            else if (allow_expression && lexer->lookahead == '.') {
                advance(lexer);
                if (is_ascii_digit(lexer->lookahead)) conditional_depth++;
            } else conditional_depth++;
            first = !allow_expression;
            return_operand = first;
        } else if (!allow_expression && (c == '|' || c == '&')) {
            type_query_return = false;
            first = true;
            return_operand = true;
        } else if (c == '=') {
            if (lexer->lookahead != '>') return !untyped_return || (!pending_operand && conditional_depth == 0 && !conditional_question_pending);
            advance(lexer);
            return_owner = constructor_header ? TYPE_RETURN_CONSTRUCTOR : TYPE_RETURN_FUNCTION;
            predicate_subject = TYPE_PREDICATE_SUBJECT_NONE;
            first = !allow_expression;
            return_operand = first;
            predicate_start = first;
        } else if (c == '<' || c == '(' || c == '[' || c == '{') {
            int32_t close = c == '<' ? '>' : c == '(' ? ')' : c == '[' ? ']' : '}';
            if (untyped_return && c == '(' && (group_prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX)) close |= TYPE_GROUP_FORMAL_BINDING;
            if (untyped_return && c == '(' && !parenthesized_type && query_call_operand) close |= TYPE_QUERY_ARGUMENT_GROUP;
            unsigned completion = 0;
            if (!scan_type_group(lexer, generic_parameters ? TYPE_PARAMETER_GROUP_END : close, !allow_expression, true, &completion, untyped_return, &unsafe_conditional)) return allow_expression;
            trailing_group_line_break = completion & TYPE_GROUP_TRAILING_LINE_BREAK;
            bool pending_return = completion & TYPE_GROUP_RETURN_OPERAND;
            if (completion & (TYPE_GROUP_RETURN_OPERAND | TYPE_GROUP_RETURN_IDENTIFIER)) return_owner = (group_prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) ? TYPE_RETURN_CONSTRUCTOR : TYPE_RETURN_FUNCTION;
            predicate_subject = completion & TYPE_GROUP_RETURN_IDENTIFIER ? TYPE_PREDICATE_SUBJECT_NAME : pending_return ? TYPE_PREDICATE_SUBJECT_NONE : TYPE_PREDICATE_SUBJECT_COMPOSED;
            if (untyped_return && query_operand) unsafe_conditional = true;
            if (untyped_return && (((group_prefix & TYPE_GROUP_PRIMARY_PREFIX) && pending_return) ||
                ((group_prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) && !pending_return && !parenthesized_type) ||
                ((group_prefix & TYPE_GROUP_ABSTRACT_PREFIX) && (c == '(' || generic_parameters)))) unsafe_conditional = true;
            if (!parenthesized_type || pending_return) group_prefix = TYPE_GROUP_NO_PREFIX;
            if (!pending_return && !generic_parameters && !(close & TYPE_QUERY_ARGUMENT_GROUP) &&
                (parenthesized_type || c == '{' || c == '<' || c == '[')) nonreference_type = true;
            if (untyped_return && (close & TYPE_QUERY_ARGUMENT_GROUP)) {
                group_prefix = TYPE_GROUP_MEMBER_QUERY_PREFIX;
                nonreference_type = true;
            }
            if (c == '(' && !parenthesized_type && !pending_return && !pending_operand && !type_query_return) unsafe_conditional = true;
            if (c == '<' || c == '[') type_query_return = false;
            first = generic_parameters || (!allow_expression && c == '(');
            return_operand = generic_parameters || pending_return;
            predicate_start = pending_return;
        } else if (c == '\'' || c == '"' || c == '`') {
            while (!lexer_eof(lexer) && lexer->lookahead != c) {
                int32_t part = lexer->lookahead;
                advance(lexer);
                if (part == '\\' && !lexer_eof(lexer)) advance(lexer);
                else if (c == '`' && part == '$' && lexer->lookahead == '{') {
                    advance(lexer);
                    if (!scan_type_group(lexer, allow_expression ? '}' : TYPE_SUBSTITUTION_GROUP_END, !allow_expression, true, NULL, untyped_return, &unsafe_conditional)) return allow_expression;
                }
            }
            if (lexer_eof(lexer)) {
                if (untyped_return) return false;
            } else advance(lexer);
            if (untyped_return && (group_prefix & (TYPE_GROUP_CONSTRUCTOR_PREFIX | TYPE_GROUP_ABSTRACT_PREFIX))) unsafe_conditional = true;
            group_prefix = TYPE_GROUP_NO_PREFIX;
            nonreference_type = untyped_return;
        }
    }
    return !untyped_return || (!return_operand && !member_property && conditional_depth == 0 && !conditional_question_pending);
}

static TypeGroupPrefix update_type_group_prefix(TypeGroupPrefix prefix, const char *word, bool first, bool *unsafe_conditional) {
    if (!first) return TYPE_GROUP_NO_PREFIX;
    bool constructor = WORD_EQ(word, "new");
    if (unsafe_conditional && ((prefix & TYPE_GROUP_CONSTRUCTOR_PREFIX) || ((prefix & TYPE_GROUP_PRIMARY_PREFIX) && constructor))) *unsafe_conditional = true;
    if (WORD_EQ(word, "asserts")) return TYPE_GROUP_ASSERTS_PREFIX;
    if (WORD_EQ(word, "unique")) return TYPE_GROUP_UNIQUE_PREFIX;
    if (WORD_EQ(word, "keyof")) return TYPE_GROUP_PRIMARY_PREFIX;
    if (constructor) return TYPE_GROUP_CONSTRUCTOR_PREFIX | (prefix & TYPE_GROUP_PRIMARY_PREFIX);
    bool type_only = prefix & (TYPE_GROUP_PRIMARY_PREFIX | TYPE_GROUP_TYPE_PREFIX);
    bool repeated_readonly = prefix & (TYPE_GROUP_PRIMARY_PREFIX | TYPE_GROUP_TYPE_PREFIX | TYPE_GROUP_READONLY_PREFIX);
    if (WORD_EQ(word, "readonly")) return repeated_readonly ? TYPE_GROUP_TYPE_PREFIX : TYPE_GROUP_READONLY_PREFIX;
    if (WORD_EQ(word, "typeof") && type_only) return TYPE_GROUP_TYPE_PREFIX;
    if (WORD_EQ(word, "abstract")) return TYPE_GROUP_ABSTRACT_PREFIX | (prefix & TYPE_GROUP_PRIMARY_PREFIX);
    return TYPE_GROUP_NO_PREFIX;
}

static bool is_query_argument_expression(const TypeGroupFrame *stack, unsigned size) {
    if (!size) return false;
    const TypeGroupFrame *group = &stack[size - 1];
    int32_t context = group->context;
    if (context & TYPE_QUERY_ARGUMENT_GROUP) return true;
    int32_t role = context & TYPE_GROUP_ROLE_MASK;
    if ((context & TYPE_EXPRESSION_TYPE) || role == '>' || role == TYPE_PARAMETER_GROUP_END || role == METHOD_TYPE_PARAMETER_GROUP_END ||
        ((role == FUNCTION_PARAMETER_GROUP_END || role == METHOD_PARAMETER_GROUP_END) && !group->default_value)) return false;
    return group->query_argument_ancestor;
}

static bool is_type_predicate_name_word(int32_t first, const char *word, bool ascii_word) {
    return !is_ascii_digit(first) && (!ascii_word || !is_type_probe_word(word, TS_NON_ASSERTION_IDENTIFIER_KEYWORDS, sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS) / sizeof(TS_NON_ASSERTION_IDENTIFIER_KEYWORDS[0])));
}

static bool is_nonreference_type_word(const char *word) {
    static const TSKeyword words[] = {
        "any", "bigint", "boolean", "false", "never", "null", "number", "object",
        "string", "symbol", "this", "true", "undefined", "unknown", "void",
    };
    return WORD_IN_SORTED_LIST(word, words);
}

static bool is_type_probe_punctuation(int32_t c) {
    return c == '%' || c == '^' || c == '!' || c == '~' || c == '@' || c == '#' || c == '*' || c == '+' || c == '-';
}

static bool is_radix_digit(int32_t c, int32_t radix);
static void skip_decimal_digits(TSLexer *lexer);

static bool scan_type_numeric_operand(TSLexer *lexer) {
    int32_t first = lexer->lookahead;
    advance(lexer);
    int32_t radix = lexer->lookahead | 0x20;
    if (first == '0' && (radix == 'x' || radix == 'b' || radix == 'o')) {
        advance(lexer);
        if (!is_radix_digit(lexer->lookahead, radix)) return false;
        while (is_identifier_part(lexer->lookahead)) advance(lexer);
        return true;
    }
    skip_decimal_digits(lexer);
    if (lexer->lookahead == '.') {
        advance(lexer);
        skip_decimal_digits(lexer);
    }
    if ((lexer->lookahead | 0x20) == 'e') {
        advance(lexer);
        if (lexer->lookahead == '+' || lexer->lookahead == '-') advance(lexer);
        if (!is_ascii_digit(lexer->lookahead)) return false;
        skip_decimal_digits(lexer);
    }
    if (lexer->lookahead == 'n') advance(lexer);
    return true;
}

static bool is_radix_digit(int32_t c, int32_t radix) {
    if (radix == 'x') return hex_digit_value(c) >= 0;
    return c >= '0' && c <= (radix == 'b' ? '1' : '7');
}

static void skip_decimal_digits(TSLexer *lexer) {
    while (is_ascii_digit(lexer->lookahead) || lexer->lookahead == '_') advance(lexer);
}

static bool scan_type_question_tail(TSLexer *lexer, bool conditional) {
    if (lexer->lookahead != '.') return true;
    advance(lexer);
    return conditional && is_ascii_digit(lexer->lookahead);
}

static bool starts_non_identifier_type_operand(int32_t c) {
    return c == '(' || c == '[' || c == '{' || c == '<' || c == '\'' || c == '"' || c == '`' ||
           c == '+' || c == '-' || is_ascii_digit(c);
}

static bool scan_type_identifier_operand(TSLexer *lexer) {
    int32_t character = scan_identifier_character(lexer);
    if (!is_identifier_part(character) || character == '\\' || is_ascii_digit(character)) return false;
    while (is_identifier_part(lexer->lookahead)) {
        character = scan_identifier_character(lexer);
        if (!is_identifier_part(character) || character == '\\') return false;
    }
    return true;
}

static bool scan_type_html_comment_tail(TSLexer *lexer, int32_t opening) {
    const char *tail = opening == '<' ? "!--" : "->";
    for (; *tail; tail++) {
        if (lexer->lookahead != *tail) return false;
        advance(lexer);
    }
    return true;
}

static bool scan_arrow_predefined_return_start(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    lexer->mark_end(lexer);
    if (lexer->lookahead != '(') return false;
    advance(lexer);
    if (!scan_default_trivia(lexer, true, true)) return false;
    char word[16] = {0};
    if (!scan_identifier(lexer, word, sizeof(word), false) ||
        (!WORD_EQ(word, "unknown") && !WORD_EQ(word, "never") && !WORD_EQ(word, "unique"))) return false;
    if (!scan_default_trivia(lexer, true, true) || lexer->lookahead != ')') return false;
    advance(lexer);
    if (!scan_default_trivia(lexer, true, false) || lexer->lookahead != '=') return false;
    advance(lexer);
    if (lexer->lookahead != '>') return false;
    lexer->result_symbol = ARROW_PREDEFINED_RETURN_START;
    return true;
}

static bool starts_keyword_heritage_generic(TSLexer *lexer) {
    if (!scan_default_trivia(lexer, true, false)) return false;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char word[16] = {0};
    if (!scan_identifier(lexer, word, sizeof(word), false)) return false;
    if (!((is_nonreference_type_word(word) && !WORD_EQ(word, "void")) ||
          WORD_EQ(word, "import") || WORD_EQ(word, "keyof") ||
          WORD_EQ(word, "readonly") || WORD_EQ(word, "unique") || WORD_EQ(word, "infer"))) return false;
    return scan_default_trivia(lexer, true, false) && lexer->lookahead == '<';
}

static bool scan_infix_word(TSLexer *lexer, bool skip_characters) {
    char word[16] = {0};
    return scan_identifier(lexer, word, sizeof(word), skip_characters) &&
        (WORD_EQ(word, "in") || WORD_EQ(word, "instanceof"));
}


static bool await_is_identifier(const Scanner *scanner) {
    return scanner->functions.depth ? !function_context_async(&scanner->functions) : JAVASCRIPT_SCRIPT_GOAL;
}

static bool scan_async_start(TSLexer *lexer, char *keyword, unsigned capacity, const bool *valid_symbols) {
    bool constructor = valid_symbols[CONSTRUCTOR_ASYNC_FUNCTION_START];
    if (!constructor) lexer->mark_end(lexer);
    lexer->result_symbol = constructor ? CONSTRUCTOR_ASYNC_FUNCTION_START : ASYNC_KEYWORD;
    return scan_default_trivia(lexer, false, false) &&
        (constructor ? scan_identifier(lexer, keyword, capacity, false) && WORD_EQ(keyword, "function")
                     : valid_symbols[ASYNC_KEYWORD]);
}

static bool scan_contextual_keyword(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    if ((valid_symbols[DECLARATION_FUNCTION_KEYWORD] || valid_symbols[DECLARATION_CLASS_KEYWORD]) &&
        !valid_symbols[ERROR_RECOVERY] &&
        !(valid_symbols[TEMPLATE_CHARS] && valid_symbols[AUTOMATIC_SEMICOLON]) &&
        (lexer->lookahead == 'f' || lexer->lookahead == 'c')) {
        return scan_declaration_keyword(lexer, valid_symbols);
    }
    if ((valid_symbols[AWAIT_KEYWORD] || valid_symbols[AWAIT_IDENTIFIER] || valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER] || valid_symbols[CONSTRUCTOR_ASYNC_FUNCTION_START] || valid_symbols[ASYNC_KEYWORD]) && lexer->lookahead == 'a') {
        return scan_await_or_async(scanner, lexer, valid_symbols);
    }
    if ((valid_symbols[YIELD_KEYWORD] || valid_symbols[YIELD_IDENTIFIER] || valid_symbols[CLASS_EXTENDS_YIELD_IDENTIFIER]) && lexer->lookahead == 'y') {
        return scan_yield(scanner, lexer, valid_symbols, false);
    }
    if (valid_symbols[LET] && !valid_symbols[SINGLE_STATEMENT_CONTEXT] && lexer->lookahead == 'l') {
        lexer->result_symbol = LET;
        return scan_let(lexer);
    }
    return false;
}

static bool scan_declaration_keyword(TSLexer *lexer, const bool *valid_symbols) {
    char word[16] = {0};
    if (!scan_identifier(lexer, word, sizeof(word), false)) return false;
    if (WORD_EQ(word, "function")) lexer->result_symbol = DECLARATION_FUNCTION_KEYWORD;
    else if (WORD_EQ(word, "class")) lexer->result_symbol = DECLARATION_CLASS_KEYWORD;
    else return false;
    lexer->mark_end(lexer);
    return valid_symbols[lexer->result_symbol];
}

// code-gauge-allow functionNcss -- Single-switch lookahead dispatch for arrow expression continuations.
static bool scan_arrow_context_end(TSLexer *lexer, bool *can_scan_ternary, bool after_type_assertion, bool *statement_end, bool *scanned_content) {
    lexer->mark_end(lexer);
    bool saw_newline = false;
    *scanned_content = false;
    if (!scan_expression_trivia(lexer, &saw_newline, scanned_content)) return false;
    *can_scan_ternary = !*scanned_content && lexer->lookahead == '?';
    switch (lexer->lookahead) {
        case '(': case '[': case '`':
            *statement_end = saw_newline && after_type_assertion;
            return *statement_end;
        case '?': case '=': case '*': case '%':
        case '<': case '>': case '^': case '|': case '&': return false;
        case '!': *scanned_content = true; advance(lexer); return saw_newline && lexer->lookahead != '=';
        case '.': *scanned_content = true; advance(lexer); return saw_newline && is_ascii_digit(lexer->lookahead);
        case '+': case '-': {
            *scanned_content = true;
            int32_t sign = lexer->lookahead;
            advance(lexer);
            return saw_newline && lexer->lookahead == sign;
        }
        case 'i':
            *scanned_content = true;
            return !scan_infix_word(lexer, false);
        case ';': case ',': case ':': case ')': case ']': case '}': return true;
        default: return lexer_eof(lexer) || saw_newline;
    }
}

static bool scan_expression_trivia(TSLexer *lexer, bool *saw_newline, bool *scanned_comment) {
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            *saw_newline |= is_line_terminator(lexer->lookahead);
            skip(lexer);
        }
        if (lexer->lookahead != '/') {
            break;
        }
        if (scanned_comment) *scanned_comment = true;
        skip(lexer);
        if (lexer->lookahead == '/') {
            while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) {
                skip(lexer);
            }
        } else if (lexer->lookahead == '*') {
            skip(lexer);
            scan_block_comment(lexer, saw_newline, true, true);
        } else {
            return false;
        }
    }
    return true;
}

static bool scan_function_start(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    bool generator = valid_symbols[GENERATOR_FUNCTION_START] || valid_symbols[ASYNC_GENERATOR_FUNCTION_START];
    bool signature = valid_symbols[FUNCTION_SIGNATURE_START] || valid_symbols[ASYNC_FUNCTION_SIGNATURE_START];
    bool body = valid_symbols[SYNC_FUNCTION_START] || valid_symbols[ASYNC_FUNCTION_START];
    bool opener = lexer->lookahead == '(' || lexer->lookahead == '<' || (generator && lexer->lookahead == '{');
    if (!body && (!(opener && (generator || signature)) || valid_symbols[CALL_ARGUMENTS_CONTEXT])) return false;
    bool async = valid_symbols[ASYNC_FUNCTION_START] || valid_symbols[ASYNC_GENERATOR_FUNCTION_START] || valid_symbols[ASYNC_FUNCTION_SIGNATURE_START];
    if (!function_context_enter(&scanner->functions, async, generator)) return false;
    lexer->mark_end(lexer);
    static const TSSymbol symbols[][2] = {
        {SYNC_FUNCTION_START, ASYNC_FUNCTION_START},
        {FUNCTION_SIGNATURE_START, ASYNC_FUNCTION_SIGNATURE_START},
        {GENERATOR_FUNCTION_START, ASYNC_GENERATOR_FUNCTION_START},
    };
    lexer->result_symbol = symbols[generator ? 2 : signature ? 1 : 0][async];
    return true;
}

static bool finish_function_context(Scanner *scanner, TSLexer *lexer, TSSymbol symbol);

static bool scan_method_signature_end(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    bool saw_newline = false;
    if (!scan_expression_trivia(lexer, &saw_newline, NULL)) return false;
    if (lexer->lookahead == ';' || lexer->lookahead == ',' || lexer->lookahead == '}' || lexer_eof(lexer)) {
        return finish_function_context(scanner, lexer, METHOD_SIGNATURE_END);
    }
    if (lexer->lookahead == '|') {
        advance(lexer);
        return lexer->lookahead == '}' && finish_function_context(scanner, lexer, METHOD_SIGNATURE_END);
    }
    if (!saw_newline) return false;
    if (lexer->lookahead == ':' || lexer->lookahead == '{') return false;
    bool annotated = valid_symbols[ANNOTATED_SIGNATURE_CONTEXT];
    if (annotated) {
        switch (lexer->lookahead) {
            case '&': case '?': case '=': return false;
            case '.':
                advance(lexer);
                return is_ascii_digit(lexer->lookahead) && finish_function_context(scanner, lexer, METHOD_SIGNATURE_END);
        }
    }
    return finish_function_context(scanner, lexer, METHOD_SIGNATURE_END);
}

static bool scan_function_context(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    if (scan_function_start(scanner, lexer, valid_symbols)) return true;
    if (valid_symbols[FUNCTION_CONTEXT_END]) {
        lexer->mark_end(lexer);
        if (scanner->automatic_semicolon_pending && valid_symbols[ARROW_FUNCTION_BLOCK_CONTINUATION]) {
            bool saw_newline = false;
            scan_expression_trivia(lexer, &saw_newline, NULL);
            if (lexer->lookahead == ':' || lexer->lookahead == '}' || lexer->lookahead == ')' || lexer->lookahead == ']') {
                scanner->automatic_semicolon_pending = false;
                lexer->result_symbol = ARROW_FUNCTION_BLOCK_CONTINUATION;
                return true;
            }
        }
        if (valid_symbols[ARROW_FUNCTION_BLOCK_END]) {
            bool scanned_content = false;
            bool before_line_break = false;
            if (scan_automatic_semicolon(lexer, valid_symbols, !valid_symbols[LOGICAL_OR], true, LINE_BREAK_BY_NEXT_TOKEN, &scanned_content, &before_line_break, false)) {
                scanner->automatic_semicolon_pending = true;
                lexer->result_symbol = ARROW_FUNCTION_BLOCK_END;
                return true;
            }
        }
        return finish_function_context(scanner, lexer, FUNCTION_CONTEXT_END);
    }
    return false;
}

static bool finish_function_context(Scanner *scanner, TSLexer *lexer, TSSymbol symbol) {
    function_context_leave(&scanner->functions);
    lexer->result_symbol = symbol;
    return true;
}

static bool scan_function_signature_end(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    bool saw_newline = false;
    if (!scan_expression_trivia(lexer, &saw_newline, NULL)) {
        return finish_function_context(scanner, lexer, FUNCTION_SIGNATURE_END);
    }
    if (lexer->lookahead == ':' || lexer->lookahead == '{') return false;
    bool annotated = valid_symbols[ANNOTATED_SIGNATURE_CONTEXT];
    if (annotated && !valid_symbols[BARE_ASSERTION_CONTEXT]) {
        switch (lexer->lookahead) {
            case '&': case '|': case '?': case '=': return false;
            case '[': case '<': return saw_newline && finish_function_context(scanner, lexer, FUNCTION_SIGNATURE_END);
            case '.':
                advance(lexer);
                return saw_newline && is_ascii_digit(lexer->lookahead) && finish_function_context(scanner, lexer, FUNCTION_SIGNATURE_END);
        }
    }
    if (is_identifier_part(lexer->lookahead)) {
        if (!saw_newline) return false;
    }
    return finish_function_context(scanner, lexer, FUNCTION_SIGNATURE_END);
}

static bool const_assertion_type_can_end(TSLexer *lexer, bool line_break);
static bool const_assertion_name_can_end(TSLexer *lexer, bool line_break);
static bool const_assertion_consequence_can_start(TSLexer *lexer);
static bool assertion_type_word_allowed(AssertionIdentifier kind, const char *word, bool escaped, bool parameter_start);
static bool assertion_type_word_can_start(TSLexer *lexer, AssertionIdentifier kind, const char *word, bool escaped,
                                          bool parameter_start);
static bool type_argument_can_start(TSLexer *lexer);
static bool scan_assertion_type_start(TSLexer *lexer, const bool *valid_symbols);
static bool scan_assertion_type_end(TSLexer *lexer, const bool *valid_symbols, bool trivia, bool line_break);
static bool scan_assertion_query_name_boundary(TSLexer *lexer, bool root);
static bool as_infer_constraint_can_end(TSLexer *lexer, bool line_break);
static bool as_query_name_can_end(TSLexer *lexer, bool line_break, bool allow_shift);
static bool as_parenthesized_type_can_end(TSLexer *lexer, bool line_break);
static bool scan_assertion_binding_identifier_start(TSLexer *lexer, const bool *valid_symbols);

static bool scan_non_nullable_type_suffix(TSLexer *lexer) {
    advance(lexer);
    return lexer->lookahead != '=';
}

static bool scan_assertion_formal_parameter_boundary(TSLexer *lexer, const bool *valid_symbols) {
    if (!valid_symbols[AS_PARENTHESIZED_TYPE_BOUNDARY]) {
        lexer->result_symbol = AS_FORMAL_PARAMETER_BOUNDARY;
        return true;
    }
    TSLexerCheckpoint end;
    lexer->get_mark_end_checkpoint(lexer, &end);
    advance(lexer);
    bool arrow = false;
    if (scan_default_trivia(lexer, true, false) && lexer->lookahead == '=') {
        advance(lexer);
        arrow = lexer->lookahead == '>';
    }
    lexer->mark_end_at(lexer, &end);
    lexer->result_symbol = arrow ? AS_FORMAL_PARAMETER_BOUNDARY : AS_PARENTHESIZED_TYPE_BOUNDARY;
    return valid_symbols[lexer->result_symbol];
}

static bool scan_assertion_type_boundary(TSLexer *lexer, const bool *valid_symbols, bool line_break) {
    static const struct { int32_t delimiter; TSSymbol symbol; } boundaries[] = {
        {')', AS_PARENTHESIZED_TYPE_BOUNDARY},
        {']', AS_LOOKUP_TYPE_BOUNDARY},
        {'?', AS_CONSTRAINT_TYPE_BOUNDARY},
        {':', AS_CONSEQUENCE_TYPE_BOUNDARY},
    };
    bool forbidden_suffix = line_break && (lexer->lookahead == '[' || lexer->lookahead == '!');
    for (unsigned i = 0; i < sizeof(boundaries) / sizeof(boundaries[0]); i++) {
        if (valid_symbols[boundaries[i].symbol] && (forbidden_suffix || lexer->lookahead == boundaries[i].delimiter)) {
            lexer->result_symbol = boundaries[i].symbol;
            return true;
        }
    }
    return false;
}

// code-gauge-allow functionCognitiveComplexity -- Disambiguates const assertion suffixes across valid symbol combinations.
// code-gauge-allow functionNcss -- Keeps const assertion suffix dispatch together in one place.
static bool scan_const_assertion_context(TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    bool line_break = false;
    bool comment = false;
    bool trivia = scan_expression_trivia(lexer, &line_break, &comment);
    if (valid_symbols[JSDOC_UNKNOWN_TYPE_END] && trivia) {
        lexer->result_symbol = JSDOC_UNKNOWN_TYPE_END;
        switch (lexer->lookahead) {
            case ',': case '}': case ')': case '>': case '=': return true;
            case '|':
                advance(lexer);
                return lexer->lookahead != '|' && lexer->lookahead != '=';
            default: break;
        }
    }
    if (valid_symbols[ASSERTION_BINDING_IDENTIFIER_START]) {
        return trivia && !comment && scan_assertion_binding_identifier_start(lexer, valid_symbols);
    }
    if (valid_symbols[AS_CONDITIONAL_LINE_BREAK] && trivia && line_break && lexer->lookahead == '?') {
        lexer->result_symbol = AS_CONDITIONAL_LINE_BREAK;
        return true;
    }
    if (valid_symbols[AS_QUERY_TYPE_ARGUMENTS_START] && trivia && !line_break && lexer->lookahead == '<') {
        advance(lexer);
        bool query_end = lexer->lookahead == '=' || lexer->lookahead == '<';
        lexer->result_symbol = query_end ? AS_QUERY_NAME_END : AS_QUERY_TYPE_ARGUMENTS_START;
        return !query_end || valid_symbols[AS_QUERY_NAME_END];
    }
    if (valid_symbols[CONST_ASSERTION_CONSEQUENCE_START] || valid_symbols[TYPE_ARGUMENT_START] ||
        valid_symbols[TYPE_ARGUMENT_CONTINUATION_START] || valid_symbols[AS_LOOKUP_INDEX_START] || valid_symbols[AS_UNIQUE_OPERAND_START] || valid_symbols[AS_QUERY_ROOT_START] || valid_symbols[AS_COMPOUND_TYPE_OPERAND_START] || valid_symbols[AS_INTERSECTION_TYPE_OPERAND_START] || valid_symbols[NULLABLE_TYPE_START]) {
        return trivia && scan_assertion_type_start(lexer, valid_symbols);
    }
    if (valid_symbols[NON_POSTFIX_TYPE_SUFFIX_END] && trivia && !line_break && lexer->lookahead == '[') {
        lexer->result_symbol = NON_POSTFIX_TYPE_SUFFIX_END;
        return true;
    }
    if (valid_symbols[CONST_ASSERTION_TYPE_SUFFIX] && trivia && !line_break && lexer->lookahead == '[') {
        lexer->result_symbol = CONST_ASSERTION_TYPE_SUFFIX;
        return true;
    }
    if (valid_symbols[CONST_ASSERTION_NON_NULLABLE_SUFFIX] && trivia && !line_break && lexer->lookahead == '!' &&
        scan_non_nullable_type_suffix(lexer)) {
        lexer->result_symbol = CONST_ASSERTION_NON_NULLABLE_SUFFIX;
        return true;
    }
    if (trivia && lexer->lookahead == '[' && valid_symbols[AS_PARAMETER_ARRAY_START]) {
        lexer->result_symbol = AS_PARAMETER_ARRAY_START;
        return true;
    }
    if (trivia && lexer->lookahead == ')' && valid_symbols[AS_FORMAL_PARAMETER_BOUNDARY]) return scan_assertion_formal_parameter_boundary(lexer, valid_symbols);
    if (trivia && scan_assertion_type_boundary(lexer, valid_symbols, line_break)) return true;
    return scan_assertion_type_end(lexer, valid_symbols, trivia, line_break);
}

static bool const_assertion_consequence_can_start(TSLexer *lexer);

static bool type_argument_can_start(TSLexer *lexer) {
    switch (lexer->lookahead) {
        case 0: case '>': case ',': case ')': case ']': case '}': case ';': return false;
        default: return const_assertion_consequence_can_start(lexer);
    }
}


static inline bool is_ts_identifier_character(int32_t character, bool first);

static AssertionIdentifier scan_assertion_identifier(TSLexer *lexer, char *word, bool *escaped) {
    unsigned length = 0;
    bool first = true;
    bool other = false;
    while (is_identifier_part(lexer->lookahead)) {
        *escaped |= lexer->lookahead == '\\';
        int32_t character = scan_identifier_character(lexer);
        if (!is_ts_identifier_character(character, first)) {
            word[length] = '\0';
            return ASSERTION_IDENTIFIER_INVALID;
        }
        first = false;
        if (character > 0x7F || length == TS_GLOBAL_KEYWORD_MAX_LENGTH) other = true;
        else if (!other) word[length++] = (char)character;
    }
    word[length] = '\0';
    if (first) return ASSERTION_IDENTIFIER_INVALID;
    return other ? ASSERTION_IDENTIFIER_OTHER : ASSERTION_IDENTIFIER_WORD;
}

static inline bool is_ts_identifier_character(int32_t character, bool first) {
    if (character < 0x80) {
        return is_ascii_letter(character) || character == '_' || character == '$' ||
               (!first && is_ascii_digit(character));
    }
    const TSCharacterRange *ranges = first ? TS_IDENTIFIER_START_RANGES : TS_IDENTIFIER_PART_RANGES;
    uint32_t count = first ? sizeof(TS_IDENTIFIER_START_RANGES) / sizeof(TS_IDENTIFIER_START_RANGES[0]) :
                             sizeof(TS_IDENTIFIER_PART_RANGES) / sizeof(TS_IDENTIFIER_PART_RANGES[0]);
    return set_contains(ranges, count, character);
}


static bool scan_assertion_name_tail(TSLexer *lexer) {
    while (lexer->lookahead == '.') {
        advance(lexer);
        bool comment = false;
        if (!scan_type_whitespace_and_comments(lexer, &comment, false)) return true;
        if (!is_identifier_part(lexer->lookahead)) return true;
        char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
        bool escaped = false;
        if (scan_assertion_identifier(lexer, word, &escaped) == ASSERTION_IDENTIFIER_INVALID) return false;
        if (!scan_type_whitespace_and_comments(lexer, &comment, false)) return true;
    }
    return true;
}

static bool assertion_type_keyword_can_start(TSLexer *lexer, bool parameter_start);

static bool const_assertion_consequence_can_start(TSLexer *lexer) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    return assertion_type_keyword_can_start(lexer, false);
}

// Unlike a type argument, a conditional branch is parsed as a whole type, where a reserved word still names a generic
// type (`A extends infer U ? const<T> : T`).
static bool conditional_consequence_can_start(TSLexer *lexer) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    if (!assertion_type_word_allowed(kind, word, escaped, false)) {
        return kind == ASSERTION_IDENTIFIER_WORD && scan_default_trivia(lexer, true, false) && lexer->lookahead == '<';
    }
    return assertion_type_word_can_start(lexer, kind, word, escaped, false);
}

static bool scan_assertion_binding_identifier_start(TSLexer *lexer, const bool *valid_symbols) {
    TSLexerCheckpoint name_start;
    lexer->get_checkpoint(lexer, &name_start);
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    bool reserved = kind == ASSERTION_IDENTIFIER_WORD && assertion_binding_word_is_reserved(word);
    if (reserved && (escaped || !WORD_EQ(word, "this"))) return false;
    bool line_break = false;
    if ((valid_symbols[AS_TYPE_PREDICATE_START] || valid_symbols[AS_THIS_TYPE_PREDICATE_START] || valid_symbols[AS_ASSERTS_PREDICATE_START]) &&
        scan_assertion_return_prefix(lexer, valid_symbols, word, kind == ASSERTION_IDENTIFIER_WORD && !escaped, &name_start, &line_break) == ASSERTION_RETURN_MATCH) return true;
    lexer->result_symbol = ASSERTION_BINDING_IDENTIFIER_START;
    return !reserved || WORD_EQ(word, "this");
}

static bool assertion_type_keyword_can_start(TSLexer *lexer, bool parameter_start) {
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    return assertion_type_word_can_start(lexer, kind, word, escaped, parameter_start);
}

static bool assertion_type_word_allowed(AssertionIdentifier kind, const char *word, bool escaped, bool parameter_start) {
    if (kind != ASSERTION_IDENTIFIER_WORD) return kind == ASSERTION_IDENTIFIER_OTHER;
    return !assertion_binding_word_is_reserved(word) || WORD_EQ(word, "function") ||
        (parameter_start && (WORD_EQ(word, "this") || WORD_EQ(word, "const") || WORD_EQ(word, "default") || WORD_EQ(word, "export") || WORD_EQ(word, "in"))) ||
        (!escaped && (WORD_EQ(word, "void") || WORD_EQ(word, "typeof") || WORD_EQ(word, "new") || WORD_EQ(word, "null") || WORD_EQ(word, "true") || WORD_EQ(word, "false") || WORD_EQ(word, "import") || WORD_EQ(word, "this")));
}

static bool assertion_type_word_can_start(TSLexer *lexer, AssertionIdentifier kind, const char *word, bool escaped,
                                          bool parameter_start) {
    if (!assertion_type_word_allowed(kind, word, escaped, parameter_start)) return false;
    bool comment = false;
    if (!scan_type_whitespace_and_comments(lexer, &comment, false)) return true;
    // A type operator's `.` starts a numeric operand (`keyof .5`), not a qualified name.
    if (kind == ASSERTION_IDENTIFIER_WORD && !escaped && is_type_operator_word(word) && lexer->lookahead == '.') {
        advance(lexer);
        return is_ascii_digit(lexer->lookahead);
    }
    return scan_assertion_name_tail(lexer);
}

// code-gauge-allow functionNcss -- Handles parenthesized, signed, and punctuated index-type starts together.
static bool as_lookup_index_can_start(TSLexer *lexer) {
    bool parenthesized = false;
    while (lexer->lookahead == '(') {
        parenthesized = true;
        advance(lexer);
        bool line_break = false;
        if (!scan_expression_trivia(lexer, &line_break, NULL)) return false;
    }
    if (is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) {
        return assertion_type_keyword_can_start(lexer, parenthesized);
    }
    if (lexer->lookahead == '-') {
        advance(lexer);
        bool line_break = false;
        if (!scan_expression_trivia(lexer, &line_break, NULL)) return false;
        if (lexer->lookahead == '.') advance(lexer);
        return is_ascii_digit(lexer->lookahead);
    }
    switch (lexer->lookahead) {
        case ')': case '@': case '#': return parenthesized;
        case '[': case '{': case '<': case '|': case '&': case '?': case '!': case '*':
        case '\'': case '"': case '`': return true;
        case '.':
            advance(lexer);
            if (parenthesized && lexer->lookahead == '.') {
                advance(lexer);
                return lexer->lookahead == '.';
            }
            return is_ascii_digit(lexer->lookahead);
        default: return is_ascii_digit(lexer->lookahead);
    }
}

static bool unique_operand_can_start(TSLexer *lexer) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    if (kind != ASSERTION_IDENTIFIER_WORD || !WORD_EQ(word, "symbol")) return true;
    bool line_break = false;
    return scan_expression_trivia(lexer, &line_break, NULL) && lexer->lookahead == '.';
}

static bool assertion_compound_type_operand_can_start(TSLexer *lexer, bool intersection) {
    // TypeScript lets only `&` lead a union operand, and nothing lead an intersection operand.
    if (lexer->lookahead == '|' || (intersection && lexer->lookahead == '&')) return false;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    TSLexerCheckpoint start;
    lexer->get_mark_end_checkpoint(lexer, &start);
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    bool constructor = kind == ASSERTION_IDENTIFIER_WORD && WORD_EQ(word, "new");
    if (kind == ASSERTION_IDENTIFIER_WORD && WORD_EQ(word, "abstract")) {
        bool line_break = false;
        if (!scan_expression_trivia(lexer, &line_break, NULL)) return false;
        kind = scan_assertion_identifier(lexer, word, &escaped);
        constructor = kind == ASSERTION_IDENTIFIER_WORD && WORD_EQ(word, "new");
    }
    lexer->mark_start(lexer, &start);
    lexer->mark_end_at(lexer, &start);
    return !constructor;
}

// code-gauge-allow functionCognitiveComplexity -- Dispatches assertion type start probes by valid symbol priority.
static bool scan_assertion_type_start(TSLexer *lexer, const bool *valid_symbols) {
    if (valid_symbols[AS_COMPOUND_TYPE_OPERAND_START] || valid_symbols[AS_INTERSECTION_TYPE_OPERAND_START]) {
        bool intersection = valid_symbols[AS_INTERSECTION_TYPE_OPERAND_START] && !valid_symbols[AS_COMPOUND_TYPE_OPERAND_START];
        lexer->result_symbol = intersection ? AS_INTERSECTION_TYPE_OPERAND_START : AS_COMPOUND_TYPE_OPERAND_START;
        return assertion_compound_type_operand_can_start(lexer, intersection);
    }
    if (valid_symbols[AS_QUERY_ROOT_START]) {
        lexer->result_symbol = AS_QUERY_ROOT_START;
        return scan_assertion_query_name_boundary(lexer, true);
    }
    if (valid_symbols[AS_UNIQUE_OPERAND_START]) {
        lexer->result_symbol = AS_UNIQUE_OPERAND_START;
        return unique_operand_can_start(lexer);
    }
    if (valid_symbols[NULLABLE_TYPE_START]) {
        lexer->result_symbol = NULLABLE_TYPE_START;
        if (lexer->lookahead != '|') return true;
        advance(lexer);
        return lexer->lookahead == '|' || lexer->lookahead == '=';
    }
    TSSymbol start = valid_symbols[CONST_ASSERTION_CONSEQUENCE_START] ? CONST_ASSERTION_CONSEQUENCE_START :
                     valid_symbols[TYPE_ARGUMENT_START] ? TYPE_ARGUMENT_START :
                     valid_symbols[AS_LOOKUP_INDEX_START] ? AS_LOOKUP_INDEX_START : TYPE_ARGUMENT_CONTINUATION_START;
    lexer->result_symbol = start;
    if (start == AS_LOOKUP_INDEX_START) return as_lookup_index_can_start(lexer);
    if (start == CONST_ASSERTION_CONSEQUENCE_START) return conditional_consequence_can_start(lexer);
    return start == TYPE_ARGUMENT_CONTINUATION_START ? type_argument_can_start(lexer) : const_assertion_consequence_can_start(lexer);
}

static bool scan_assertion_type_end(TSLexer *lexer, const bool *valid_symbols, bool trivia, bool line_break) {
    if (valid_symbols[AS_PARENTHESIZED_TYPE_END]) {
        lexer->result_symbol = AS_PARENTHESIZED_TYPE_END;
        return !trivia || as_parenthesized_type_can_end(lexer, line_break);
    }
    if (valid_symbols[AS_QUERY_NAME_END]) {
        lexer->result_symbol = AS_QUERY_NAME_END;
        if (trivia && is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) {
            return scan_assertion_query_name_boundary(lexer, false);
        }
        return !trivia || as_query_name_can_end(lexer, line_break, valid_symbols[AS_QUERY_TYPE_ARGUMENTS_START]);
    }
    if (valid_symbols[NONCONDITIONAL_INFER_NAME_END]) {
        lexer->result_symbol = NONCONDITIONAL_INFER_NAME_END;
        return !trivia || lexer->lookahead != 'e' || !scan_word(lexer, "extends", true);
    }
    if (valid_symbols[CONST_ASSERTION_NAME_END]) {
        lexer->result_symbol = CONST_ASSERTION_NAME_END;
        return !trivia || const_assertion_name_can_end(lexer, line_break);
    }
    if (valid_symbols[AS_INFER_CONSTRAINT_END]) {
        lexer->result_symbol = AS_INFER_CONSTRAINT_END;
        return !trivia || as_infer_constraint_can_end(lexer, line_break);
    }
    if (!valid_symbols[QUALIFIED_CONST_ASSERTION_END]) return false;
    lexer->result_symbol = QUALIFIED_CONST_ASSERTION_END;
    return !trivia || const_assertion_type_can_end(lexer, line_break);
}

static bool scan_assertion_query_name_boundary(TSLexer *lexer, bool root) {
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    TSLexerCheckpoint boundary;
    lexer->get_mark_end_checkpoint(lexer, &boundary);
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID ||
        (root && escaped && kind == ASSERTION_IDENTIFIER_WORD && WORD_EQ(word, "import"))) return false;
    lexer->mark_start(lexer, &boundary);
    lexer->mark_end_at(lexer, &boundary);
    return true;
}

static bool as_query_name_can_end(TSLexer *lexer, bool line_break, bool allow_shift) {
    if (lexer->lookahead == '(' || lexer->lookahead == '`') return line_break;
    if (lexer->lookahead == '?') {
        advance(lexer);
        return question_mark_can_start_ternary(lexer);
    }
    if (!line_break && lexer->lookahead == '<') {
        advance(lexer);
        return lexer->lookahead == '=' || (lexer->lookahead == '<' && allow_shift);
    }
    return const_assertion_name_can_end(lexer, line_break);
}

static bool as_infer_constraint_can_end(TSLexer *lexer, bool line_break) {
    if (lexer->lookahead == '|' || lexer->lookahead == '&') {
        int32_t operator = lexer->lookahead;
        advance(lexer);
        return lexer->lookahead == operator || lexer->lookahead == '=';
    }
    if (lexer->lookahead == '[' || lexer->lookahead == '.') return const_assertion_type_can_end(lexer, line_break);
    if (lexer->lookahead != '?') return true;
    advance(lexer);
    return lexer->lookahead == '?' || !question_mark_can_start_ternary(lexer);
}

static bool const_assertion_name_can_end(TSLexer *lexer, bool line_break) {
    if (lexer->lookahead == '.') return false;
    if (line_break || lexer->lookahead != '<') return true;
    advance(lexer);
    return lexer->lookahead == '=';
}

static bool as_parenthesized_type_can_end(TSLexer *lexer, bool line_break) {
    switch (lexer->lookahead) {
        case '[': case '|': case '&': case 'e': return true;
        case '=':
            advance(lexer);
            return lexer->lookahead != '>';
        default: return const_assertion_type_can_end(lexer, line_break);
    }
}

static bool const_assertion_type_can_end(TSLexer *lexer, bool line_break) {
    switch (lexer->lookahead) {
        case '[': case '(': case '`': return line_break;
        case '?':
            advance(lexer);
            return question_mark_can_start_ternary(lexer);
        case '+': case '-': {
            if (line_break) return true;
            int32_t operator = lexer->lookahead;
            advance(lexer);
            return lexer->lookahead != operator;
        }
        case '.':
            advance(lexer);
            return is_ascii_digit(lexer->lookahead);
        case '|': case '&': {
            int32_t operator = lexer->lookahead;
            advance(lexer);
            return lexer->lookahead == operator;
        }
        default: return line_break || !is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead) ||
                        type_end_word_can_follow(lexer);
    }
}

// The lexer would read a keyword operator from the start of a longer name (`a as A asT`), so a completed type must not
// end before such a name.
static bool type_end_word_can_follow(TSLexer *lexer) {
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool ascii_word = scan_identifier(lexer, word, sizeof(word), true);
    static const TSKeyword operators[] = {"as", "extends", "in", "instanceof", "of", "satisfies"};
    const unsigned count = sizeof(operators) / sizeof(operators[0]);
    if (ascii_word && WORD_IN_SORTED_LIST(word, operators)) return !WORD_EQ(word, "extends");
    for (unsigned i = 0; i < count; i++) {
        if (word_starts_with(word, operators[i])) return false;
    }
    return true;
}

static bool scan_argumentless_new_end(TSLexer *lexer) {
    lexer->mark_end(lexer);
    lexer->result_symbol = ARGUMENTLESS_NEW_END;
    bool line_break = false;
    if (!scan_expression_trivia(lexer, &line_break, NULL)) return true;
    switch (lexer->lookahead) {
        case '(': case '[': case '`': return false;
        case '.':
            advance(lexer);
            return is_ascii_digit(lexer->lookahead);
        case '?':
            advance(lexer);
            if (lexer->lookahead != '.') return true;
            advance(lexer);
            return is_ascii_digit(lexer->lookahead);
        case '!':
            if (line_break) return true;
            advance(lexer);
            return lexer->lookahead == '=';
        default: return true;
    }
}

static bool has_type_angle_opening(const bool *valid_symbols) {
    return valid_symbols[TYPE_ARGUMENT_OPENING] ||
           (valid_symbols[ADJACENT_TYPE_ANGLES] && !valid_symbols[ERROR_RECOVERY]);
}

static bool scan_type_angle_opening(TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);
    advance(lexer);
    if (lexer->lookahead == '<' || lexer->lookahead == '!') return scan_adjacent_type_angles_suffix(lexer, valid_symbols);
    if (!valid_symbols[TYPE_ARGUMENT_OPENING] || lexer->lookahead == '=') return false;
    lexer->mark_end(lexer);
    if (!scan_default_trivia(lexer, true, false)) return false;
    lexer->result_symbol = TYPE_ARGUMENT_OPENING;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return true;
    char word[TS_GLOBAL_KEYWORD_MAX_LENGTH + 1] = {0};
    bool escaped = false;
    AssertionIdentifier kind = scan_assertion_identifier(lexer, word, &escaped);
    if (kind == ASSERTION_IDENTIFIER_INVALID) return false;
    // The variance keyword may still root a qualified type name (`A<in.a>`), though not a type of its own (`A<in>`).
    if (kind == ASSERTION_IDENTIFIER_WORD && !escaped && WORD_EQ(word, "in")) {
        return scan_default_trivia(lexer, true, false) && lexer->lookahead == '.';
    }
    return assertion_type_word_can_start(lexer, kind, word, escaped, false);
}

static bool scan_type_reference_name(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    AssertionNameFallback fallback = {0};
    bool result = scan_type_reference_arguments_start(lexer, valid_symbols, scanner->heritage_type_pending, &fallback);
    if (!result && fallback.valid) {
        lexer->mark_start(lexer, &fallback.start);
        lexer->mark_end_at(lexer, &fallback.end);
        lexer->result_symbol = fallback.symbol;
        result = true;
    }
    if (result && (lexer->result_symbol == TYPE_IDENTIFIER_BEFORE_ANGLE || lexer->result_symbol == CONST_GENERIC_NAME ||
                   lexer->result_symbol == TYPE_REFERENCE_ARGUMENTS_START)) scanner->heritage_type_pending = false;
    return result;
}

typedef enum {
    EXTENDS_TYPE_START,
    EXTENDS_INVALID_TYPE_START,
    EXTENDS_DECLARATION_START,
} ExtendsTypeStart;

static ExtendsTypeStart classify_extends_declaration_keyword(TSLexer *lexer, const char *word);

static ExtendsTypeStart classify_extends_type_start(TSLexer *lexer) {
    if (!scan_default_trivia(lexer, true, false)) return EXTENDS_INVALID_TYPE_START;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return EXTENDS_TYPE_START;
    char word[16] = {0};
    if (!scan_identifier(lexer, word, sizeof(word), false)) return EXTENDS_TYPE_START;
    if (WORD_EQ(word, "import")) {
        return scan_default_trivia(lexer, true, false) && lexer->lookahead == '(' ?
            EXTENDS_TYPE_START : EXTENDS_INVALID_TYPE_START;
    }
    static const TSKeyword declaration_keywords[] = {"async", "class", "enum", "function", "interface", "let"};
    if (WORD_IN_SORTED_LIST(word, declaration_keywords)) {
        return classify_extends_declaration_keyword(lexer, word);
    }
    static const TSKeyword type_keywords[] = {"false", "new", "null", "true", "typeof"};
    bool allowed = !WORD_IN_SORTED_LIST(word, TS_NON_ASSERTION_IDENTIFIER_KEYWORDS) || WORD_IN_SORTED_LIST(word, type_keywords);
    return allowed ? EXTENDS_TYPE_START : EXTENDS_INVALID_TYPE_START;
}

static ExtendsTypeStart classify_extends_declaration_keyword(TSLexer *lexer, const char *word) {
    if (!scan_default_trivia(lexer, true, false)) return EXTENDS_INVALID_TYPE_START;
    if (WORD_EQ(word, "function")) {
        if (lexer->lookahead == '.' || lexer->lookahead == '<') return EXTENDS_INVALID_TYPE_START;
        if (lexer->lookahead == '*') return EXTENDS_DECLARATION_START;
    }
    if (WORD_EQ(word, "let") && lexer->lookahead == '{') return EXTENDS_DECLARATION_START;
    ExtendsTypeStart without_name = WORD_EQ(word, "class") ? EXTENDS_INVALID_TYPE_START : EXTENDS_TYPE_START;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return without_name;
    char next[16] = {0};
    if (scan_identifier(lexer, next, sizeof(next), false) && WORD_EQ(next, "extends")) return without_name;
    return EXTENDS_DECLARATION_START;
}

// code-gauge-allow functionCognitiveComplexity -- Tracks HTML comments, block comments, and newline boundaries before heritage clauses.
// code-gauge-allow functionNcss -- Keeps heritage-clause trivia and delimiter checks together.
static bool scan_class_extends_end(TSLexer *lexer, const bool *valid_symbols) {
    bool allow_html_comment = valid_symbols[HTML_COMMENT];
    lexer->mark_end(lexer);
    TSLexerCheckpoint end;
    lexer->get_mark_end_checkpoint(lexer, &end);
    bool saw_newline = false;
    while (is_whitespace(lexer->lookahead)) {
        saw_newline |= is_line_terminator(lexer->lookahead);
        skip(lexer);
    }
    TSSymbol symbol = CLASS_EXTENDS_END;
    switch (lexer->lookahead) {
        case '<': {
            advance(lexer);
            if (allow_html_comment && lexer->lookahead == '!') return scan_html_comment(lexer, true);
            if (lexer->lookahead == '<') return scan_adjacent_type_angles_after_opening(lexer, valid_symbols);
            TSLexerCheckpoint angle_end;
            lexer->get_checkpoint(lexer, &angle_end);
            ExtendsTypeStart start = classify_extends_type_start(lexer);
            if (start == EXTENDS_TYPE_START) return false;
            if (start == EXTENDS_DECLARATION_START && valid_symbols[UNFINISHED_CLASS_EXTENDS_OPENING]) {
                end = angle_end;
                symbol = UNFINISHED_CLASS_EXTENDS_OPENING;
            }
            break;
        }
        case '-':
            if (allow_html_comment && scan_html_comment(lexer, false)) return true;
            break;
        case '/':
            advance(lexer);
            if (lexer->lookahead == '/' || lexer->lookahead == '*') return false;
            break;
        case 'f':
            if (!saw_newline && scan_word(lexer, "function", true)) return false;
            break;
        case '.': case '[': case '(': case '`': case '!': case ',':
            return false;
        case '?':
            advance(lexer);
            if (lexer->lookahead == '.') return false;
            break;
        default:
            break;
    }
    lexer->mark_end_at(lexer, &end);
    lexer->result_symbol = symbol;
    return true;
}

// Generic arguments and annotations inside an assertion share the ordinary type grammar. An inner Flow-only tuple
// name must survive those rules until the enclosing assertion can rule out a TypeScript-only operator.
static bool scan_assertion_language(AssertionLanguage *language, TSLexer *lexer, const bool *valid_symbols) {
    if (valid_symbols[ASSERTION_LANGUAGE_BEGIN]) {
        language->depth++;
        lexer->result_symbol = ASSERTION_LANGUAGE_BEGIN;
        return true;
    }
    if (valid_symbols[FLOW_TUPLE_MEMBER_END]) {
        lexer->mark_end(lexer);
        if (!scan_default_trivia(lexer, true, false) || (lexer->lookahead != ',' && lexer->lookahead != ']')) return false;
        language->flow_member_depth = language->depth;
        lexer->result_symbol = FLOW_TUPLE_MEMBER_END;
        return true;
    }
    if (valid_symbols[TYPESCRIPT_TYPE_OPERATOR]) {
        language->typescript_operator_depth = language->depth;
        lexer->result_symbol = TYPESCRIPT_TYPE_OPERATOR;
        return true;
    }
    if (!language->depth) return false;
    bool flow = language->flow_member_depth == language->depth;
    bool typescript = language->typescript_operator_depth == language->depth;
    if (flow && typescript) return false;
    language->depth--;
    if (flow) language->flow_member_depth = language->depth;
    if (typescript) language->typescript_operator_depth = language->depth;
    lexer->result_symbol = ASSERTION_LANGUAGE_END;
    return true;
}

static inline bool external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    Scanner *scanner = (Scanner *)payload;
    if (!valid_symbols[ERROR_RECOVERY] && (valid_symbols[ASSERTION_LANGUAGE_BEGIN] || valid_symbols[FLOW_TUPLE_MEMBER_END] ||
        valid_symbols[TYPESCRIPT_TYPE_OPERATOR] || valid_symbols[ASSERTION_LANGUAGE_END])) return scan_assertion_language(&scanner->assertion_language, lexer, valid_symbols);

    if (valid_symbols[CLASS_EXTENDS_END] && !valid_symbols[ERROR_RECOVERY] &&
        !(valid_symbols[TEMPLATE_CHARS] && valid_symbols[AUTOMATIC_SEMICOLON])) {
        return scan_class_extends_end(lexer, valid_symbols);
    }

    if (valid_symbols[AS_FORMAL_PARAMETER_BOUNDARY] &&
        (valid_symbols[AS_TYPE_REFERENCE_START] || valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START]) &&
        !valid_symbols[ERROR_RECOVERY]) return scan_type_reference_name(scanner, lexer, valid_symbols);

    if ((valid_symbols[CONST_ASSERTION_TYPE_SUFFIX] || valid_symbols[CONST_ASSERTION_NAME_END] ||
         valid_symbols[CONST_ASSERTION_CONSEQUENCE_START] || valid_symbols[TYPE_ARGUMENT_START] ||
         valid_symbols[TYPE_ARGUMENT_CONTINUATION_START] || valid_symbols[AS_LOOKUP_INDEX_START] || valid_symbols[AS_UNIQUE_OPERAND_START] || valid_symbols[ASSERTION_BINDING_IDENTIFIER_START] ||
         valid_symbols[AS_INFER_CONSTRAINT_END] || valid_symbols[NON_POSTFIX_TYPE_SUFFIX_END] || valid_symbols[JSDOC_UNKNOWN_TYPE_END] || valid_symbols[AS_FORMAL_PARAMETER_BOUNDARY] || valid_symbols[AS_PARENTHESIZED_TYPE_BOUNDARY] || valid_symbols[AS_LOOKUP_TYPE_BOUNDARY] || valid_symbols[AS_CONSTRAINT_TYPE_BOUNDARY] || valid_symbols[AS_CONSEQUENCE_TYPE_BOUNDARY] ||
         valid_symbols[NONCONDITIONAL_INFER_NAME_END] ||
         valid_symbols[NULLABLE_TYPE_START] || valid_symbols[AS_QUERY_TYPE_ARGUMENTS_START] || valid_symbols[AS_QUERY_NAME_END] || valid_symbols[AS_QUERY_ROOT_START] || valid_symbols[AS_COMPOUND_TYPE_OPERAND_START] || valid_symbols[AS_INTERSECTION_TYPE_OPERAND_START] || valid_symbols[AS_PARENTHESIZED_TYPE_END] || valid_symbols[AS_CONDITIONAL_LINE_BREAK] ||
         valid_symbols[QUALIFIED_CONST_ASSERTION_END]) &&
        !valid_symbols[ERROR_RECOVERY]) return scan_const_assertion_context(lexer, valid_symbols);

    if (valid_symbols[ARGUMENTLESS_NEW_END] && !(valid_symbols[TEMPLATE_CHARS] && valid_symbols[AUTOMATIC_SEMICOLON])) {
        return scan_argumentless_new_end(lexer);
    }

    if (valid_symbols[IMPORT_TYPE_ARGUMENTS_START] && !valid_symbols[ERROR_RECOVERY]) {
        while (is_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == ')') return scan_import_type_arguments_start(lexer);
    }

    if (!(valid_symbols[TEMPLATE_CHARS] && valid_symbols[AUTOMATIC_SEMICOLON])) {
        if (valid_symbols[FUNCTION_SIGNATURE_END]) return scan_function_signature_end(scanner, lexer, valid_symbols);
        if (valid_symbols[METHOD_SIGNATURE_END]) return scan_method_signature_end(scanner, lexer, valid_symbols);
        if (scan_function_context(scanner, lexer, valid_symbols)) return true;
        if (valid_symbols[ARROW_CONTEXT_END] &&
            !(valid_symbols[LINE_BREAK_AFTER_AWAIT] && scanner->functions.depth && function_context_async(&scanner->functions))) {
            lexer->mark_end(lexer);
            bool can_scan_ternary = false;
            bool statement_end = false;
            bool scanned_content = false;
            if (!scanner->automatic_semicolon_pending && !scan_arrow_context_end(lexer, &can_scan_ternary, valid_symbols[TYPE_ASSERTION_CONTEXT], &statement_end, &scanned_content)) {
                if (!scanned_content && has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
                    return scan_type_angle_opening(lexer, valid_symbols);
                }
                return valid_symbols[TERNARY_QMARK] && can_scan_ternary && scan_question_mark(lexer, valid_symbols);
            }
            scanner->automatic_semicolon_pending |= statement_end;
            function_context_leave(&scanner->functions);
            lexer->result_symbol = ARROW_CONTEXT_END;
            return true;
        }
    }


    if (valid_symbols[TYPE_ARGUMENT_OPENING] && lexer->lookahead == '<') return scan_type_angle_opening(lexer, valid_symbols);


    if (valid_symbols[ARROW_PREDEFINED_RETURN_START] && !valid_symbols[ERROR_RECOVERY]) {
        while (is_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == '(') return scan_arrow_predefined_return_start(lexer);
    }

    if (valid_symbols[REGEX_FLAGS_START] && !valid_symbols[AUTOMATIC_SEMICOLON]) {
        if (lexer->lookahead != '/') return false;
        lexer->mark_end(lexer);
        advance(lexer);
        if (lexer->lookahead < 'a' || lexer->lookahead > 'z') return false;
        lexer->result_symbol = REGEX_FLAGS_START;
        return true;
    }

    if (valid_symbols[KEYWORD_HERITAGE_ARGUMENTS_END] && !valid_symbols[ERROR_RECOVERY]) {
        while (is_whitespace(lexer->lookahead)) skip(lexer);
        if (lexer->lookahead == '>' || lexer->lookahead == '{') {
            lexer->mark_end(lexer);
            if (lexer->lookahead == '>') {
                advance(lexer);
                if (!scan_default_trivia(lexer, true, false)) return false;
                if (lexer->lookahead != ',' && lexer->lookahead != '{' && !lexer_eof(lexer)) return false;
            }
            lexer->result_symbol = KEYWORD_HERITAGE_ARGUMENTS_END;
            return true;
        }
    }

    if (!valid_symbols[ERROR_RECOVERY] && (valid_symbols[HERITAGE_TYPE_START] || valid_symbols[HERITAGE_TYPE_END])) {
        lexer->mark_end(lexer);
        if (valid_symbols[HERITAGE_TYPE_END]) {
            bool comment = false;
            if (scan_whitespace_and_comments(lexer, &comment, true, true) == REJECT) return false;
            if (lexer->lookahead != ',' && lexer->lookahead != '{' && !lexer_eof(lexer)) return false;
        }
        scanner->heritage_type_pending = valid_symbols[HERITAGE_TYPE_START] && !starts_keyword_heritage_generic(lexer);
        lexer->result_symbol = valid_symbols[HERITAGE_TYPE_START] ? HERITAGE_TYPE_START : HERITAGE_TYPE_END;
        return true;
    }

    if (valid_symbols[GLOBAL_DECLARATION_END] && !valid_symbols[ERROR_RECOVERY]) {
        return scan_global_declaration_end(lexer);
    }

    if (valid_symbols[TEMPLATE_CHARS]) {
        if (valid_symbols[AUTOMATIC_SEMICOLON]) {
            return false;
        }
        if (valid_symbols[TEMPLATE_ESCAPE_SEQUENCE] && lexer->lookahead == '\\') {
            return scan_template_escape(lexer, TEMPLATE_ESCAPE_SEQUENCE);
        }
        return scan_template_chars(lexer, TEMPLATE_CHARS);
    }

    if (valid_symbols[EXPORT_DEFAULT] ||
        (valid_symbols[DEFAULT_DECLARATION_START] && scanner->default_declaration_pending)) {
        while (is_whitespace(lexer->lookahead)) skip(lexer);
        if (valid_symbols[EXPORT_DEFAULT] && lexer->lookahead == 'd') {
            return scan_export_default(scanner, lexer);
        }
        if (valid_symbols[DEFAULT_DECLARATION_START] && scanner->default_declaration_pending &&
            (lexer->lookahead == '@' || lexer->lookahead == 'a' || lexer->lookahead == 'c' || lexer->lookahead == 'f')) {
            lexer->mark_end(lexer);
            lexer->result_symbol = DEFAULT_DECLARATION_START;
            scanner->default_declaration_pending = false;
            return true;
        }
    }

    if (valid_symbols[POSTFIX_UPDATE_END]) {
        bool statement_end = false;
        bool scanned_content = false;
        bool ret = scan_expression_end(lexer, true, &statement_end, valid_symbols, &scanned_content);
        scanner->automatic_semicolon_pending |= statement_end;
        return ret;
    }

    if (scanner->automatic_semicolon_pending && valid_symbols[AWAIT_OPERAND_END] &&
        !valid_symbols[COMPLETED_ARROW_FUNCTION] && !valid_symbols[LINE_BREAK_AFTER_AWAIT]) {
        lexer->mark_end(lexer);
        lexer->result_symbol = AWAIT_OPERAND_END;
        return true;
    }

    if (scanner->automatic_semicolon_pending &&
        valid_symbols[AUTOMATIC_SEMICOLON]) {
        scanner->automatic_semicolon_pending = false;
        lexer->result_symbol = AUTOMATIC_SEMICOLON;
        lexer->mark_end(lexer);
        return true;
    }

    if (valid_symbols[TYPE_ARGUMENTS_END] || valid_symbols[TYPE_ARGUMENTS_END_BEFORE_EXPRESSION] ||
        valid_symbols[NEW_TYPE_ARGUMENTS_END]) {
        return scan_type_arguments_end(lexer, valid_symbols);
    }

    if (valid_symbols[JSX_TEXT]) {
        int32_t first = lexer->lookahead;
        if (scan_jsx_text(lexer, JSX_TEXT)) return true;
        // A false `scan_jsx_text` with `;` as lookahead stopped at the end of a character reference for the internal lexer.
        if (lexer->lookahead == ';') return false;
        if (first == '\n' || first == '\r') restart_after_jsx_whitespace(lexer);
    }

    if (valid_symbols[AWAIT_YIELD_IDENTIFIER_CONTEXT] && valid_symbols[AWAIT_YIELD_IDENTIFIER]) {
        return scan_yield(scanner, lexer, valid_symbols, true);
    }

    if (!valid_symbols[AWAIT_OPERAND_END] && !valid_symbols[PLAIN_RESOURCE_FOR_OF_CONTEXT] &&
        valid_symbols[RESOURCE_BINDING_START]) {
        bool scanned_content = false;
        bool before_line_break = false;
        bool ret = scan_automatic_semicolon(lexer, valid_symbols, !valid_symbols[LOGICAL_OR], false, LINE_BREAK_BY_NEXT_TOKEN,
                                            &scanned_content, &before_line_break, true);
        if (ret && lexer->result_symbol == AUTOMATIC_SEMICOLON) {
            if (!valid_symbols[AUTOMATIC_SEMICOLON]) {
                return false;
            }
            if (valid_symbols[STATEMENT_BOUNDARY]) {
                lexer->result_symbol = STATEMENT_BOUNDARY;
            }
        }
        if (!ret && !scanned_content && (valid_symbols[TERNARY_QMARK] || valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER]) && lexer->lookahead == '?') {
            return scan_question_mark(lexer, valid_symbols);
        }
        if (!ret && !scanned_content && has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
            return scan_type_angle_opening(lexer, valid_symbols);
        }
        return ret;
    }

    if ((valid_symbols[AWAIT_OPERAND_END] && !valid_symbols[LINE_BREAK_AFTER_AWAIT]) ||
        valid_symbols[RESOURCE_BINDING_START] || valid_symbols[RESOURCE_BINDING_CONTINUATION] ||
        valid_symbols[PLAIN_RESOURCE_FOR_OF_CONTEXT]) {
        if (valid_symbols[COMPLETED_ARROW_FUNCTION]) {
            while (is_whitespace(lexer->lookahead)) skip(lexer);
            if (has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
                return scan_type_angle_opening(lexer, valid_symbols);
            }
            return (valid_symbols[TERNARY_QMARK] || valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER]) && scan_question_mark(lexer, valid_symbols);
        }
        bool statement_end = false;
        bool scanned_content = false;
        bool ret = scan_expression_end(lexer, false, &statement_end, valid_symbols, &scanned_content);
        scanner->automatic_semicolon_pending |= statement_end;
        if (!ret && !scanned_content && has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
            return scan_type_angle_opening(lexer, valid_symbols);
        }
        return ret;
    }

    if (valid_symbols[AUTOMATIC_SEMICOLON] || valid_symbols[FUNCTION_SIGNATURE_AUTOMATIC_SEMICOLON] ||
        valid_symbols[TYPE_MEMBER_SEMICOLON]) {
        bool scanned_content = false;
        LineBreakRule rule = LINE_BREAK_BY_NEXT_TOKEN;
        if (valid_symbols[LINE_BREAK_AFTER_AWAIT]) {
            rule = scanner->functions.depth && function_context_async(&scanner->functions) ? LINE_BREAK_AWAIT_OPERAND : LINE_BREAK_AFTER_AWAIT_KEYWORD;
        } else if (valid_symbols[LINE_BREAK_ENDS_STATEMENT] || (valid_symbols[TYPE_MEMBER_SEMICOLON] && !valid_symbols[LINE_BREAK_AFTER_FIELD])) {
            rule = LINE_BREAK_ENDS;
        } else if (valid_symbols[LINE_BREAK_AFTER_BINDING]) {
            rule = LINE_BREAK_AFTER_BINDING_NAME;
        } else if (valid_symbols[LINE_BREAK_AFTER_MODIFIER]) {
            rule = valid_symbols[LINE_BREAK_AFTER_FIELD] ? LINE_BREAK_AFTER_ACCESSOR_WORD : LINE_BREAK_AFTER_MODIFIER_WORD;
        } else if (valid_symbols[LINE_BREAK_AFTER_FIELD]) {
            rule = LINE_BREAK_AFTER_FIELD_NAME;
        } else if (valid_symbols[LINE_BREAK_BEFORE_ATTRIBUTES]) {
            rule = LINE_BREAK_BEFORE_IMPORT_ATTRIBUTES;
        } else if (valid_symbols[LINE_BREAK_BEFORE_FROM]) {
            rule = LINE_BREAK_BEFORE_FROM_CLAUSE;
        }
        bool before_line_break = false;
        bool ret = scan_automatic_semicolon(lexer, valid_symbols, !valid_symbols[LOGICAL_OR], false, rule, &scanned_content, &before_line_break, false);
        if (!ret && before_line_break && !scanned_content && valid_symbols[CONST_ASSERTION_NON_NULLABLE_SUFFIX] &&
            !valid_symbols[ERROR_RECOVERY] && lexer->lookahead == '!') {
            if (!scan_non_nullable_type_suffix(lexer)) return false;
            lexer->result_symbol = CONST_ASSERTION_NON_NULLABLE_SUFFIX;
            return true;
        }
        if (ret && valid_symbols[TYPE_MEMBER_SEMICOLON]) lexer->result_symbol = TYPE_MEMBER_SEMICOLON;
        if (ret && valid_symbols[STATEMENT_BOUNDARY] && lexer->result_symbol == AUTOMATIC_SEMICOLON) {
            lexer->result_symbol = STATEMENT_BOUNDARY;
        }
        if (!ret && !scanned_content && (valid_symbols[TERNARY_QMARK] || valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER]) && lexer->lookahead == '?') {
            return scan_question_mark(lexer, valid_symbols);
        }
        if (!ret && before_line_break && !scanned_content && valid_symbols[GLOBAL_DECLARATION_START] &&
            !valid_symbols[ERROR_RECOVERY] && (lexer->lookahead == 'g' || lexer->lookahead == '\\')) {
            return scan_global_declaration_start(lexer);
        }
        if (!ret && !scanned_content && (lexer->lookahead == '(' || lexer->lookahead == '<' || lexer->lookahead == '{') && scan_function_context(scanner, lexer, valid_symbols)) return true;
        if (!ret && !scanned_content && has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
            return scan_type_angle_opening(lexer, valid_symbols);
        }
        if (!ret && !scanned_content && valid_symbols[HTML_COMMENT] && !valid_symbols[LOGICAL_OR] &&
            !valid_symbols[ESCAPE_SEQUENCE] && !valid_symbols[REGEX_PATTERN] &&
            (lexer->lookahead == '<' || lexer->lookahead == '-')) {
            return scan_html_comment(lexer, false);
        }
        if (!ret && !scanned_content && valid_symbols[AWAIT_YIELD_IDENTIFIER] && valid_symbols[LINE_BREAK_AFTER_AWAIT] && lexer->lookahead == 'y') {
            return scan_yield(scanner, lexer, valid_symbols, true);
        }
        if (!ret && !scanned_content && (valid_symbols[AWAIT_KEYWORD] || valid_symbols[AWAIT_IDENTIFIER] || valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER] || valid_symbols[ASYNC_KEYWORD]) && lexer->lookahead == 'a') {
            return scan_contextual_keyword(scanner, lexer, valid_symbols);
        }
        if (!ret && !scanned_content && valid_symbols[LET] && !valid_symbols[SINGLE_STATEMENT_CONTEXT] && lexer->lookahead == 'l') {
            lexer->result_symbol = LET;
            return scan_let(lexer);
        }
        if (!ret && !scanned_content && scan_contextual_keyword(scanner, lexer, valid_symbols)) return true;
        return ret;
    }

    if ((valid_symbols[ESCAPED_TUPLE_LABEL] || valid_symbols[AS_TYPE_PREDICATE_START] || valid_symbols[AS_THIS_TYPE_PREDICATE_START] || valid_symbols[AS_ASSERTS_START] || valid_symbols[AS_ASSERTS_PREDICATE_START] || valid_symbols[AS_CONST_TYPE] || valid_symbols[AS_CONST_ASSERTION] || valid_symbols[AS_CONST_QUALIFIED_NAME] || valid_symbols[AS_TYPE_REFERENCE_START] || valid_symbols[AS_NON_ARRAY_TYPE_REFERENCE_START] || valid_symbols[AS_CONSTRUCTOR_TYPE_START] || valid_symbols[AS_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[AS_NON_ARRAY_TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[CONST_GENERIC_NAME] || valid_symbols[TYPE_REFERENCE_ARGUMENTS_START] || valid_symbols[TYPE_IDENTIFIER_BEFORE_ANGLE] || valid_symbols[ABSTRACT_CONSTRUCTOR_PREFIX] || valid_symbols[CONDITIONAL_PREDEFINED_PARAMETER_NAME] ||
         (valid_symbols[KEYWORD_TYPE_PARAMETER_NAME] && lexer->lookahead >= 'a' && lexer->lookahead <= 'u' && strchr("abiknorsu", lexer->lookahead)) ||
         ((valid_symbols[PREDEFINED_PARAMETER_NAME] || valid_symbols[PREDEFINED_ANNOTATED_NAME]) && (lexer->lookahead == 'b' || lexer->lookahead == 'u' || lexer->lookahead == 'n'))) && !valid_symbols[ERROR_RECOVERY]) {
        return scan_type_reference_name(scanner, lexer, valid_symbols);
    }

    if (valid_symbols[AWAIT_YIELD_IDENTIFIER] && valid_symbols[LINE_BREAK_AFTER_AWAIT]) {
        while (is_whitespace(lexer->lookahead)) {
            skip(lexer);
        }
        if (lexer->lookahead == 'y') {
            return scan_yield(scanner, lexer, valid_symbols, true);
        }
    }

    bool suffix_line_break = false;
    while (is_whitespace(lexer->lookahead)) {
        suffix_line_break |= is_line_terminator(lexer->lookahead);
        skip(lexer);
    }
    if (valid_symbols[GLOBAL_DECLARATION_START] && !valid_symbols[ERROR_RECOVERY] &&
        (lexer->lookahead == 'g' || lexer->lookahead == '\\')) {
        return scan_global_declaration_start(lexer);
    }
    if ((valid_symbols[AWAIT_KEYWORD] || valid_symbols[AWAIT_IDENTIFIER] || valid_symbols[CLASS_EXTENDS_AWAIT_IDENTIFIER] || valid_symbols[ASYNC_KEYWORD]) && lexer->lookahead == 'a') {
        return scan_contextual_keyword(scanner, lexer, valid_symbols);
    }
    if ((lexer->lookahead == '(' || lexer->lookahead == '<' || lexer->lookahead == '{') && scan_function_context(scanner, lexer, valid_symbols)) return true;
    if (has_type_angle_opening(valid_symbols) && lexer->lookahead == '<') {
        return scan_type_angle_opening(lexer, valid_symbols);
    }
    if ((valid_symbols[TERNARY_QMARK] || valid_symbols[COMMENT_OPTIONAL_PARAMETER_MARKER]) && lexer->lookahead == '?') {
        return scan_question_mark(lexer, valid_symbols);
    }

    if (valid_symbols[LET] && !valid_symbols[SINGLE_STATEMENT_CONTEXT] && lexer->lookahead == 'l') {
        lexer->result_symbol = LET;
        return scan_let(lexer);
    }

    if (valid_symbols[HTML_COMMENT] && !valid_symbols[LOGICAL_OR] && !valid_symbols[ESCAPE_SEQUENCE] &&
        !valid_symbols[REGEX_PATTERN] && (lexer->lookahead == '<' || lexer->lookahead == '-')) {
        return scan_html_comment(lexer, false);
    }
    if (valid_symbols[JSX_CLOSING_RECOVERY_IDENTIFIER] && !valid_symbols[ERROR_RECOVERY]) {
        return scan_jsx_closing_recovery_identifier(lexer);
    }
    if ((valid_symbols[PREDEFINED_PARAMETER_NAME] || valid_symbols[PREDEFINED_ANNOTATED_NAME]) && !valid_symbols[ERROR_RECOVERY] &&
        (lexer->lookahead == 'b' || lexer->lookahead == 'u' || lexer->lookahead == 'n')) {
        return scan_type_reference_arguments_start(lexer, valid_symbols, scanner->heritage_type_pending, NULL);
    }
    if (valid_symbols[CONST_ASSERTION_NON_NULLABLE_SUFFIX] && !valid_symbols[ERROR_RECOVERY] && !suffix_line_break &&
        (lexer->lookahead == '!' || lexer->lookahead == '/')) return scan_const_assertion_context(lexer, valid_symbols);
    return scan_contextual_keyword(scanner, lexer, valid_symbols);
}

// When no JSX text follows a newline, scan_jsx_text has consumed the indentation before the next child without
// skipping it, so a token scanned next must start after it.
static void restart_after_jsx_whitespace(TSLexer *lexer) {
    TSLexerCheckpoint start;
    lexer->get_checkpoint(lexer, &start);
    lexer->mark_start(lexer, &start);
}

static bool scan_import_type_arguments_start(TSLexer *lexer) {
    lexer->mark_end(lexer);
    advance(lexer);
    if (!scan_default_trivia(lexer, false, false) || lexer->lookahead != '<') return false;
    advance(lexer);
    if (lexer->lookahead == '=' || lexer->lookahead == '!') return false;
    lexer->result_symbol = IMPORT_TYPE_ARGUMENTS_START;
    return true;
}

static bool scan_let_trivia(TSLexer *lexer);
static bool scan_default_slash_comment(TSLexer *lexer, bool allow_line_breaks, bool *line_break);
static bool scan_inline_html_comment(TSLexer *lexer);

static bool scan_let(TSLexer *lexer) {
    if (!scan_word(lexer, "let", false)) return false;
    lexer->mark_end(lexer);
    if (!scan_let_trivia(lexer)) return false;
    if (lexer->lookahead == '[' || lexer->lookahead == '{') return true;
    if (!is_identifier_part(lexer->lookahead) || is_ascii_digit(lexer->lookahead)) return false;
    char name[16] = {0};
    unsigned length = 0;
    while (is_identifier_part(lexer->lookahead)) {
        if (length == sizeof(name) - 1) return true;
        name[length++] = lexer->lookahead < 0x80 ? (char)lexer->lookahead : '?';
        advance(lexer);
    }
    return !is_reserved_word(name);
}

static bool scan_let_trivia(TSLexer *lexer) {
    bool line_start = false;
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            line_start |= is_line_terminator(lexer->lookahead);
            advance(lexer);
        }
        if (lexer->lookahead == '<' || (line_start && lexer->lookahead == '-')) {
            if (!scan_inline_html_comment(lexer)) return false;
            continue;
        }
        if (lexer->lookahead != '/') return true;
        if (!scan_default_slash_comment(lexer, true, &line_start)) return false;
    }
}

static bool is_reserved_word(const char *name) {
    return !WORD_EQ(name, "enum") && assertion_binding_word_is_reserved(name);
}

static bool scan_export_default(Scanner *scanner, TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    if (!scan_word(lexer, "default", false)) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = EXPORT_DEFAULT;
    scanner->default_declaration_pending = false;
    if (!scan_default_trivia(lexer, true, true)) return true;
    if (lexer->lookahead == '@') {
        scanner->default_declaration_pending = true;
        return true;
    }
    char word[16] = {0};
    if (!scan_identifier(lexer, word, sizeof(word), false)) return true;
    if (WORD_EQ(word, "function") || WORD_EQ(word, "class")) {
        scanner->default_declaration_pending = true;
    } else if (WORD_EQ(word, "abstract") && scan_default_trivia(lexer, false, true)) {
        scanner->default_declaration_pending =
            scan_identifier(lexer, word, sizeof(word), false) && WORD_EQ(word, "class");
    } else if (WORD_EQ(word, "async") && scan_default_trivia(lexer, false, true)) {
        scanner->default_declaration_pending =
            scan_identifier(lexer, word, sizeof(word), false) && WORD_EQ(word, "function");
    }
    return true;
}

static bool scan_jsx_closing_recovery_identifier(TSLexer *lexer) {
    while (is_whitespace(lexer->lookahead)) skip(lexer);
    if (!scan_word(lexer, "is", false) || lexer->lookahead == '-') return false;
    lexer->mark_end(lexer);
    if (!scan_default_trivia(lexer, true, true)) {
        if (!lexer_eof(lexer)) return false;
    } else if (lexer->lookahead == '>') {
        return false;
    } else if (lexer->lookahead == '.' || lexer->lookahead == ':') {
        advance(lexer);
        bool has_trivia = scan_default_trivia(lexer, true, true);
        if (!has_trivia && !lexer_eof(lexer)) return false;
        if (has_trivia && is_identifier_part(lexer->lookahead) && !is_ascii_digit(lexer->lookahead)) return false;
    }
    lexer->result_symbol = JSX_CLOSING_RECOVERY_IDENTIFIER;
    return true;
}

static bool scan_default_trivia(TSLexer *lexer, bool allow_line_breaks, bool html_comments) {
    return scan_default_trivia_with_line_break(lexer, allow_line_breaks, html_comments, NULL);
}

// code-gauge-allow functionCognitiveComplexity -- Combines whitespace, line-break gating, slash comments, and HTML comments in one loop.
static bool scan_default_trivia_with_line_break(TSLexer *lexer, bool allow_line_breaks, bool html_comments, bool *line_break) {
    if (line_break) *line_break = false;
    for (;;) {
        while (is_whitespace(lexer->lookahead)) {
            if (is_line_terminator(lexer->lookahead)) {
                if (!allow_line_breaks) return false;
                if (line_break) *line_break = true;
            }
            advance(lexer);
        }
        if (lexer->lookahead == '/') {
            if (!scan_default_slash_comment(lexer, allow_line_breaks, line_break)) return false;
            continue;
        }
        if (!html_comments || (lexer->lookahead != '<' && lexer->lookahead != '-')) return true;
        if (!scan_inline_html_comment(lexer)) return false;
    }
}

static bool scan_default_slash_comment(TSLexer *lexer, bool allow_line_breaks, bool *line_break) {
    advance(lexer);
    if (lexer->lookahead == '*') {
        advance(lexer);
        return scan_block_comment(lexer, line_break, false, allow_line_breaks);
    }
    if (lexer->lookahead != '/') return false;
    while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
    return true;
}

static bool scan_inline_html_comment(TSLexer *lexer) {
    const char *opening = lexer->lookahead == '<' ? "<!--" : "-->";
    for (; *opening; opening++) {
        if (lexer->lookahead != *opening) return false;
        advance(lexer);
    }
    while (!lexer_eof(lexer) && !is_line_terminator(lexer->lookahead)) advance(lexer);
    return true;
}
